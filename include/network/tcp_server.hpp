#pragma once

#include <boost/asio.hpp>
#include <boost/asio/awaitable.hpp>
#include <memory>
#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include <mutex>
#include <future>
#include "network/frame.hpp"
#include "network/packets.hpp"

namespace net {

using tcp = boost::asio::ip::tcp;
using awaitable_void = boost::asio::awaitable<void>;

class Connection : public std::enable_shared_from_this<Connection> {
public:
    Connection(tcp::socket socket, PacketRegistry& registry);
    void start();

    // fire-and-forget send from non-coroutine contexts (corr_id = 0)
    void send(uint16_t packet_id, const CBuffer& payload);

    // fire-and-forget send with explicit corr_id
    void send(uint16_t packet_id, uint32_t corr_id, const CBuffer& payload);

    // awaitable send (for coroutines, corr_id = 0)
    awaitable_void async_send(uint16_t packet_id, const CBuffer& payload);

    // awaitable send with explicit corr_id
    awaitable_void async_send(uint16_t packet_id, uint32_t corr_id, const CBuffer& payload);

    // RPC call: send request and wait for response (returns FrameResult)
    // Returns a future that will be fulfilled when response arrives
    std::future<FrameResult> send_rpc(uint16_t packet_id, const CBuffer& payload);

    // awaitable RPC call (for coroutines)
    awaitable_void async_send_rpc(uint16_t packet_id, const CBuffer& payload, 
                                   std::function<void(const FrameResult&)> response_handler);

    // Helper for handlers to send response with same corr_id
    void send_response(uint32_t corr_id, uint16_t response_packet_id, const CBuffer& payload);

    tcp::socket& socket();

private:
    awaitable_void run();
    uint32_t generate_corr_id();
    // Returns true if this was an RPC response (handled), false if it's a new RPC request
    bool handle_rpc_response(const FrameResult& fr);

    tcp::socket socket_;
    PacketRegistry& registry_;
    
    // RPC state
    std::mutex rpc_mutex_;
    uint32_t next_corr_id_{1};
    std::unordered_map<uint32_t, std::promise<FrameResult>> pending_rpcs_;
    
    // Client-initiated RPC tracking: track which corr_id's were sent by client
    // This prevents client from manipulating corr_id to intercept other clients' responses
    std::unordered_set<uint32_t> client_initiated_corr_ids_;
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
