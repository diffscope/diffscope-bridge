#include "BridgeClient.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <future>
#include <limits>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <utility>

#include <boost/asio/post.hpp>

#include <AudioPort.h>
#include <ControlStream.h>
#include <WindowActivation.h>

namespace DiffScopeBridge {

    namespace {

        constexpr auto heartbeatInterval = std::chrono::seconds(1);
        constexpr auto connectionLease = std::chrono::seconds(30);
        constexpr auto controlUpdateInterval = std::chrono::milliseconds(2);
        constexpr std::size_t transferChunkSize = 64 * 1024;
        constexpr std::size_t statusPrefixBytes = offsetof(StatusEventV1, text);
        constexpr std::size_t attachReplyPrefixBytes = offsetof(AttachReplyV1, status);
        constexpr std::size_t errorPrefixBytes = offsetof(ControlErrorReplyV1, detail);
        constexpr std::size_t maximumStatusBytes = statusPrefixBytes + 2 * std::numeric_limits<std::uint16_t>::max();
        constexpr auto replyFlag = static_cast<std::uint16_t>(ControlFrameFlag::Reply);
        constexpr auto errorFlag = static_cast<std::uint16_t>(ControlFrameFlag::Error);
        constexpr auto eventFlag = static_cast<std::uint16_t>(ControlFrameFlag::Event);

        juce::String utf8(ByteView text) {
            return text.empty() ? juce::String() : juce::String::fromUTF8(reinterpret_cast<const char *>(text.data()), static_cast<int>(text.size()));
        }

        std::size_t replyLimit(ControlOpcode opcode, std::uint32_t maxStateBytes) {
            switch (opcode) {
                case ControlOpcode::Attach: return attachReplyPrefixBytes + maximumStatusBytes;
                case ControlOpcode::ConfigureAudio: return offsetof(ConfigureAudioReplyV1, names) + 2 * std::numeric_limits<std::uint16_t>::max();
                case ControlOpcode::SaveState:
                case ControlOpcode::ProjectAction: return maxStateBytes;
                case ControlOpcode::BeginOffline:
                case ControlOpcode::EndOffline: return sizeof(AudioGenerationReplyV1);
                default: return 0;
            }
        }

        Bytes transportBody(HostTransportState host, std::optional<std::int64_t> position) {
            Bytes body(sizeof(TransportRequestV1));
            writeField(body, offsetof(TransportRequestV1, hostState), host);
            writeField(body, offsetof(TransportRequestV1, command), LocalTransportCommand::None);
            writeField(body, offsetof(TransportRequestV1, hasPosition), std::uint8_t(position.has_value()));
            writeField(body, offsetof(TransportRequestV1, projectFrame), position.value_or(0));
            return body;
        }

    }

    struct BridgeClient::Connection {
        struct Pending {
            ControlOpcode opcode;
            ReplyHandler callback;
        };

        explicit Connection(boost::asio::io_context &io) : stream(io) {
        }

        ControlStream stream;
        std::array<std::uint8_t, ControlFrameHeaderBytesV1> header{};
        Bytes body;
        std::deque<Bytes> output;
        std::unordered_map<std::uint64_t, Pending> pending;
        Clock::time_point lastProgress = Clock::now();
        Clock::time_point nextPing{};
        std::size_t writeOffset{};
        std::uint64_t requestId{};
        bool attached{};
        bool pingPending{};
    };

    BridgeClient::BridgeClient() {
        const juce::Uuid id;
        std::copy_n(id.getRawData(), m_instanceId.size(), m_instanceId.begin());
        boost::asio::post(m_io, [this] { tick(); });
        m_thread = std::thread([this] { m_io.run(); });
    }

    BridgeClient::~BridgeClient() {
        m_online.store(false);
        m_generation.store(BridgeNoAudioGeneration);
        notifyAudio();
        boost::asio::post(m_io, [this] { shutdown(); });
        m_thread.join();
    }

    void BridgeClient::tick() {
        const auto now = Clock::now();
        if (m_stopping)
            return;
        if (const auto connection = m_connection) {
            if (now - connection->lastProgress >= connectionLease) {
                disconnect(connection);
            } else if (connection->attached) {
                if (now >= connection->nextPing && !connection->pingPending) {
                    connection->pingPending = true;
                    connection->nextPing = now + heartbeatInterval;
                    send(ControlOpcode::Ping, {}, [connection](Reply) { connection->pingPending = false; });
                }
                reconcile();
            }
        } else if (now >= m_nextConnect) {
            connect();
        }

        if (m_stopping)
            return;
        m_tick.expires_after(m_connection && m_requestedFormat.frames != 0 ? controlUpdateInterval : heartbeatInterval);
        m_tick.async_wait([this](const ControlStream::Error &error) {
            if (!error)
                tick();
        });
    }

