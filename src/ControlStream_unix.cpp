#include "ControlStream.h"

#include <cerrno>
#include <cstdlib>
#include <string>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <DiffScopeBridgeProtocol.h>

namespace DiffScopeBridge {

    namespace {

        std::string runtimeDirectory() {
#ifdef __APPLE__
            const auto size = confstr(_CS_DARWIN_USER_TEMP_DIR, nullptr, 0);
            if (size == 0)
                return {};
            std::string directory(size, '\0');
            if (confstr(_CS_DARWIN_USER_TEMP_DIR, directory.data(), directory.size()) != size)
                return {};
            directory.pop_back();
            return directory;
#else
            const auto *directory = std::getenv("XDG_RUNTIME_DIR");
            return directory ? directory : "";
#endif
        }

    }

    ControlStream::ControlStream(boost::asio::io_context &io) : m_stream(io) {
    }

    void ControlStream::connect(ConnectHandler handler) {
        auto path = runtimeDirectory();
        if (path.empty() || path.front() != '/') {
            handler(Error(ENOENT, boost::system::generic_category()));
            return;
        }
        if (path.back() != '/')
            path += '/';
        path += BridgeControlEndpointName;
        if (path.size() >= sizeof(sockaddr_un{}.sun_path)) {
            handler(Error(ENAMETOOLONG, boost::system::generic_category()));
            return;
        }
        m_stream.async_connect(boost::asio::local::stream_protocol::endpoint(path), std::move(handler));
    }

    void ControlStream::close() {
        Error ignored;
        m_stream.close(ignored);
    }

    std::uint32_t ControlStream::serverProcessId() {
#ifdef __APPLE__
        pid_t peerProcessId{};
        socklen_t size = sizeof(peerProcessId);
        if (getsockopt(m_stream.native_handle(), SOL_LOCAL, LOCAL_PEERPID, &peerProcessId, &size) != 0 ||
            size != sizeof(peerProcessId) || peerProcessId <= 0)
            return 0;
        return static_cast<std::uint32_t>(peerProcessId);
#else
        return 0;
#endif
    }

}
