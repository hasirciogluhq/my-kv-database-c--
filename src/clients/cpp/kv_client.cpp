#include "clients/cpp/kv_client.hpp"

#include <arpa/inet.h>
#include <cstring>
#include <stdexcept>
#include <vector>

namespace kv::client {
namespace {

void send_frame(boost::asio::ip::tcp::socket& socket, std::uint16_t packet_id, std::uint32_t corr_id, const CBuffer& payload) {
    std::uint16_t pid_be = htons(packet_id);
    std::uint32_t corr_be = htonl(corr_id);
    std::uint32_t len_be = htonl(static_cast<std::uint32_t>(payload.size()));
    std::vector<std::uint8_t> out;
    out.reserve(10 + payload.size());
    out.insert(out.end(), reinterpret_cast<std::uint8_t*>(&pid_be), reinterpret_cast<std::uint8_t*>(&pid_be) + sizeof(pid_be));
    out.insert(out.end(), reinterpret_cast<std::uint8_t*>(&corr_be), reinterpret_cast<std::uint8_t*>(&corr_be) + sizeof(corr_be));
    out.insert(out.end(), reinterpret_cast<std::uint8_t*>(&len_be), reinterpret_cast<std::uint8_t*>(&len_be) + sizeof(len_be));
    auto body = payload.to_vector();
    out.insert(out.end(), body.begin(), body.end());
    boost::asio::write(socket, boost::asio::buffer(out));
}

FrameResult read_frame(boost::asio::ip::tcp::socket& socket) {
    FrameResult frame;
    std::array<std::uint8_t, 10> header{};
    boost::asio::read(socket, boost::asio::buffer(header));

    std::uint16_t pid{};
    std::uint32_t corr{};
    std::uint32_t len{};
    std::memcpy(&pid, header.data(), sizeof(pid));
    std::memcpy(&corr, header.data() + sizeof(pid), sizeof(corr));
    std::memcpy(&len, header.data() + sizeof(pid) + sizeof(corr), sizeof(len));
    frame.packet_id = ntohs(pid);
    frame.corr_id = ntohl(corr);
    len = ntohl(len);

    if (len > 0) {
        std::vector<std::uint8_t> payload(len);
        boost::asio::read(socket, boost::asio::buffer(payload));
        frame.payload.append(payload.data(), payload.size());
    }
    return frame;
}

} // namespace

KvClient::KvClient(std::string host, unsigned short port)
    : host_(std::move(host)), port_(port), socket_(io_) {}

void KvClient::connect() {
    boost::asio::ip::tcp::resolver resolver(io_);
    auto endpoints = resolver.resolve(host_, std::to_string(port_));
    boost::asio::connect(socket_, endpoints);
}

void KvClient::close() {
    boost::system::error_code ignored;
    socket_.close(ignored);
}

void KvClient::put(const std::string& key, const std::string& value) {
    CBuffer payload;
    payload.append_string(key);
    payload.append_string(value);
    expect_ok(request(protocol::packet_put, payload));
}

std::optional<std::string> KvClient::get(const std::string& key) {
    CBuffer payload;
    payload.append_string(key);
    auto frame = request(protocol::packet_get, payload);
    if (frame.packet_id != protocol::packet_response || frame.payload.empty()) {
        throw std::runtime_error("invalid get response");
    }
    auto status = frame.payload.read_uint8();
    if (status == protocol::status_not_found) return std::nullopt;
    if (status == protocol::status_error) throw std::runtime_error(frame.payload.read_string());
    return frame.payload.read_string();
}

void KvClient::remove(const std::string& key) {
    CBuffer payload;
    payload.append_string(key);
    expect_ok(request(protocol::packet_delete, payload));
}

void KvClient::flush() {
    CBuffer payload;
    expect_ok(request(protocol::packet_flush, payload));
}

void KvClient::compact() {
    CBuffer payload;
    expect_ok(request(protocol::packet_compact, payload));
}

FrameResult KvClient::request(std::uint16_t packet_id, const CBuffer& payload) {
    auto corr_id = next_corr_id_++;
    if (corr_id == 0) corr_id = next_corr_id_++;
    send_frame(socket_, packet_id, corr_id, payload);
    auto frame = read_frame(socket_);
    if (frame.corr_id != corr_id) throw std::runtime_error("correlation id mismatch");
    return frame;
}

void KvClient::expect_ok(const FrameResult& frame) {
    if (frame.packet_id != protocol::packet_response || frame.payload.empty()) {
        throw std::runtime_error("invalid response");
    }
    CBuffer payload = frame.payload;
    auto status = payload.read_uint8();
    if (status == protocol::status_error) throw std::runtime_error(payload.read_string());
    if (status != protocol::status_ok) throw std::runtime_error("operation failed");
}

} // namespace kv::client
