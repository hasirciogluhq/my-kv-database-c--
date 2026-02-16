#include "network/tcp_server.hpp"
#include "network/frame.hpp"
#include "network/buffer.hpp"
#include <boost/asio/co_spawn.hpp>
#include <boost/asio/detached.hpp>
#include <boost/asio/use_awaitable.hpp>
#include <boost/asio/this_coro.hpp>
#include <iostream>
#include <array>

using namespace net;
using boost::asio::awaitable;
using boost::asio::use_awaitable;

Connection::Connection(tcp::socket socket, PacketRegistry &registry)
    : socket_(std::move(socket)), registry_(registry)
{
}

void Connection::start()
{
    auto self = shared_from_this();
    boost::asio::co_spawn(socket_.get_executor(), run(), boost::asio::detached);
}

tcp::socket &Connection::socket() { return socket_; }

void Connection::send(uint16_t packet_id, const CBuffer &payload)
{
    // fire-and-forget: co_spawn a coroutine to perform the write
    auto sock = &socket_;
    auto out = std::make_shared<std::vector<uint8_t>>();
    uint16_t pid_be = htons(packet_id);
    uint32_t len_be = htonl(static_cast<uint32_t>(payload.size()));
    const uint8_t *ppid = reinterpret_cast<const uint8_t *>(&pid_be);
    out->insert(out->end(), ppid, ppid + sizeof(pid_be));
    const uint8_t *plen = reinterpret_cast<const uint8_t *>(&len_be);
    out->insert(out->end(), plen, plen + sizeof(len_be));
    if (payload.size() > 0)
    {
        auto v = payload.to_vector();
        out->insert(out->end(), v.begin(), v.end());
    }

    boost::asio::co_spawn(socket_.get_executor(), [out, sock]() -> awaitable<void>
                          {
        boost::system::error_code ec;
        co_await boost::asio::async_write(*sock, boost::asio::buffer(*out), use_awaitable);
        co_return; }, boost::asio::detached);
}

awaitable_void Connection::async_send(uint16_t packet_id, const CBuffer &payload)
{
    uint16_t pid_be = htons(packet_id);
    uint32_t len_be = htonl(static_cast<uint32_t>(payload.size()));
    std::vector<uint8_t> out;
    out.reserve(sizeof(pid_be) + sizeof(len_be) + payload.size());
    const uint8_t *ppid = reinterpret_cast<const uint8_t *>(&pid_be);
    out.insert(out.end(), ppid, ppid + sizeof(pid_be));
    const uint8_t *plen = reinterpret_cast<const uint8_t *>(&len_be);
    out.insert(out.end(), plen, plen + sizeof(len_be));
    if (payload.size() > 0)
    {
        auto v = payload.to_vector();
        out.insert(out.end(), v.begin(), v.end());
    }

    co_await boost::asio::async_write(socket_, boost::asio::buffer(out), use_awaitable);
}

awaitable_void Connection::run()
{
    try
    {
        for (;;)
        {
            std::array<uint8_t, 6> header{};
            co_await boost::asio::async_read(socket_, boost::asio::buffer(header), use_awaitable);

            uint16_t pid = 0;
            uint32_t len = 0;
            std::memcpy(&pid, header.data(), sizeof(pid));
            std::memcpy(&len, header.data() + sizeof(pid), sizeof(len));
            pid = ntohs(pid);
            len = ntohl(len);

            FrameResult fr;
            fr.packet_id = pid;

            if (len > 0)
            {
                std::vector<uint8_t> payload(len);
                co_await boost::asio::async_read(socket_, boost::asio::buffer(payload), use_awaitable);
                fr.payload.append(payload.data(), payload.size());
            }

            // Dispatch to handler (synchronous handler)
            registry_.dispatch(shared_from_this(), fr);
        }
    }
    catch (const std::exception &e)
    {
        // connection closed or error
        // std::cerr << "Connection closed: " << e.what() << "\n";
    }
    co_return;
}

TcpServer::TcpServer(boost::asio::io_context &ctx, unsigned short port, PacketRegistry &reg)
    : ctx_(ctx), port_(port), registry_(reg)
{
}

void TcpServer::start()
{
    tcp::acceptor acceptor(ctx_, {tcp::v4(), port_});
    boost::asio::co_spawn(ctx_, accept_loop(std::move(acceptor)), boost::asio::detached);
}

awaitable_void TcpServer::accept_loop(tcp::acceptor acceptor)
{
    for (;;)
    {
        tcp::socket socket = co_await acceptor.async_accept(use_awaitable);
        auto conn = std::make_shared<Connection>(std::move(socket), registry_);
        conn->start();
    }
}