    void BridgeClient::connect() {
        m_nextConnect = Clock::now() + heartbeatInterval;
        {
            const std::lock_guard lock(m_statusMutex);
            if (m_status.connection != ConnectionState::Incompatible)
                m_status.connection = ConnectionState::Connecting;
        }
        auto connection = std::make_shared<Connection>(m_io);
        m_connection = connection;
        connection->stream.connect([this, connection](ControlStream::Error error) {
            if (m_connection != connection)
                return;
            if (error) {
                disconnect(connection);
                return;
            }

            const auto state = cachedState();
            const auto restoreIntent = m_restoreIntent;
            const auto prefix = offsetof(AttachRequestV1, statePacket);
            Bytes body(prefix);
            std::copy(m_instanceId.begin(), m_instanceId.end(), body.begin());
            writeField(body, offsetof(AttachRequestV1, maxStateBytes), maximumStateBytes);
            writeField(body, offsetof(AttachRequestV1, protocolVersion), BridgeControlVersionV1);
            writeField(body, offsetof(AttachRequestV1, audioAbi), BridgeAudioAbiV1);
            const auto kind = state ? readField<BridgeStateKind>(*state, offsetof(BridgeStatePacketV1, kind)) : BridgeStateKind::HostState;
            writeField(body, offsetof(AttachRequestV1, initialKind), kind);
            m_sentVisible = m_editorVisible;
            writeField(body, offsetof(AttachRequestV1, editorVisible), std::uint8_t(m_sentVisible));
            if (state)
                body.insert(body.end(), state->begin(), state->end());

            readHeader(connection);
            send(ControlOpcode::Attach, body, [this, connection, restoreIntent](Reply reply) {
                if (m_connection != connection)
                    return;
                if (reply.error != ControlErrorCode::None) {
                    if (reply.error == ControlErrorCode::Incompatible) {
                        const std::lock_guard lock(m_statusMutex);
                        m_status.connection = ConnectionState::Incompatible;
                    }
                    disconnect(connection);
                    return;
                }
                if (reply.body.size() < attachReplyPrefixBytes ||
                    readField<std::uint32_t>(reply.body, offsetof(AttachReplyV1, resumed)) > 1 ||
                    !receiveStatus(ByteView(reply.body).subspan(attachReplyPrefixBytes))) {
                    disconnect(connection);
                    return;
                }
                m_stateLimit = readField<std::uint32_t>(reply.body, offsetof(AttachReplyV1, maxStateBytes));
                if (m_stateLimit < BridgeStatePacketHeaderBytesV1 || m_stateLimit > maximumStateBytes) {
                    disconnect(connection);
                    return;
                }
                if (reply.body[offsetof(AttachReplyV1, resumed)] == 0) {
                    m_appliedRestoreIntent = restoreIntent;
                    if (restoreIntent != 0 && restoreIntent == m_restoreIntent) {
                        const auto body = ByteView(reply.body).subspan(attachReplyPrefixBytes);
                        auto error = ControlErrorCode::None;
                        juce::String detail;
                        if (readField<ProjectLoadState>(body, offsetof(StatusEventV1, projectState)) == ProjectLoadState::LoadFailed) {
                            error = readField<ControlErrorCode>(body, offsetof(StatusEventV1, lastError));
                            if (error == ControlErrorCode::None)
                                error = ControlErrorCode::LoadFailed;
                            const auto pathSize = readField<std::uint16_t>(body, offsetof(StatusEventV1, externalPathBytes));
                            detail = utf8(body.subspan(statusPrefixBytes + pathSize));
                        }
                        recordProjectResult(projectResult({ControlOpcode::RestoreState}, error, std::move(detail)), true);
                    }
                }
                connection->attached = true;
                connection->nextPing = Clock::now() + heartbeatInterval;
                m_serverProcessId.store(connection->stream.serverProcessId());
                {
                    const std::lock_guard lock(m_statusMutex);
                    m_status.connection = ConnectionState::Connected;
                }
                m_online.store(true);
                notifyAudio();
                reconcile();
            });
        });
    }

