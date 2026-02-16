#pragma once

#include <vector>
#include <cstdint>
#include <string>
#include <cstddef>

class CBuffer {
public:
	CBuffer();
	explicit CBuffer(size_t reserve);

	void clear();
	void reserve(size_t n);

	// Append raw bytes
	void append(const void* data, size_t len);
	// Convenience appenders (network byte order)
	void append_uint8(uint8_t v);
	void append_uint16(uint16_t v);
	void append_uint32(uint32_t v);
	// Append a length-prefixed string (uint32 length + bytes)
	void append_string(const std::string& s);

	// Access
	const uint8_t* data() const;
	size_t size() const;
	bool empty() const;

	// Read helpers (without advancing read pointer)
	bool can_read(size_t n) const;
	uint8_t peek_uint8(size_t offset = 0) const;
	uint16_t peek_uint16(size_t offset = 0) const;
	uint32_t peek_uint32(size_t offset = 0) const;

	// Read and advance
	uint8_t read_uint8();
	uint16_t read_uint16();
	uint32_t read_uint32();
	std::string read_string();

	// Consume bytes from the front (advance read position)
	void consume(size_t n);

	// Extract remaining bytes into vector
	std::vector<uint8_t> to_vector() const;

private:
	std::vector<uint8_t> m_buf;
	size_t m_read_pos;
};