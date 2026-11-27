#include "AudioPort.h"

#include <algorithm>
#include <thread>
#include <utility>

#ifdef _WIN32
#include <windows.h>
#endif

namespace DiffScopeBridge {

    namespace {

        constexpr auto offlineResponsePollInterval = std::chrono::milliseconds(1);

        void pauseRealtimePoll() {
#ifdef _WIN32
            YieldProcessor();
#else
            std::this_thread::yield();
#endif
        }

    }

    bool AudioPort::open(const std::string &audioName, const std::string &wakeName, std::uint32_t maxFrames) {
        auto requestName = iox2::ServiceName::create(audioName.c_str());
        auto eventName = iox2::ServiceName::create(wakeName.c_str());
        if (!requestName.has_value() || !eventName.has_value())
            return false;

        auto node = iox2::NodeBuilder().signal_handling_mode(iox2::SignalHandlingMode::Disabled).create<ipc>();
        if (!node.has_value())
            return false;
        auto audio = node.value().service_builder(requestName.value()).request_response<AudioRequestV1, Samples>()
            .response_user_header<AudioReplyHeaderV1>().enable_safe_overflow_for_responses(true).open();
        auto wake = node.value().service_builder(eventName.value()).event().open();
        if (!audio.has_value() || !wake.has_value() || audio.value().dynamic_config().number_of_servers() == 0)
            return false;
        auto client = audio.value().client_builder().backpressure_strategy(iox2::BackpressureStrategy::DiscardData).create();
        auto notifier = wake.value().notifier_builder().create();
        if (!client.has_value() || !notifier.has_value())
            return false;

        m_node.emplace(std::move(node.value()));
        m_client.emplace(std::move(client.value()));
        m_notifier.emplace(std::move(notifier.value()));
        m_maxFrames = maxFrames;
        return true;
    }

    AudioPort::RenderResult AudioPort::render(std::span<float *const, BridgeMaxAudioChannels> outputs, int offset, const AudioRequestV1 &request,
                                              Clock::time_point deadline, bool offline, const std::atomic<std::uint32_t> &generation) {
        if (generation.load() != request.generation)
            return RenderResult::Cancelled;
        if (Clock::now() >= deadline)
            return RenderResult::DeadlineMissed;
        auto loan = m_client->loan_uninit();
        if (!loan.has_value())
            return RenderResult::TransferFailed;
        auto sent = send(loan.value().write_payload(AudioRequestV1(request)));
        if (!sent.has_value())
            return RenderResult::TransferFailed;

        auto &pending = sent.value();
        if (pending.number_of_server_connections() == 0)
            return RenderResult::TransferFailed;
        (void) m_notifier->notify();

        bool requestClosed = false;
        for (;;) {
            if (generation.load() != request.generation)
                return RenderResult::Cancelled;
            if (Clock::now() >= deadline)
                return RenderResult::DeadlineMissed;
            auto reply = pending.receive();
            if (!reply.has_value())
                return RenderResult::TransferFailed;
            if (reply.value().has_value()) {
                auto &response = reply.value().value();
                const auto &header = response.user_header();
                const auto &echo = header.request;
                const auto &samples = response.payload();
                if (header.reserved != 0 || echo.sequence != request.sequence || echo.generation != request.generation ||
                    echo.projectFrame != request.projectFrame || echo.frames != request.frames)
                    return RenderResult::TransferFailed;
                if (generation.load() != request.generation)
                    return RenderResult::Cancelled;
                if (samples.number_of_elements() == 0) {
                    if (header.status == AudioReplyStatus::NotReady)
                        return RenderResult::NotReady;
                    if (header.status == AudioReplyStatus::Cancelled)
                        return RenderResult::Cancelled;
                }
                if (header.status != AudioReplyStatus::Ok || samples.number_of_elements() != std::size_t(request.frames) * outputs.size())
                    return RenderResult::TransferFailed;
                if (Clock::now() >= deadline)
                    return RenderResult::DeadlineMissed;
                for (std::size_t channel = 0; channel < outputs.size(); ++channel)
                    if (auto *output = outputs[channel])
                        std::copy_n(samples.data() + channel * request.frames, request.frames, output + offset);
                return RenderResult::Rendered;
            }
            if (requestClosed)
                return RenderResult::TransferFailed;
            // A response can be queued between receive() and the server closing the request.
            requestClosed = !pending.is_connected();
            if (requestClosed)
                continue;
            if (offline)
                std::this_thread::sleep_for(offlineResponsePollInterval);
            else
                pauseRealtimePoll();
        }
    }

    std::uint32_t AudioPort::maxFrames() const {
        return m_maxFrames;
    }

}