    void BridgeClient::disconnect(const std::shared_ptr<Connection> &connection) {
        if (m_connection != connection)
            return;
        m_connection.reset();
        m_serverProcessId.store(0);
        m_online.store(false);
        resetAudioPort();
        connection->stream.close();
        const auto pending = std::exchange(connection->pending, {});
        for (const auto &[id, request] : pending) {
            if (request.callback)
                request.callback({ControlErrorCode::InvalidState, {}, "The connection to DiffScope was lost."});
        }
        m_stateLimit = maximumStateBytes;
        m_sentHost = HostTransportState::Unknown;
        m_acknowledgedHost.store(HostTransportState::Unknown);
        m_transportPending = false;
        m_awaitingTransportStatus = false;
        m_configPending = false;
        m_persistencePending = false;
        {
            const std::lock_guard lock(m_statusMutex);
            if (m_status.connection != ConnectionState::Incompatible)
                m_status.connection = ConnectionState::Disconnected;
            m_status.windowVisible = false;
            m_status.audio = AudioPortState::Unconfigured;
            m_status.audioError = {};
            m_status.serverAudioError = {};
            m_status.pendingProjectOperation.reset();
        }
        if (m_stopping)
            m_io.stop();
    }

    void BridgeClient::readHeader(const std::shared_ptr<Connection> &connection) {
        connection->stream.read(boost::asio::buffer(connection->header), [this, connection](const ControlStream::Error &error, std::size_t) {
            if (m_connection != connection)
                return;
            if (error) {
                disconnect(connection);
                return;
            }

            const auto flags = readField<std::uint16_t>(connection->header, offsetof(ControlFrameV1, flags));
            const auto opcode = readField<ControlOpcode>(connection->header, offsetof(ControlFrameV1, opcode));
            const auto id = readField<std::uint64_t>(connection->header, offsetof(ControlFrameV1, requestId));
            const auto bytes = readField<std::uint32_t>(connection->header, offsetof(ControlFrameV1, bodyBytes));
            std::size_t limit;
            if (flags == eventFlag && opcode == ControlOpcode::Status && id == BridgeEventRequestId) {
                limit = maximumStatusBytes;
            } else if (flags == replyFlag || flags == (replyFlag | errorFlag)) {
                const auto request = connection->pending.find(id);
                if (request == connection->pending.end() || request->second.opcode != opcode) {
                    disconnect(connection);
                    return;
                }
                limit = flags & errorFlag ? errorPrefixBytes + std::numeric_limits<std::uint16_t>::max() : replyLimit(opcode, m_stateLimit);
            } else {
                disconnect(connection);
                return;
            }
            if (bytes > limit) {
                disconnect(connection);
                return;
            }
            connection->lastProgress = Clock::now();
            connection->body.resize(bytes);
            readBody(connection, 0);
        });
    }

    void BridgeClient::readBody(const std::shared_ptr<Connection> &connection, std::size_t offset) {
        if (offset == connection->body.size()) {
            receive(connection);
            if (m_connection == connection)
                readHeader(connection);
            return;
        }
        const auto count = std::min(transferChunkSize, connection->body.size() - offset);
        connection->stream.read(boost::asio::buffer(connection->body.data() + offset, count),
            [this, connection, offset](const ControlStream::Error &error, std::size_t transferred) {
                if (m_connection != connection)
                    return;
                if (error) {
                    disconnect(connection);
                    return;
                }
                connection->lastProgress = Clock::now();
                readBody(connection, offset + transferred);
            });
    }

    void BridgeClient::receive(const std::shared_ptr<Connection> &connection) {
        const auto flags = readField<std::uint16_t>(connection->header, offsetof(ControlFrameV1, flags));
        if (flags == eventFlag) {
            if (!receiveStatus(connection->body))
                disconnect(connection);
            return;
        }

        const auto id = readField<std::uint64_t>(connection->header, offsetof(ControlFrameV1, requestId));
        auto request = connection->pending.extract(id);
        Reply reply;
        if (flags & errorFlag) {
            const auto &body = connection->body;
            if (body.size() < errorPrefixBytes ||
                body.size() != errorPrefixBytes + readField<std::uint16_t>(body, offsetof(ControlErrorReplyV1, detailBytes)) ||
                readField<ControlErrorCode>(body, offsetof(ControlErrorReplyV1, code)) == ControlErrorCode::None) {
                if (request.mapped().callback)
                    request.mapped().callback({ControlErrorCode::InvalidState, {}, "DiffScope returned an invalid reply."});
                disconnect(connection);
                return;
            }
            reply.error = readField<ControlErrorCode>(body, offsetof(ControlErrorReplyV1, code));
            reply.detail = utf8(ByteView(body).subspan(errorPrefixBytes));
        } else {
            reply.body = std::move(connection->body);
        }
        if (request.mapped().callback)
            request.mapped().callback(std::move(reply));
    }

