#include <boost/asio.hpp>
#include <boost/asio/co_spawn.hpp>
#include <boost/asio/detached.hpp>
#include <boost/asio/use_awaitable.hpp>
#include <iostream>
#include <thread>
#include <chrono>

#include "network/tcp_server.hpp"
#include "network/buffer.hpp"

using boost::asio::ip::tcp;

int main() {
    try {
        boost::asio::io_context ctx(1);

        // Sinyal yakalama (Ctrl+C)
        boost::asio::signal_set signals(ctx, SIGINT, SIGTERM);
        signals.async_wait([&](auto, auto){ ctx.stop(); });

        unsigned short port = 9000;

        // Packet registry and server
        PacketRegistry registry;

        // Packet ID 1: Auth handler (RPC call desteği ile)
        registry.register_handler(1, [](std::shared_ptr<net::Connection> conn, const FrameResult& fr) {
            try {
                std::cout << "[Handler 1] Auth request received, corr_id: " << fr.corr_id << "\n";
                std::cout << "[Handler 1] Payload size: " << fr.payload.size() << "\n";
                
                if (fr.payload.empty()) {
                    std::cerr << "[Handler 1] Empty payload\n";
                    return;
                }
                
                // Payload expected: username (uint32 len + bytes), password (uint32 len + bytes)
                auto payload = fr.payload; // make a copy
                
                if (!payload.can_read(sizeof(uint32_t))) {
                    std::cerr << "[Handler 1] Payload too small\n";
                    return;
                }
                
                std::string user = payload.read_string();
                
                if (!payload.can_read(sizeof(uint32_t))) {
                    std::cerr << "[Handler 1] Payload too small for password\n";
                    return;
                }
                
                std::string pass = payload.read_string();

                std::cout << "[Handler 1] User: " << user << ", Pass: " << pass << "\n";

                CBuffer resp;
                if (user == "user" && pass == "pass") {
                    resp.append_string("OK");
                    std::cout << "[Handler 1] Auth successful\n";
                } else {
                    resp.append_string("FAIL");
                    std::cout << "[Handler 1] Auth failed\n";
                }

                // RPC call ise (corr_id != 0), aynı corr_id ile cevap gönder
                // Fire-and-forget ise (corr_id == 0), normal gönder
                if (fr.corr_id != 0) {
                    std::cout << "[Handler 1] Sending RPC response with corr_id: " << fr.corr_id << "\n";
                    conn->send_response(fr.corr_id, 2, resp);
                } else {
                    std::cout << "[Handler 1] Sending fire-and-forget response\n";
                    conn->send(2, resp);
                }
            } catch (const std::exception& e) {
                std::cerr << "[Handler 1] Exception: " << e.what() << "\n";
            }
        });

        // Packet ID 3: Echo handler (test için)
        registry.register_handler(3, [](std::shared_ptr<net::Connection> conn, const FrameResult& fr) {
            try {
                std::cout << "[Handler 3] Echo request received, corr_id: " << fr.corr_id << "\n";
                std::cout << "[Handler 3] Payload size: " << fr.payload.size() << "\n";
                
                if (fr.payload.empty()) {
                    std::cerr << "[Handler 3] Empty payload\n";
                    return;
                }
                
                auto payload = fr.payload; // make a copy
                
                if (!payload.can_read(sizeof(uint32_t))) {
                    std::cerr << "[Handler 3] Payload too small\n";
                    return;
                }
                
                std::string message = payload.read_string();
                std::cout << "[Handler 3] Echo message: " << message << "\n";

                CBuffer resp;
                resp.append_string("Echo: " + message);

                if (fr.corr_id != 0) {
                    std::cout << "[Handler 3] Sending RPC response with corr_id: " << fr.corr_id << "\n";
                    conn->send_response(fr.corr_id, 4, resp);
                } else {
                    std::cout << "[Handler 3] Sending fire-and-forget response\n";
                    conn->send(4, resp);
                }
            } catch (const std::exception& e) {
                std::cerr << "[Handler 3] Exception: " << e.what() << "\n";
            }
        });

        // Packet ID 5: Fire-and-forget only handler (cevap göndermez)
        registry.register_handler(5, [](std::shared_ptr<net::Connection> conn, const FrameResult& fr) {
            try {
                std::cout << "[Handler 5] Notification received, corr_id: " << fr.corr_id << "\n";
                std::cout << "[Handler 5] Payload size: " << fr.payload.size() << "\n";
                
                if (fr.payload.empty()) {
                    std::cout << "[Handler 5] Empty payload\n";
                    return;
                }
                
                auto payload = fr.payload; // make a copy
                if (!payload.can_read(sizeof(uint32_t))) {
                    std::cout << "[Handler 5] Payload too small for string length\n";
                    return;
                }
                
                std::string notification = payload.read_string();
                std::cout << "[Handler 5] Notification: " << notification << "\n";
                std::cout << "[Handler 5] No response sent (fire-and-forget)\n";
            } catch (const std::exception& e) {
                std::cerr << "[Handler 5] Exception: " << e.what() << "\n";
            }
        });

        net::TcpServer server(ctx, port, registry);
        server.start();

        std::cout << "========================================\n";
        std::cout << "Frame TCP Server running on port: " << port << "\n";
        std::cout << "Packet handlers registered:\n";
        std::cout << "  - Packet ID 1: Auth (RPC supported)\n";
        std::cout << "  - Packet ID 3: Echo (RPC supported)\n";
        std::cout << "  - Packet ID 5: Notification (fire-and-forget only)\n";
        std::cout << "========================================\n";
        std::cout << "Press Ctrl+C to stop\n\n";

        ctx.run();

    } catch (std::exception& e) {
        std::cerr << "Main hata: " << e.what() << "\n";
    }

    return 0;
}