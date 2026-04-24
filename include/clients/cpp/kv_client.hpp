#pragma once

#include <boost/asio.hpp>
#include <atomic>
#include <optional>
#include <string>

#include "kv/protocol.hpp"
#include "network/buffer.hpp"
#include "network/frame.hpp"

namespace kv::client {

class KvClient {
public:
    KvClient(std::string host = "127.0.0.1", unsigned short port = 9000);

    void connect();
    void close();

    void put(const std::string& key, const std::string& value);
    std::optional<std::string> get(const std::string& key);
    void remove(const std::string& key);
    void flush();
    void compact();

private:
    FrameResult request(std::uint16_t packet_id, const CBuffer& payload);
    void expect_ok(const FrameResult& frame);

    std::string host_;
    unsigned short port_;
    boost::asio::io_context io_;
    boost::asio::ip::tcp::socket socket_;
    std::atomic<std::uint32_t> next_corr_id_{1};
};

} // namespace kv::client
