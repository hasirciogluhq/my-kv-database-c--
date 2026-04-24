#include <iostream>

#include "clients/cpp/kv_client.hpp"

int main(int argc, char* argv[]) {
    std::string host = "127.0.0.1";
    unsigned short port = 9000;
    if (argc >= 2) host = argv[1];
    if (argc >= 3) port = static_cast<unsigned short>(std::stoi(argv[2]));

    kv::client::KvClient client(host, port);
    client.connect();

    client.put("hello", "world");
    auto value = client.get("hello");
    std::cout << "hello=" << value.value_or("<missing>") << "\n";

    client.remove("hello");
    std::cout << "after delete=" << (client.get("hello") ? "exists" : "missing") << "\n";

    client.flush();
    client.compact();
    client.close();
    return 0;
}
