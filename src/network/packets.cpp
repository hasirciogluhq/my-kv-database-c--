#include "network/packets.hpp"
#include <iostream>

void PacketRegistry::register_handler(uint16_t packet_id, PacketHandler h)
{
    handlers_[packet_id] = std::move(h);
}

void PacketRegistry::dispatch(std::shared_ptr<net::Connection> conn, const FrameResult& fr) const
{
    if (!conn) {
        std::cerr << "[PacketRegistry] Error: null connection\n";
        return;
    }
    
    if (fr.ec) {
        std::cerr << "[PacketRegistry] Error in frame: " << fr.ec.message() << "\n";
        return;
    }
    
    auto it = handlers_.find(fr.packet_id);
    if (it != handlers_.end()) {
        try {
            it->second(conn, fr);
        } catch (const std::exception& e) {
            std::cerr << "[PacketRegistry] Handler exception for packet " << fr.packet_id 
                      << ": " << e.what() << "\n";
        } catch (...) {
            std::cerr << "[PacketRegistry] Unknown exception in handler for packet " << fr.packet_id << "\n";
        }
    } else {
        std::cerr << "[PacketRegistry] No handler registered for packet ID: " << fr.packet_id << "\n";
    }
}
