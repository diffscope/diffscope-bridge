#include "ControlStream.h"

#include <string>
#include <windows.h>

#include <DiffScopeBridgeProtocol.h>

namespace DiffScopeBridge {

    ControlStream::ControlStream(boost::asio::io_context &io) : m_stream(io) {
    }

    void ControlStream::connect(ConnectHandler handler) {
        const std::string name(BridgeControlEndpointName);
        const auto path = std::wstring(LR"(\\.\pipe\)") + std::wstring(name.begin(), name.end());
        const auto handle = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                                        OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
        Error error;
        if (handle == INVALID_HANDLE_VALUE) {
            error.assign(static_cast<int>(GetLastError()), boost::system::system_category());
        } else {
            m_stream.assign(handle, error);
            if (error)
                CloseHandle(handle);
        }
        handler(error);
    }

    void ControlStream::close() {
        Error ignored;
        m_stream.close(ignored);
    }

    std::uint32_t ControlStream::serverProcessId() {
        ULONG pipeServerProcessId{};
        if (!GetNamedPipeServerProcessId(m_stream.native_handle(), &pipeServerProcessId))
            return 0;
        return pipeServerProcessId;
    }

}
