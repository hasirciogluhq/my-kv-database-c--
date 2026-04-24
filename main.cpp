#include <boost/asio.hpp>
#include <csignal>
#include <cstdlib>
#include <iostream>

#include "kv/database.hpp"
#include "kv/protocol.hpp"
#include "network/buffer.hpp"
#include "network/tcp_server.hpp"

namespace {

CBuffer ok_response() {
    CBuffer out;
    out.append_uint8(kv::protocol::status_ok);
    return out;
}

CBuffer value_response(const std::string& value) {
    CBuffer out;
    out.append_uint8(kv::protocol::status_ok);
    out.append_string(value);
    return out;
}

CBuffer not_found_response() {
    CBuffer out;
    out.append_uint8(kv::protocol::status_not_found);
    return out;
}

CBuffer error_response(const std::string& message) {
    CBuffer out;
    out.append_uint8(kv::protocol::status_error);
    out.append_string(message);
    return out;
}

void register_kv_handlers(PacketRegistry& registry, kv::Database& db) {
    registry.register_handler(kv::protocol::packet_put, [&db](std::shared_ptr<net::Connection> conn, const FrameResult& frame) {
        try {
            auto payload = frame.payload;
            auto key = payload.read_string();
            auto value = payload.read_string();
            db.put(std::move(key), std::move(value));
            conn->send_response(frame.corr_id, kv::protocol::packet_response, ok_response());
        } catch (const std::exception& e) {
            conn->send_response(frame.corr_id, kv::protocol::packet_response, error_response(e.what()));
        }
    });

    registry.register_handler(kv::protocol::packet_get, [&db](std::shared_ptr<net::Connection> conn, const FrameResult& frame) {
        try {
            auto payload = frame.payload;
            auto key = payload.read_string();
            auto value = db.get(key);
            conn->send_response(frame.corr_id, kv::protocol::packet_response, value ? value_response(*value) : not_found_response());
        } catch (const std::exception& e) {
            conn->send_response(frame.corr_id, kv::protocol::packet_response, error_response(e.what()));
        }
    });

    registry.register_handler(kv::protocol::packet_delete, [&db](std::shared_ptr<net::Connection> conn, const FrameResult& frame) {
        try {
            auto payload = frame.payload;
            auto key = payload.read_string();
            db.remove(std::move(key));
            conn->send_response(frame.corr_id, kv::protocol::packet_response, ok_response());
        } catch (const std::exception& e) {
            conn->send_response(frame.corr_id, kv::protocol::packet_response, error_response(e.what()));
        }
    });

    registry.register_handler(kv::protocol::packet_flush, [&db](std::shared_ptr<net::Connection> conn, const FrameResult& frame) {
        try {
            db.flush();
            conn->send_response(frame.corr_id, kv::protocol::packet_response, ok_response());
        } catch (const std::exception& e) {
            conn->send_response(frame.corr_id, kv::protocol::packet_response, error_response(e.what()));
        }
    });

    registry.register_handler(kv::protocol::packet_compact, [&db](std::shared_ptr<net::Connection> conn, const FrameResult& frame) {
        try {
            db.compact();
            conn->send_response(frame.corr_id, kv::protocol::packet_response, ok_response());
        } catch (const std::exception& e) {
            conn->send_response(frame.corr_id, kv::protocol::packet_response, error_response(e.what()));
        }
    });
}

} // namespace

int main(int argc, char* argv[]) {
    try {
        unsigned short port = 9000;
        std::filesystem::path data_dir = "./data";

        if (argc >= 2) port = static_cast<unsigned short>(std::stoi(argv[1]));
        if (argc >= 3) data_dir = argv[2];

        kv::Database db(kv::DatabaseOptions{.data_dir = data_dir});
        db.open();

        boost::asio::io_context ctx(1);
        boost::asio::signal_set signals(ctx, SIGINT, SIGTERM);
        signals.async_wait([&](auto, auto) {
            db.close();
            ctx.stop();
        });

        PacketRegistry registry;
        register_kv_handlers(registry, db);

        net::TcpServer server(ctx, port, registry);
        server.start();

        std::cout << "MyKvDb listening on 0.0.0.0:" << port << "\n";
        std::cout << "Data directory: " << std::filesystem::absolute(data_dir) << "\n";
        std::cout << "Packets: PUT=10 GET=11 DELETE=12 FLUSH=13 COMPACT=14 RESPONSE=100\n";

        ctx.run();
        db.close();
    } catch (const std::exception& e) {
        std::cerr << "fatal: " << e.what() << "\n";
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}
