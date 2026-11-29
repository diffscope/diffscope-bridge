#ifndef DIFFSCOPE_BRIDGE_CONTROLSTREAM_H
#define DIFFSCOPE_BRIDGE_CONTROLSTREAM_H

#include <cstdint>
#include <functional>
#include <utility>

#include <boost/asio/io_context.hpp>
#include <boost/asio/read.hpp>
#include <boost/asio/write.hpp>
#ifdef _WIN32
#include <boost/asio/windows/stream_handle.hpp>
#else
#include <boost/asio/local/stream_protocol.hpp>
#endif

namespace DiffScopeBridge {

    class ControlStream {
    public:
        using Error = boost::system::error_code;
        using ConnectHandler = std::function<void(Error)>;

        explicit ControlStream(boost::asio::io_context &io);
        void connect(ConnectHandler handler);
        void close();
        std::uint32_t serverProcessId();

        template <typename Handler>
        void read(boost::asio::mutable_buffer buffer, Handler handler) {
            boost::asio::async_read(m_stream, buffer, std::move(handler));
        }

        template <typename Handler>
        void write(boost::asio::const_buffer buffer, Handler handler) {
            boost::asio::async_write(m_stream, buffer, std::move(handler));
        }

    private:
#ifdef _WIN32
        boost::asio::windows::stream_handle m_stream;
#else
        boost::asio::local::stream_protocol::socket m_stream;
#endif
    };

}

#endif