    void BridgeClient::write(const std::shared_ptr<Connection> &connection) {
        auto &frame = connection->output.front();
        const auto offset = connection->writeOffset;
        const auto count = std::min(transferChunkSize, frame.size() - offset);
        connection->stream.write(boost::asio::buffer(frame.data() + offset, count),
            [this, connection](const ControlStream::Error &error, std::size_t transferred) {
                if (m_connection != connection)
                    return;
                if (error) {
                    disconnect(connection);
                    return;
                }
                if (!connection->attached)
                    connection->lastProgress = Clock::now();
                connection->writeOffset += transferred;
                if (connection->writeOffset == connection->output.front().size()) {
                    connection->output.pop_front();
                    connection->writeOffset = 0;
                }
                if (!connection->output.empty())
                    write(connection);
            });
    }

    void BridgeClient::send(ControlOpcode opcode, ByteView body, ReplyHandler callback) {
        const auto connection = m_connection;
        const auto id = ++connection->requestId;
        Bytes frame(ControlFrameHeaderBytesV1 + body.size());
        writeField(frame, offsetof(ControlFrameV1, bodyBytes), static_cast<std::uint32_t>(body.size()));
        writeField(frame, offsetof(ControlFrameV1, opcode), opcode);
        writeField(frame, offsetof(ControlFrameV1, requestId), id);
        std::ranges::copy(body, frame.begin() + ControlFrameHeaderBytesV1);
        connection->pending.emplace(id, Connection::Pending{opcode, std::move(callback)});
        const auto idle = connection->output.empty();
        connection->output.push_back(std::move(frame));
        if (idle)
            write(connection);
    }

    void BridgeClient::shutdown() {
        m_stopping = true;
        m_tick.cancel();
        const auto connection = m_connection;
        if (!connection || !connection->attached) {
            if (connection)
                disconnect(connection);
            m_io.stop();
            return;
        }

        m_shutdownTimer.expires_after(heartbeatInterval);
        m_shutdownTimer.async_wait([this, connection](const ControlStream::Error &error) {
            if (!error)
                disconnect(connection);
        });
        send(ControlOpcode::Detach, {}, [this, connection](Reply) {
            disconnect(connection);
        });
    }

    void BridgeClient::prepare(double rate, int frames) {
        const auto active = std::isfinite(rate) && rate > 0;
        m_audioRequested.store(active);
        m_portReady.store(false);
        m_generation.store(BridgeNoAudioGeneration);
        const auto format = active ? Format{rate, static_cast<std::uint32_t>(std::max(1, frames))} : Format{};
        notifyAudio();
        boost::asio::post(m_io, [this, format] {
            m_requestedFormat = format;
            m_nextAudioConfigure = {};
            if (m_connection && m_connection->attached && !m_stopping) {
                m_tick.cancel();
                tick();
            }
        });
    }

    void BridgeClient::release() {
        m_audioRequested.store(false);
        m_portReady.store(false);
        m_generation.store(BridgeNoAudioGeneration);
        m_wantsOffline.store(false);
        m_host.store(HostTransportState::Unknown);
        notifyAudio();
        boost::asio::post(m_io, [this] {
            m_requestedFormat = {};
            m_nextAudioConfigure = {};
            setAudioError({});
            if (m_connection && m_connection->attached && !m_stopping)
                reconcile();
        });
    }

