#include <boost/asio.hpp>
#include <boost/asio/awaitable.hpp>
#include <boost/asio/co_spawn.hpp>
#include <boost/asio/detached.hpp>
#include <boost/asio/use_awaitable.hpp>
#include <boost/asio/write.hpp>
#include <boost/asio/read_until.hpp>
#include <iostream>
#include <map>
#include <string>
#include <sstream>

namespace asio = boost::asio;
using asio::ip::tcp;

// --- VERİ TABANI (Memory) ---
// Tek thread çalıştığımız için std::mutex'e GEREK YOKTUR!
// Redis de bu yüzden tek thread çalışır ve çok hızlıdır.
std::map<std::string, std::string> kv_store;

// --- CLIENT HANDLER ---
asio::awaitable<void> handle_client(tcp::socket socket) {
    try {
        asio::streambuf buffer;

        // Hoşgeldin mesajı
        std::string msg = "KV Store Ready (SET k v, GET k, DEL k)\n";
        co_await asio::async_write(socket, asio::buffer(msg), asio::use_awaitable);

        while (true) {
            // 1. İstemciden veri gelene kadar bekle (Async Read)
            // "\n" görene kadar okur.
            std::size_t n = co_await asio::async_read_until(socket, buffer, "\n", asio::use_awaitable);

            // Buffer'ı string'e çevir
            std::istream is(&buffer);
            std::string line;
            std::getline(is, line);
            
            // Satır sonu temizliği (\r varsa sil)
            if (!line.empty() && line.back() == '\r') line.pop_back();

            // Komutu parçala (Örn: SET user1 ahmet)
            std::stringstream ss(line);
            std::string cmd, key, val;
            ss >> cmd; // İlk kelime (SET, GET vs)

            std::string response;

            if (cmd == "SET") {
                ss >> key >> val;
                if (!key.empty() && !val.empty()) {
                    kv_store[key] = val; // Map'e yaz
                    response = "OK\n";
                } else {
                    response = "ERROR: Kullanim SET <key> <value>\n";
                }
            }
            else if (cmd == "GET") {
                ss >> key;
                if (kv_store.contains(key)) {
                    response = "VALUE: " + kv_store[key] + "\n";
                } else {
                    response = "NULL\n"; // Bulunamadı
                }
            }
            else if (cmd == "DEL") {
                ss >> key;
                if (kv_store.erase(key)) {
                    response = "DELETED\n";
                } else {
                    response = "NOT_FOUND\n";
                }
            }
            else if (cmd == "ALL") { 
                // Tüm verileri dök (Debug için)
                response = "--- DUMP ---\n";
                for (const auto& [k, v] : kv_store) {
                    response += k + " = " + v + "\n";
                }
                response += "------------\n";
            }
            else if (cmd == "EXIT") {
                break; // while döngüsünden çık -> socket kapanır
            }
            else {
                response = "ERROR: Bilinmeyen komut.\n";
            }

            // 2. Cevabı istemciye yaz (Async Write)
            co_await asio::async_write(socket, asio::buffer(response), asio::use_awaitable);
        }

    } catch (std::exception& e) {
        // İstemci aniden çıkarsa buraya düşer, sorun yok.
    }
    
    // Fonksiyon bitince 'socket' değişkeninin destructor'ı çalışır
    // ve bağlantı otomatik kapanır (RAII).
}

// --- SERVER LISTENER ---
asio::awaitable<void> listener(tcp::acceptor acceptor) {
    while (true) {
        // Bağlantı bekle
        tcp::socket socket = co_await acceptor.async_accept(asio::use_awaitable);
        
        // Yeni bağlantı geldi! 
        // socket'i 'move' ile handle_client'a devret.
        // handle_client kendi başına (concurrent) çalışmaya başlasın.
        asio::co_spawn(
            acceptor.get_executor(),
            handle_client(std::move(socket)),
            asio::detached
        );
    }
}

int main() {
    try {
        // Tek Thread (Concurrency Hint = 1)
        asio::io_context ctx(1);

        // Sinyal yakalama (Ctrl+C)
        asio::signal_set signals(ctx, SIGINT, SIGTERM);
        signals.async_wait([&](auto, auto){ ctx.stop(); });

        // Port 9000
        unsigned short port = 9000;
        tcp::acceptor acceptor(ctx, {tcp::v4(), port});
        
        // Listener başlat
        asio::co_spawn(ctx, listener(std::move(acceptor)), asio::detached);

        std::cout << "KV Store Server calisiyor port: " << port << "\n";
        
        // Motoru çalıştır
        ctx.run();

    } catch (std::exception& e) {
        std::cerr << "Main hatasi: " << e.what() << "\n";
    }

    return 0;
}