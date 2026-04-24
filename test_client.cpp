#include <iostream>

#include "clients/cpp/kv_client.hpp"

int main(int argc, char* argv[]) {
    try {
        std::string host = "127.0.0.1";
        unsigned short port = 9000;
        if (argc >= 2) host = argv[1];
        if (argc >= 3) port = static_cast<unsigned short>(std::stoi(argv[2]));

        kv::client::KvClient client(host, port);
        client.connect();

        client.put("alpha", "one");
        client.put("beta", "two");

        auto alpha = client.get("alpha");
        auto beta = client.get("beta");
        if (alpha != "one" || beta != "two") {
            std::cerr << "read-after-write failed\n";
            return 1;
        }

        client.remove("alpha");
        if (client.get("alpha").has_value()) {
            std::cerr << "delete failed\n";
            return 1;
        }

        client.flush();
        if (client.get("beta") != "two") {
            std::cerr << "sstable read failed\n";
            return 1;
        }

        client.compact();
        if (client.get("beta") != "two") {
            std::cerr << "post-compaction read failed\n";
            return 1;
        }

        std::cout << "KV TCP smoke test passed\n";
        client.close();
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "test client failed: " << e.what() << "\n";
        return 1;
    }
}