    void BridgeClient::process(std::span<float *const, BridgeMaxAudioChannels> outputs, int frames, double rate, HostTransportState host,
                               std::optional<std::int64_t> position, bool offline, Clock::time_point start) {
        if (frames <= 0 || rate <= 0 || !m_audioRequested.load())
            return;

        m_position.store(position.value_or(0));
        m_hasPosition.store(position.has_value());
        m_host.store(host);
        m_wantsOffline.store(offline);
        if ((!offline && host == HostTransportState::Unknown) ||
            ((offline || host == HostTransportState::Playing) && !position))
            return;

        if (offline) {
            for (;;) {
                const auto change = m_audioChange.load();
                const auto phase = m_offline.load();
                if (!m_online.load() || !m_audioRequested.load() || phase == Offline::Failed)
                    return;
                if (phase == Offline::Ready && m_portState.load() == AudioPortState::OfflineReady &&
                    m_generation.load() != BridgeNoAudioGeneration && m_portReady.load())
                    break;
                m_audioChange.wait(change);
            }
        } else if (m_acknowledgedHost.load() != host || m_portState.load() != AudioPortState::RealtimeReady ||
                   m_offline.load() != Offline::Idle) {
            return;
        }

        const auto generation = m_generation.load();
        if (generation == BridgeNoAudioGeneration || !m_portReady.load())
            return;
        std::unique_lock lock(m_audioMutex, std::try_to_lock);
        if (!lock || !m_audio || m_generation.load() != generation)
            return;

        const auto preview = !offline && host == HostTransportState::Stopped;
        const auto firstFrame = preview ? 0 : *position;
        const auto prefix = static_cast<int>(-std::clamp(firstFrame, -std::int64_t(frames), std::int64_t(0)));
        const auto duration = std::chrono::duration<double>(frames / rate);
        const auto realtimeDeadline = start + std::chrono::duration_cast<Clock::duration>(duration);
        for (int offset = prefix; offset < frames;) {
            if (!preview && firstFrame > std::numeric_limits<std::int64_t>::max() - offset)
                break;
            const auto count = std::min(static_cast<std::uint32_t>(frames - offset), m_audio->maxFrames());
            const AudioRequestV1 request{++m_sequence, preview ? 0 : firstFrame + offset, generation, count};
            const auto deadline = offline ? Clock::now() + connectionLease : realtimeDeadline;
            const auto result = m_audio->render(outputs, offset, request, deadline, offline, m_generation);
            if (result != AudioPort::RenderResult::Rendered) {
                if (result == AudioPort::RenderResult::DeadlineMissed)
                    m_missedDeadlines.fetch_add(1, std::memory_order_relaxed);
                else if (result == AudioPort::RenderResult::TransferFailed)
                    m_audioTransferErrors.fetch_add(1, std::memory_order_relaxed);
                break;
            }
            offset += static_cast<int>(count);
        }
    }

    void BridgeClient::setEditorVisible(bool visible) {
        boost::asio::post(m_io, [this, visible] {
            m_editorVisible = visible;
            if (m_connection && m_connection->attached && !m_stopping)
                reconcile();
        });
    }

    void BridgeClient::revealProject() {
        const auto processId = m_serverProcessId.load();
        if (processId != 0)
            yieldWindowActivation(processId);
        boost::asio::post(m_io, [this, processId] {
            if (m_connection && m_connection->attached && !m_stopping &&
                (processId == 0 || processId == m_serverProcessId.load()))
                send(ControlOpcode::RevealProject);
        });
    }

    void BridgeClient::projectAction(ProjectAction action) {
        boost::asio::post(m_io, [this, action] {
            const ProjectOperation operation{ControlOpcode::ProjectAction, action};
            if (!m_connection || !m_connection->attached || m_stopping) {
                recordProjectResult(projectResult(operation, ControlErrorCode::InvalidState, "DiffScope is disconnected."));
                return;
            }
            if (m_persistencePending || m_appliedRestoreIntent != m_restoreIntent) {
                recordProjectResult(projectResult(operation, ControlErrorCode::Busy));
                return;
            }

            const auto restoreIntent = m_restoreIntent;
            m_persistencePending = true;
            {
                const std::lock_guard lock(m_statusMutex);
                m_status.pendingProjectOperation = operation;
            }
            Bytes body(sizeof(ProjectActionRequestV1));
            writeField(body, offsetof(ProjectActionRequestV1, action), action);
            send(ControlOpcode::ProjectAction, body, [this, operation, restoreIntent](Reply reply) {
                m_persistencePending = false;
                const std::lock_guard lock(m_statusMutex);
                m_status.pendingProjectOperation.reset();
                if (reply.error == ControlErrorCode::None) {
                    if (restoreIntent != m_restoreIntent) {
                        reply.error = ControlErrorCode::Cancelled;
                    } else if (validStatePacket(reply.body, m_stateLimit)) {
                        m_status.storage = readField<BridgeStateKind>(reply.body, offsetof(BridgeStatePacketV1, kind));
                        m_status.externalPath = m_status.storage == BridgeStateKind::ExternalFile
                            ? utf8(ByteView(reply.body).subspan(BridgeStatePacketHeaderBytesV1))
                            : juce::String{};
                        m_cachedState = std::make_shared<const Bytes>(std::move(reply.body));
                        ++m_status.projectActionRevision;
                    } else {
                        reply.error = ControlErrorCode::InvalidState;
                        reply.detail = "DiffScope returned invalid project state.";
                    }
                }
                m_status.lastProjectOperation = projectResult(operation, reply.error, std::move(reply.detail));
            });
        });
    }

