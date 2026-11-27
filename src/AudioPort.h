#ifndef DIFFSCOPE_BRIDGE_AUDIOPORT_H
#define DIFFSCOPE_BRIDGE_AUDIOPORT_H

#include <atomic>
#include <chrono>
#include <cstdint>
#include <optional>
#include <span>
#include <string>

#include <DiffScopeBridgeProtocol.h>
#include <iox2/iceoryx2.hpp>

namespace DiffScopeBridge {

    class AudioPort {
    public:
        using Clock = std::chrono::steady_clock;

        enum class RenderResult { Rendered, NotReady, Cancelled, DeadlineMissed, TransferFailed };

        bool open(const std::string &audioName, const std::string &wakeName, std::uint32_t maxFrames);
        RenderResult render(std::span<float *const, BridgeMaxAudioChannels> outputs, int offset, const AudioRequestV1 &request,
                            Clock::time_point deadline, bool offline, const std::atomic<std::uint32_t> &generation);

        std::uint32_t maxFrames() const;

    private:
        static constexpr auto ipc = iox2::ServiceType::Ipc;
        using Samples = iox2::bb::Slice<AudioSampleV1>;
        using Client = iox2::Client<ipc, AudioRequestV1, void, Samples, AudioReplyHeaderV1>;

        std::optional<iox2::Node<ipc>> m_node;
        std::optional<Client> m_client;
        std::optional<iox2::Notifier<ipc>> m_notifier;
        std::uint32_t m_maxFrames{};
    };

}

#endif
