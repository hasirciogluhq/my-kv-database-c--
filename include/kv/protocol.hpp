#pragma once

#include <cstdint>

namespace kv::protocol {

constexpr std::uint16_t packet_put = 10;
constexpr std::uint16_t packet_get = 11;
constexpr std::uint16_t packet_delete = 12;
constexpr std::uint16_t packet_flush = 13;
constexpr std::uint16_t packet_compact = 14;
constexpr std::uint16_t packet_response = 100;

constexpr std::uint8_t status_ok = 0;
constexpr std::uint8_t status_not_found = 1;
constexpr std::uint8_t status_error = 2;

} // namespace kv::protocol