    void BridgeClient::getState(juce::MemoryBlock &destination) {
        struct SaveResult {
            std::shared_ptr<const Bytes> state;
            bool refreshed{};
            DiagnosticError error;
        };
        auto promise = std::make_shared<std::promise<SaveResult>>();
        auto result = promise->get_future();
        boost::asio::post(m_io, [this, promise] {
            if (!m_connection || !m_connection->attached || m_persistencePending ||
                m_appliedRestoreIntent != m_restoreIntent || m_stopping) {
                promise->set_value({cachedState()});
                return;
            }

            m_persistencePending = true;
            const auto restoreIntent = m_restoreIntent;
            send(ControlOpcode::SaveState, {}, [this, promise, restoreIntent](Reply reply) {
                m_persistencePending = false;
                if (reply.error == ControlErrorCode::None && restoreIntent == m_restoreIntent) {
                    if (validStatePacket(reply.body, m_stateLimit)) {
                        auto state = std::make_shared<const Bytes>(std::move(reply.body));
                        saveCachedState(state);
                        promise->set_value({std::move(state), true});
                        return;
                    }
                    reply.error = ControlErrorCode::InvalidState;
                    reply.detail = "DiffScope returned invalid project state.";
                }
                promise->set_value({cachedState(), false, {reply.error, std::move(reply.detail)}});
            });
        });

        const auto saved = result.wait_for(connectionLease) == std::future_status::ready
            ? result.get() : SaveResult{cachedState(), false, {ControlErrorCode::None, "The request to DiffScope timed out."}};
        if (saved.state)
            destination.replaceAll(saved.state->data(), saved.state->size());
        else
            destination.reset();
        const auto outcome = saved.refreshed ? ProjectResult::Outcome::Succeeded
            : saved.state ? ProjectResult::Outcome::CachedState : ProjectResult::Outcome::NoState;
        recordProjectResult({{ControlOpcode::SaveState}, outcome, saved.error});
    }

    void BridgeClient::setState(const void *data, int size) {
        if (size == 0)
            return;
        if (!data || size < 0 || !validStatePacket({static_cast<const std::uint8_t *>(data), static_cast<std::size_t>(size)})) {
            recordProjectResult(projectResult({ControlOpcode::RestoreState}, ControlErrorCode::InvalidState,
                                             "The DAW supplied invalid project state."));
            return;
        }
        const auto first = static_cast<const std::uint8_t *>(data);
        auto state = std::make_shared<const Bytes>(first, first + size);
        boost::asio::post(m_io, [this, state = std::move(state)] {
            saveCachedState(state);
            ++m_restoreIntent;
            m_nextRestore = {};
            if (m_connection && m_connection->attached && !m_stopping)
                reconcile();
        });
    }

    BridgeClient::Status BridgeClient::status() const {
        const std::lock_guard lock(m_statusMutex);
        auto status = m_status;
        status.audioRequested = m_audioRequested.load();
        status.host = m_host.load();
        status.hasPosition = m_hasPosition.load();
        status.hostAcknowledged = m_acknowledgedHost.load() == status.host;
        status.wantsOffline = m_wantsOffline.load();
        return status;
    }

    std::uint32_t BridgeClient::missedDeadlines() const {
        return m_missedDeadlines.load(std::memory_order_relaxed);
    }

    std::uint32_t BridgeClient::audioTransferErrors() const {
        return m_audioTransferErrors.load(std::memory_order_relaxed);
    }

    void BridgeClient::setAudioError(DiagnosticError error) {
        const std::lock_guard lock(m_statusMutex);
        m_status.audioError = std::move(error);
    }

    void BridgeClient::recordProjectResult(ProjectResult result, bool completesPending) {
        const std::lock_guard lock(m_statusMutex);
        if (completesPending)
            m_status.pendingProjectOperation.reset();
        m_status.lastProjectOperation = std::move(result);
    }

    BridgeClient::ProjectResult BridgeClient::projectResult(ProjectOperation operation, ControlErrorCode error, juce::String detail) {
        const auto outcome = error == ControlErrorCode::None ? ProjectResult::Outcome::Succeeded
            : error == ControlErrorCode::Cancelled ? ProjectResult::Outcome::Canceled : ProjectResult::Outcome::Failed;
        return {operation, outcome, {error, std::move(detail)}};
    }

    void BridgeClient::saveCachedState(const std::shared_ptr<const Bytes> &state) {
        const std::lock_guard lock(m_statusMutex);
        m_cachedState = state;
    }

    std::shared_ptr<const Bytes> BridgeClient::cachedState() const {
        const std::lock_guard lock(m_statusMutex);
        return m_cachedState;
    }

