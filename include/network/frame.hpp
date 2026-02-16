#pragma once
#include <boost/asio.hpp>
#include <cstdint>
#include <memory>
#include <vector>
#include <functional>
#include <arpa/inet.h>
#include "network/buffer.hpp"

namespace asio_net = boost::asio;
using tcp = asio_net::ip::tcp;

// Frame layout used by this small framing protocol:
// [packet_id: uint16_t BE][corr_id: uint32_t BE][payload_len: uint32_t BE][payload bytes...]
// When reading: first read 10 bytes (header), then read payload_len bytes.
// corr_id == 0 means no correlation (fire-and-forget). If you need an RPC
// style call, pass non-zero corr_id and the receiver should copy the same
// corr_id into the response so the sender can match replies.
// Header size: 2 + 4 + 4 = 10 bytes

struct FrameResult {
    boost::system::error_code ec;
    uint16_t packet_id{};
    uint32_t corr_id{}; // correlation id (0 => none)
    CBuffer payload;
};

class FrameCodec {
public:
    // Read a single frame asynchronously.
    // Handler signature: void(const FrameResult&)
    template <typename CompletionToken>
    static auto async_read_frame(tcp::socket& socket, std::function<void(FrameResult)> handler, CompletionToken&& token = CompletionToken())
    {
        // We'll implement using explicit async_read operations and call handler on completion.
        // The CompletionToken parameter is unused but kept for compatibility if needed.
        // Allocate header buffer (10 bytes: packet_id + corr_id + payload_len)
        auto header = std::make_shared<std::array<uint8_t, 10>>();

        asio_net::async_read(socket, asio_net::buffer(*header),
            [&socket, header, handler](const boost::system::error_code& ec, std::size_t /*bytes_transferred*/) {
                FrameResult res;
                if (ec) {
                    res.ec = ec;
                    handler(res);
                    return;
                }

                // parse header: packet_id (2) + corr_id (4) + payload_len (4)
                uint16_t pid = 0;
                uint32_t corr_id = 0;
                uint32_t len = 0;
                std::memcpy(&pid, header->data(), sizeof(pid));
                std::memcpy(&corr_id, header->data() + sizeof(pid), sizeof(corr_id));
                std::memcpy(&len, header->data() + sizeof(pid) + sizeof(corr_id), sizeof(len));
                pid = ntohs(pid);
                corr_id = ntohl(corr_id);
                len = ntohl(len);

                res.packet_id = pid;
                res.corr_id = corr_id;

                if (len == 0) {
                    res.ec = {};
                    handler(res);
                    return;
                }

                // read payload
                auto payload_buf = std::make_shared<std::vector<uint8_t>>(len);
                asio_net::async_read(socket, asio_net::buffer(*payload_buf),
                    [payload_buf, pid, corr_id, handler](const boost::system::error_code& ec2, std::size_t /*bt*/) {
                        FrameResult res2;
                        if (ec2) {
                            res2.ec = ec2;
                            handler(res2);
                            return;
                        }
                        res2.ec = {};
                        res2.packet_id = pid;
                        res2.corr_id = corr_id;
                        res2.payload.append(payload_buf->data(), payload_buf->size());
                        handler(res2);
                    });
            });

        return; // no asio completion object returned (we use callback handler)
    }

    // Write a single frame asynchronously.
    // Handler signature: void(const boost::system::error_code&)
    // corr_id == 0 means fire-and-forget, non-zero means RPC call/response
    template <typename CompletionToken>
    static auto async_write_frame(tcp::socket& socket, uint16_t packet_id, uint32_t corr_id, const CBuffer& payload, std::function<void(const boost::system::error_code&)> handler, CompletionToken&& token = CompletionToken())
    {
        // Build contiguous buffer: header (packet_id + corr_id + payload_len) + payload
        uint16_t pid_be = htons(packet_id);
        uint32_t corr_id_be = htonl(corr_id);
        uint32_t len_be = htonl(static_cast<uint32_t>(payload.size()));

        size_t total = sizeof(pid_be) + sizeof(corr_id_be) + sizeof(len_be) + payload.size();
        auto out = std::make_shared<std::vector<uint8_t>>();
        out->reserve(total);

        const uint8_t* ppid = reinterpret_cast<const uint8_t*>(&pid_be);
        out->insert(out->end(), ppid, ppid + sizeof(pid_be));
        const uint8_t* pcorr = reinterpret_cast<const uint8_t*>(&corr_id_be);
        out->insert(out->end(), pcorr, pcorr + sizeof(corr_id_be));
        const uint8_t* plen = reinterpret_cast<const uint8_t*>(&len_be);
        out->insert(out->end(), plen, plen + sizeof(len_be));
        if (payload.size() > 0) {
            auto v = payload.to_vector();
            out->insert(out->end(), v.begin(), v.end());
        }

        asio_net::async_write(socket, asio_net::buffer(*out),
            [out, handler](const boost::system::error_code& ec, std::size_t /*bt*/) {
                handler(ec);
            });

        return; // nothing returned; user uses provided handler
    }
};
