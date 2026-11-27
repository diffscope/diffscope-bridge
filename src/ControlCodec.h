#ifndef DIFFSCOPE_BRIDGE_CONTROLCODEC_H
#define DIFFSCOPE_BRIDGE_CONTROLCODEC_H

#include <bit>
#include <cstdint>
#include <cstring>
#include <span>
#include <vector>

#include <DiffScopeBridgeProtocol.h>

namespace DiffScopeBridge {

    using Bytes = std::vector<std::uint8_t>;
    using ByteView = std::span<const std::uint8_t>;

    inline constexpr std::uint32_t maximumStateBytes = 128 * 1024 * 1024;
    static_assert(std::endian::native == std::endian::little);

    template <typename T>
    T readField(ByteView buffer, std::size_t offset) {
        T value;
        std::memcpy(&value, buffer.data() + offset, sizeof(value));
        return value;
    }

    template <typename T>
    void writeField(Bytes &buffer, std::size_t offset, T value) {
        std::memcpy(buffer.data() + offset, &value, sizeof(value));
    }

    inline bool validStatePacket(ByteView packet, std::uint32_t limit = maximumStateBytes) {
        if (packet.size() <= BridgeStatePacketHeaderBytesV1 || packet.size() > limit)
            return false;
        const auto kind = readField<BridgeStateKind>(packet, offsetof(BridgeStatePacketV1, kind));
        return (kind == BridgeStateKind::ExternalFile || kind == BridgeStateKind::HostState) &&
               readField<std::uint16_t>(packet, offsetof(BridgeStatePacketV1, version)) == BridgeStateVersionV1 &&
               packet[offsetof(BridgeStatePacketV1, reserved)] == 0;
    }

}

#endif
