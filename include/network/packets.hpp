#pragma once

#include <cstdint>
#include <functional>
#include <unordered_map>
#include <memory>
#include "network/frame.hpp"

// Forward declare Connection (defined in tcp_server)
namespace net { class Connection; }

using PacketHandler = std::function<void(std::shared_ptr<net::Connection>, const FrameResult&)>;

class PacketRegistry {
public:
    void register_handler(uint16_t packet_id, PacketHandler h);
    void dispatch(std::shared_ptr<net::Connection> conn, const FrameResult& fr) const;

private:
    std::unordered_map<uint16_t, PacketHandler> handlers_;
};
