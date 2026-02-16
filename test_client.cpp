#include <boost/asio.hpp>
#include <iostream>
#include <thread>
#include <chrono>
#include <arpa/inet.h>
#include "network/buffer.hpp"
#include "network/frame.hpp"

using boost::asio::ip::tcp;
using boost::asio::awaitable;
using boost::asio::use_awaitable;
using boost::asio::co_spawn;
using boost::asio::detached;

// Helper function to send a frame synchronously
void send_frame(tcp::socket& socket, uint16_t packet_id, uint32_t corr_id, const CBuffer& payload) {
    uint16_t pid_be = htons(packet_id);
    uint32_t corr_id_be = htonl(corr_id);
    uint32_t len_be = htonl(static_cast<uint32_t>(payload.size()));
    
    std::vector<uint8_t> out;
    out.reserve(sizeof(pid_be) + sizeof(corr_id_be) + sizeof(len_be) + payload.size());
    
    const uint8_t* ppid = reinterpret_cast<const uint8_t*>(&pid_be);
    out.insert(out.end(), ppid, ppid + sizeof(pid_be));
    const uint8_t* pcorr = reinterpret_cast<const uint8_t*>(&corr_id_be);
    out.insert(out.end(), pcorr, pcorr + sizeof(corr_id_be));
    const uint8_t* plen = reinterpret_cast<const uint8_t*>(&len_be);
    out.insert(out.end(), plen, plen + sizeof(len_be));
    
    if (payload.size() > 0) {
        auto v = payload.to_vector();
        out.insert(out.end(), v.begin(), v.end());
    }
    
    boost::system::error_code ec;
    boost::asio::write(socket, boost::asio::buffer(out), ec);
    if (ec) {
        std::cerr << "Send error: " << ec.message() << "\n";
    }
}

// Helper function to read a frame synchronously
FrameResult read_frame(tcp::socket& socket) {
    FrameResult fr;
    
    // Read header (10 bytes)
    std::array<uint8_t, 10> header{};
    boost::system::error_code ec;
    boost::asio::read(socket, boost::asio::buffer(header), ec);
    
    if (ec) {
        fr.ec = ec;
        return fr;
    }
    
    // Parse header
    uint16_t pid = 0;
    uint32_t corr_id = 0;
    uint32_t len = 0;
    std::memcpy(&pid, header.data(), sizeof(pid));
    std::memcpy(&corr_id, header.data() + sizeof(pid), sizeof(corr_id));
    std::memcpy(&len, header.data() + sizeof(pid) + sizeof(corr_id), sizeof(len));
    pid = ntohs(pid);
    corr_id = ntohl(corr_id);
    len = ntohl(len);
    
    fr.packet_id = pid;
    fr.corr_id = corr_id;
    
    // Read payload if exists
    if (len > 0) {
        std::vector<uint8_t> payload(len);
        boost::asio::read(socket, boost::asio::buffer(payload), ec);
        if (ec) {
            fr.ec = ec;
            return fr;
        }
        fr.payload.append(payload.data(), payload.size());
    }
    
    return fr;
}

