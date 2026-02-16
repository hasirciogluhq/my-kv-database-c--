#include "network/packets.hpp"

void PacketRegistry::register_handler(uint16_t packet_id, PacketHandler h)
{
    handlers_[packet_id] = std::move(h);
}

void PacketRegistry::dispatch(std::shared_ptr<net::Connection> conn, const FrameResult& fr) const
{
    auto it = handlers_.find(fr.packet_id);
    if (it != handlers_.end()) {
        try {
            it->second(conn, fr);
        } catch (...) {
            // swallow handler exceptions for now
        }
    }
}
