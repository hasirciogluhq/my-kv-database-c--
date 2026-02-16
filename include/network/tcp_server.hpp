#pragma once

#include <boost/asio.hpp>
#include <boost/asio/awaitable.hpp>
#include <memory>
#include <cstdint>
#include "network/frame.hpp"
#include "network/packets.hpp"

namespace net {

using tcp = boost::asio::ip::tcp;
using awaitable_void = boost::asio::awaitable<void>;

class Connection : public std::enable_shared_from_this<Connection> {
public:
    Connection(tcp::socket socket, PacketRegistry& registry);
    void start();

    // fire-and-forget send from non-coroutine contexts
    void send(uint16_t packet_id, const CBuffer& payload);

    // awaitable send (for coroutines)
    awaitable_void async_send(uint16_t packet_id, const CBuffer& payload);

    tcp::socket& socket();

private:
    awaitable_void run();

    tcp::socket socket_;
    PacketRegistry& registry_;
};

class TcpServer {
public:
    TcpServer(boost::asio::io_context& ctx, unsigned short port, PacketRegistry& reg);
    void start();

private:
    awaitable_void accept_loop(tcp::acceptor acceptor);

    boost::asio::io_context& ctx_;
    unsigned short port_;
    PacketRegistry& registry_;
};

} // namespace net
