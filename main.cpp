#include <boost/asio.hpp>
#include <boost/asio/co_spawn.hpp>
#include <boost/asio/detached.hpp>
#include <boost/asio/use_awaitable.hpp>
#include <iostream>

#include "network/tcp_server.hpp"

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

        // Register a simple auth handler (packet id = 1)
        registry.register_handler(1, [](std::shared_ptr<net::Connection> conn, const FrameResult& fr) {
            // Payload expected: username (uint32 len + bytes), password (uint32 len + bytes)
            auto payload = fr.payload; // make a copy (payload owned by FrameResult)
            std::string user = payload.read_string();
            std::string pass = payload.read_string();

            CBuffer resp;
            if (user == "user" && pass == "pass") {
                resp.append_string("OK");
            } else {
                resp.append_string("FAIL");
            }

            // send response packet id = 2
            conn->send(2, resp);
        });

        net::TcpServer server(ctx, port, registry);
        server.start();

        std::cout << "Frame TCP Server running on port: " << port << "\n";
        ctx.run();

    } catch (std::exception& e) {
        std::cerr << "Main hata: " << e.what() << "\n";
    }

    return 0;
}