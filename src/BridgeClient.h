#ifndef DIFFSCOPE_BRIDGE_BRIDGECLIENT_H
#define DIFFSCOPE_BRIDGE_BRIDGECLIENT_H

#include <array>
#include <atomic>
#include <chrono>
#include <compare>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <thread>

#include <boost/asio/io_context.hpp>
#include <boost/asio/steady_timer.hpp>
#include <juce_core/juce_core.h>

#include <ControlCodec.h>

namespace DiffScopeBridge {

    class AudioPort;

    class BridgeClient {
    public:
        using Clock = std::chrono::steady_clock;

        enum class ConnectionState { Connecting, Connected, Disconnected, Incompatible };

        struct DiagnosticError {
            ControlErrorCode code = ControlErrorCode::None;
            juce::String detail;
        };

        struct AudioFormat {
            double sampleRate{};
            std::uint32_t maxFrames{};
        };

        struct ProjectOperation {
            ControlOpcode opcode;
            std::optional<ProjectAction> action{};
        };

        struct ProjectResult {
            enum class Outcome { Succeeded, Failed, Canceled, CachedState, NoState };

            ProjectOperation operation;
            Outcome outcome;
            DiagnosticError error;
        };

        struct Status {
            ConnectionState connection = ConnectionState::Connecting;
            ProjectLoadState project = ProjectLoadState::Ready;
            AudioPortState audio = AudioPortState::Unconfigured;
            BridgeStateKind storage = BridgeStateKind::HostState;
            DiagnosticError audioError;
            DiagnosticError serverAudioError;
            std::optional<AudioFormat> audioFormat;
            std::optional<ProjectOperation> pendingProjectOperation;
            std::optional<ProjectResult> lastProjectOperation;
            juce::String externalPath;
            HostTransportState host = HostTransportState::Unknown;
            std::uint64_t projectActionRevision{};
            bool windowVisible{};
            bool audioRequested{};
            bool hostAcknowledged{};
            bool hasPosition{};
            bool wantsOffline{};
        };

        BridgeClient();
        ~BridgeClient();
        BridgeClient(const BridgeClient &) = delete;
        BridgeClient &operator=(const BridgeClient &) = delete;

        void prepare(double rate, int frames);
        void release();
        void process(std::span<float *const, BridgeMaxAudioChannels> outputs, int frames, double rate, HostTransportState host,
                     std::optional<std::int64_t> position, bool offline, Clock::time_point start);
        void setEditorVisible(bool visible);
        /** Requests activation from the editor thread so the host can yield activation first. */
        void revealProject();
        void projectAction(ProjectAction action);
        void getState(juce::MemoryBlock &destination);
        void setState(const void *data, int size);
        Status status() const;
        std::uint32_t missedDeadlines() const;
        std::uint32_t audioTransferErrors() const;

    private:
        struct Connection;
        struct Reply {
            ControlErrorCode error = ControlErrorCode::None;
            Bytes body;
            juce::String detail;
        };
        struct Format {
            double rate{};
            std::uint32_t frames{};
            auto operator<=>(const Format &) const = default;
        };
        enum class Offline { Idle, Preparing, Ready, Failed };
        using ReplyHandler = std::function<void(Reply)>;

        void tick();
        void connect();
        void disconnect(const std::shared_ptr<Connection> &connection);
        void readHeader(const std::shared_ptr<Connection> &connection);
        void readBody(const std::shared_ptr<Connection> &connection, std::size_t offset);
        void receive(const std::shared_ptr<Connection> &connection);
        void write(const std::shared_ptr<Connection> &connection);
        void send(ControlOpcode opcode, ByteView body = {}, ReplyHandler callback = {});
        void reconcile();
        bool receiveStatus(ByteView body);
        void setAudioError(DiagnosticError error);
        void recordProjectResult(ProjectResult result, bool completesPending = false);
        static ProjectResult projectResult(ProjectOperation operation, ControlErrorCode error, juce::String detail = {});
        void saveCachedState(const std::shared_ptr<const Bytes> &state);
        std::shared_ptr<const Bytes> cachedState() const;
        bool installAudioPort(ByteView body, const Format &format);
        void resetAudioPort();
        void notifyAudio();
        void shutdown();

        boost::asio::io_context m_io;
        boost::asio::steady_timer m_tick{m_io};
        boost::asio::steady_timer m_shutdownTimer{m_io};
        std::shared_ptr<Connection> m_connection;
        std::array<std::uint8_t, sizeof(AttachRequestV1::instanceId)> m_instanceId{};
        Clock::time_point m_nextConnect{};
        Clock::time_point m_nextAudioConfigure{};
        Clock::time_point m_nextRestore{};
        Format m_requestedFormat;
        Format m_serverFormat;
        std::uint32_t m_stateLimit = maximumStateBytes;
        std::atomic<std::uint32_t> m_serverProcessId{};
        std::uint64_t m_restoreIntent{};
        std::uint64_t m_appliedRestoreIntent{};
        std::uint64_t m_offlineCycle{};
        bool m_editorVisible{};
        bool m_sentVisible{};
        bool m_configPending{};
        bool m_persistencePending{};
        bool m_offlineIssued{};
        bool m_transportPending{};
        bool m_awaitingTransportStatus{};
        bool m_stopping{};
        HostTransportState m_sentHost = HostTransportState::Unknown;
        std::atomic<HostTransportState> m_host{HostTransportState::Unknown};
        std::atomic<HostTransportState> m_acknowledgedHost{HostTransportState::Unknown};
        std::atomic<std::int64_t> m_position{};
        std::atomic<bool> m_hasPosition{};
        std::atomic<bool> m_wantsOffline{};
        std::atomic<bool> m_online{};
        std::atomic<bool> m_audioRequested{};
        std::atomic<bool> m_portReady{};
        std::atomic<Offline> m_offline{Offline::Idle};
        std::atomic<AudioPortState> m_portState{AudioPortState::Unconfigured};
        std::atomic<std::uint32_t> m_generation{};
        std::atomic<std::uint64_t> m_audioChange{};
        std::atomic<std::uint32_t> m_missedDeadlines{};
        std::atomic<std::uint32_t> m_audioTransferErrors{};
        std::uint64_t m_sequence{};
        std::mutex m_audioMutex;
        std::unique_ptr<AudioPort> m_audio;
        mutable std::mutex m_statusMutex;
        Status m_status;
        std::shared_ptr<const Bytes> m_cachedState;
        std::thread m_thread;
    };

}

#endif