    bool BridgeClient::receiveStatus(ByteView body) {
        if (body.size() < statusPrefixBytes)
            return false;
        const auto pathSize = readField<std::uint16_t>(body, offsetof(StatusEventV1, externalPathBytes));
        const auto detailSize = readField<std::uint16_t>(body, offsetof(StatusEventV1, detailBytes));
        const auto audio = readField<AudioPortState>(body, offsetof(StatusEventV1, audioState));
        const auto project = readField<ProjectLoadState>(body, offsetof(StatusEventV1, projectState));
        const auto storage = readField<BridgeStateKind>(body, offsetof(StatusEventV1, storageKind));
        const auto visible = body[offsetof(StatusEventV1, windowVisible)];
        if (body.size() != statusPrefixBytes + pathSize + detailSize ||
            readField<std::uint16_t>(body, offsetof(StatusEventV1, reserved)) != 0 ||
            audio > AudioPortState::OfflineReady || project > ProjectLoadState::LoadFailed || visible > 1 ||
            (storage != BridgeStateKind::HostState && storage != BridgeStateKind::ExternalFile))
            return false;

        {
            const std::lock_guard lock(m_statusMutex);
            m_status.audio = audio;
            m_status.project = project;
            m_status.storage = storage;
            m_status.windowVisible = visible != 0;
            m_status.externalPath = utf8(body.subspan(statusPrefixBytes, pathSize));
            const auto error = readField<ControlErrorCode>(body, offsetof(StatusEventV1, lastError));
            const bool audioError = error == ControlErrorCode::AudioUnavailable || error == ControlErrorCode::Incompatible;
            m_status.serverAudioError = audioError
                ? DiagnosticError{error, utf8(body.subspan(statusPrefixBytes + pathSize, detailSize))}
                : DiagnosticError{};
        }

        if (m_portReady.load() && !m_configPending && m_appliedRestoreIntent == m_restoreIntent) {
            m_generation.store(readField<std::uint32_t>(body, offsetof(StatusEventV1, generation)));
            m_portState.store(audio);
        }
        if (m_awaitingTransportStatus) {
            m_acknowledgedHost.store(m_sentHost);
            m_awaitingTransportStatus = false;
            m_transportPending = false;
        }
        notifyAudio();
        return true;
    }

    bool BridgeClient::installAudioPort(ByteView body, const Format &format) {
        constexpr auto prefix = offsetof(ConfigureAudioReplyV1, names);
        if (body.size() < prefix)
            return false;
        const auto audioLength = readField<std::uint16_t>(body, offsetof(ConfigureAudioReplyV1, audioNameBytes));
        const auto wakeLength = readField<std::uint16_t>(body, offsetof(ConfigureAudioReplyV1, wakeNameBytes));
        const auto maxFrames = readField<std::uint32_t>(body, offsetof(ConfigureAudioReplyV1, maxFrames));
        if (body.size() != prefix + audioLength + wakeLength || maxFrames == 0 || maxFrames > format.frames)
            return false;
        const auto *names = reinterpret_cast<const char *>(body.data() + prefix);
        const std::string audioName(names, audioLength);
        const std::string wakeName(names + audioLength, wakeLength);
        const auto audioPrefix = std::string_view(BridgeAudioServicePrefix);
        const auto wakePrefix = std::string_view(BridgeWakeServicePrefix);
        if (!audioName.starts_with(audioPrefix) || !wakeName.starts_with(wakePrefix))
            return false;
        const auto token = std::string_view(audioName).substr(audioPrefix.size());
        if (token.size() != BridgeAudioPortTokenHexDigits || token != std::string_view(wakeName).substr(wakePrefix.size()) ||
            token.find_first_not_of("0123456789abcdef") != std::string_view::npos)
            return false;

        auto port = std::make_unique<AudioPort>();
        if (!port->open(audioName, wakeName, maxFrames))
            return false;
        const std::lock_guard lock(m_audioMutex);
        m_audio = std::move(port);
        m_portReady.store(true);
        {
            const std::lock_guard statusLock(m_statusMutex);
            m_status.audioFormat = AudioFormat{format.rate, maxFrames};
        }
        return true;
    }

    void BridgeClient::resetAudioPort() {
        m_generation.store(BridgeNoAudioGeneration);
        m_portReady.store(false);
        m_portState.store(AudioPortState::Unconfigured);
        m_offline.store(Offline::Idle);
        m_offlineIssued = false;
        ++m_offlineCycle;
        m_serverFormat = {};
        {
            const std::lock_guard lock(m_statusMutex);
            m_status.audioFormat.reset();
        }
        notifyAudio();
        const std::lock_guard lock(m_audioMutex);
        m_audio.reset();
    }

    void BridgeClient::notifyAudio() {
        m_audioChange.fetch_add(1);
        m_audioChange.notify_all();
    }