int main(int argc, char* argv[]) {
    try {
        std::string host = "127.0.0.1";
        unsigned short port = 9000;
        
        if (argc >= 2) {
            host = argv[1];
        }
        if (argc >= 3) {
            port = static_cast<unsigned short>(std::stoi(argv[2]));
        }
        
        boost::asio::io_context io_context;
        tcp::socket socket(io_context);
        tcp::resolver resolver(io_context);
        
        std::cout << "========================================\n";
        std::cout << "Test Client\n";
        std::cout << "Connecting to " << host << ":" << port << "\n";
        std::cout << "========================================\n\n";
        
        // Connect
        auto endpoints = resolver.resolve(host, std::to_string(port));
        boost::asio::connect(socket, endpoints);
        std::cout << "[+] Connected to server\n\n";
        
        // Test 1: Fire-and-forget notification (Packet ID 5)
        std::cout << "Test 1: Fire-and-forget notification (Packet ID 5)\n";
        std::cout << "----------------------------------------\n";
        {
            CBuffer payload;
            payload.append_string("Hello from client!");
            send_frame(socket, 5, 0, payload); // corr_id = 0 means fire-and-forget
            std::cout << "[+] Sent notification (no response expected)\n";
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        std::cout << "\n";
        
        // Test 2: RPC Auth call (Packet ID 1)
        std::cout << "Test 2: RPC Auth call (Packet ID 1) - Success case\n";
        std::cout << "----------------------------------------\n";
        {
            CBuffer payload;
            payload.append_string("user");
            payload.append_string("pass");
            
            uint32_t corr_id = 12345; // Test correlation ID
            std::cout << "[+] Sending auth request with corr_id: " << corr_id << "\n";
            send_frame(socket, 1, corr_id, payload);
            
            std::cout << "[+] Waiting for response...\n";
            FrameResult response = read_frame(socket);
            
            if (response.ec) {
                std::cerr << "[-] Error reading response: " << response.ec.message() << "\n";
            } else {
                std::cout << "[+] Response received!\n";
                std::cout << "    Packet ID: " << response.packet_id << "\n";
                std::cout << "    Corr ID: " << response.corr_id << "\n";
                
                if (response.corr_id == corr_id) {
                    std::cout << "    [OK] Correlation ID matches!\n";
                } else {
                    std::cout << "    [ERROR] Correlation ID mismatch! Expected: " << corr_id 
                              << ", Got: " << response.corr_id << "\n";
                }
                
                std::string result = response.payload.read_string();
                std::cout << "    Response: " << result << "\n";
            }
        }
        std::cout << "\n";
        
        // Test 3: RPC Auth call - Failure case
        std::cout << "Test 3: RPC Auth call (Packet ID 1) - Failure case\n";
        std::cout << "----------------------------------------\n";
        {
            CBuffer payload;
            payload.append_string("wrong_user");
            payload.append_string("wrong_pass");
            
            uint32_t corr_id = 67890;
            std::cout << "[+] Sending auth request with corr_id: " << corr_id << "\n";
            send_frame(socket, 1, corr_id, payload);
            
            std::cout << "[+] Waiting for response...\n";
            FrameResult response = read_frame(socket);
            
            if (response.ec) {
                std::cerr << "[-] Error reading response: " << response.ec.message() << "\n";
            } else {
                std::cout << "[+] Response received!\n";
                std::cout << "    Packet ID: " << response.packet_id << "\n";
                std::cout << "    Corr ID: " << response.corr_id << "\n";
                
                if (response.corr_id == corr_id) {
                    std::cout << "    [OK] Correlation ID matches!\n";
                } else {
                    std::cout << "    [ERROR] Correlation ID mismatch!\n";
                }
                
                std::string result = response.payload.read_string();
                std::cout << "    Response: " << result << "\n";
            }
        }
        std::cout << "\n";
        
        // Test 4: RPC Echo call (Packet ID 3)
        std::cout << "Test 4: RPC Echo call (Packet ID 3)\n";
        std::cout << "----------------------------------------\n";
        {
            CBuffer payload;
            payload.append_string("Test echo message");
            
            uint32_t corr_id = 11111;
            std::cout << "[+] Sending echo request with corr_id: " << corr_id << "\n";
            send_frame(socket, 3, corr_id, payload);
            
            std::cout << "[+] Waiting for response...\n";
            FrameResult response = read_frame(socket);
            
            if (response.ec) {
                std::cerr << "[-] Error reading response: " << response.ec.message() << "\n";
            } else {
                std::cout << "[+] Response received!\n";
                std::cout << "    Packet ID: " << response.packet_id << "\n";
                std::cout << "    Corr ID: " << response.corr_id << "\n";
                
                if (response.corr_id == corr_id) {
                    std::cout << "    [OK] Correlation ID matches!\n";
                } else {
                    std::cout << "    [ERROR] Correlation ID mismatch!\n";
                }
                
                std::string echo_result = response.payload.read_string();
                std::cout << "    Echo response: " << echo_result << "\n";
            }
        }
        std::cout << "\n";
        
        // Test 5: Multiple concurrent RPC calls (ordering test)
        std::cout << "Test 5: Multiple RPC calls (ordering test)\n";
        std::cout << "----------------------------------------\n";
        {
            std::vector<std::pair<uint32_t, std::string>> requests = {
                {100, "First"},
                {200, "Second"},
                {300, "Third"}
            };
            
            // Send all requests
            for (const auto& [corr_id, msg] : requests) {
                CBuffer payload;
                payload.append_string(msg);
                std::cout << "[+] Sending request " << msg << " with corr_id: " << corr_id << "\n";
                send_frame(socket, 3, corr_id, payload);
            }
            
            // Read all responses (should match in order)
            std::cout << "\n[+] Reading responses...\n";
            for (const auto& [expected_corr_id, expected_msg] : requests) {
                FrameResult response = read_frame(socket);
                
                if (response.ec) {
                    std::cerr << "[-] Error reading response: " << response.ec.message() << "\n";
                    continue;
                }
                
                std::string echo_result = response.payload.read_string();
                std::cout << "    Corr ID: " << response.corr_id 
                          << " (expected: " << expected_corr_id << ")";
                
                if (response.corr_id == expected_corr_id) {
                    std::cout << " [OK]\n";
                } else {
                    std::cout << " [ERROR - Ordering broken!]\n";
                }
                std::cout << "    Message: " << echo_result << "\n";
            }
        }
        std::cout << "\n";
        
        std::cout << "========================================\n";
        std::cout << "All tests completed!\n";
        std::cout << "========================================\n";
        
        socket.close();
        
    } catch (std::exception& e) {
        std::cerr << "Exception: " << e.what() << "\n";
        return 1;
    }
    
    return 0;
}