    void BridgeClient::reconcile() {
        if (m_editorVisible != m_sentVisible) {
            m_sentVisible = m_editorVisible;
            send(ControlOpcode::SetEditorVisible, Bytes{std::uint8_t(m_sentVisible)});
        }

        if (m_restoreIntent != m_appliedRestoreIntent) {
            if (!m_persistencePending && Clock::now() >= m_nextRestore) {
                const auto packet = cachedState();
                const auto intent = m_restoreIntent;
                const ProjectOperation operation{ControlOpcode::RestoreState};
                if (!packet || packet->size() > m_stateLimit) {
                    m_appliedRestoreIntent = intent;
                    recordProjectResult(projectResult(operation, ControlErrorCode::StateTooLarge), true);
                } else {
                    m_persistencePending = true;
                    {
                        const std::lock_guard lock(m_statusMutex);
                        m_status.pendingProjectOperation = operation;
                    }
                    m_generation.store(BridgeNoAudioGeneration);
                    m_offline.store(Offline::Idle);
                    m_offlineIssued = false;
                    ++m_offlineCycle;
                    send(ControlOpcode::RestoreState, *packet, [this, intent, operation](Reply reply) {
                        m_persistencePending = false;
                        if (reply.error == ControlErrorCode::Busy) {
                            m_nextRestore = Clock::now() + heartbeatInterval;
                        } else {
                            if (m_connection)
                                m_appliedRestoreIntent = intent;
                            recordProjectResult(projectResult(operation, reply.error, std::move(reply.detail)), true);
                        }
                        notifyAudio();
                    });
                }
            }
            return;
        }

        if (m_configPending)
            return;
        const auto format = m_requestedFormat;
        if (format != m_serverFormat || (format.frames != 0 && !m_portReady.load())) {
            if (Clock::now() < m_nextAudioConfigure)
                return;
            m_nextAudioConfigure = Clock::now() + heartbeatInterval;
            resetAudioPort();
            m_configPending = true;
            if (format.frames == 0) {
                send(ControlOpcode::ReleaseAudio, {}, [this](Reply) { m_configPending = false; });
                return;
            }
            Bytes body(sizeof(ConfigureAudioRequestV1));
            writeField(body, offsetof(ConfigureAudioRequestV1, sampleRate), format.rate);
            writeField(body, offsetof(ConfigureAudioRequestV1, maxFrames), format.frames);
            writeField(body, offsetof(ConfigureAudioRequestV1, channels), BridgeMaxAudioChannels);
            send(ControlOpcode::ConfigureAudio, body, [this, format](Reply reply) {
                m_configPending = false;
                m_serverFormat = format;
                if (m_connection && format == m_requestedFormat) {
                    if (reply.error == ControlErrorCode::None && !installAudioPort(reply.body, format))
                        reply.error = ControlErrorCode::AudioUnavailable;
                    setAudioError({reply.error, std::move(reply.detail)});
                    if (reply.error != ControlErrorCode::None)
                        m_offline.store(Offline::Failed);
                }
                notifyAudio();
            });
            return;
        }
        if (!m_portReady.load())
            return;

        const auto host = m_host.load();
        if (m_sentHost != host && !m_transportPending) {
            m_transportPending = true;
            const auto previous = m_sentHost;
            m_sentHost = host;
            const auto position = m_hasPosition.load() ? std::optional(m_position.load()) : std::nullopt;
            send(ControlOpcode::Transport, transportBody(host, position), [this, previous](Reply reply) {
                if (reply.error == ControlErrorCode::None) {
                    m_awaitingTransportStatus = true;
                } else {
                    m_sentHost = previous;
                    m_transportPending = false;
                }
            });
        }

        const auto offline = m_wantsOffline.load();
        if (offline != m_offlineIssued) {
            m_offlineIssued = offline;
            setAudioError({});
            const auto cycle = ++m_offlineCycle;
            m_generation.store(BridgeNoAudioGeneration);
            m_offline.store(offline ? Offline::Preparing : Offline::Idle);
            send(offline ? ControlOpcode::BeginOffline : ControlOpcode::EndOffline, {}, [this, offline, cycle](Reply reply) {
                if (cycle != m_offlineCycle)
                    return;
                if (offline) {
                    if (reply.error == ControlErrorCode::None &&
                        (reply.body.size() != sizeof(AudioGenerationReplyV1) ||
                         readField<std::uint32_t>(reply.body, offsetof(AudioGenerationReplyV1, generation)) == BridgeNoAudioGeneration))
                        reply.error = ControlErrorCode::PreparationFailed;
                    setAudioError({reply.error, std::move(reply.detail)});
                    m_offline.store(reply.error == ControlErrorCode::None ? Offline::Ready : Offline::Failed);
                }
                notifyAudio();
            });
        }
    }

}
