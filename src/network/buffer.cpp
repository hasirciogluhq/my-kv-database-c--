#include "network/buffer.hpp"
#include <arpa/inet.h>
#include <cstring>

CBuffer::CBuffer()
    : m_read_pos(0)
{
}

CBuffer::CBuffer(size_t reserve)
    : m_buf(), m_read_pos(0)
{
    m_buf.reserve(reserve);
}

void CBuffer::clear()
{
    m_buf.clear();
    m_read_pos = 0;
}

void CBuffer::reserve(size_t n)
{
    m_buf.reserve(n);
}

void CBuffer::append(const void* data, size_t len)
{
    const uint8_t* p = static_cast<const uint8_t*>(data);
    m_buf.insert(m_buf.end(), p, p + len);
}

void CBuffer::append_uint8(uint8_t v)
{
    m_buf.push_back(v);
}

void CBuffer::append_uint16(uint16_t v)
{
    uint16_t nv = htons(v);
    const uint8_t* p = reinterpret_cast<const uint8_t*>(&nv);
    m_buf.insert(m_buf.end(), p, p + sizeof(nv));
}

void CBuffer::append_uint32(uint32_t v)
{
    uint32_t nv = htonl(v);
    const uint8_t* p = reinterpret_cast<const uint8_t*>(&nv);
    m_buf.insert(m_buf.end(), p, p + sizeof(nv));
}

void CBuffer::append_string(const std::string& s)
{
    append_uint32(static_cast<uint32_t>(s.size()));
    if (!s.empty())
        append(s.data(), s.size());
}

const uint8_t* CBuffer::data() const
{
    return m_buf.empty() ? nullptr : m_buf.data() + m_read_pos;
}

size_t CBuffer::size() const
{
    if (m_read_pos >= m_buf.size()) return 0;
    return m_buf.size() - m_read_pos;
}

bool CBuffer::empty() const
{
    return size() == 0;
}

bool CBuffer::can_read(size_t n) const
{
    return size() >= n;
}

uint8_t CBuffer::peek_uint8(size_t offset) const
{
    size_t idx = m_read_pos + offset;
    if (idx < m_buf.size()) return m_buf[idx];
    return 0;
}

uint16_t CBuffer::peek_uint16(size_t offset) const
{
    size_t idx = m_read_pos + offset;
    if (idx + sizeof(uint16_t) <= m_buf.size()) {
        uint16_t v;
        std::memcpy(&v, m_buf.data() + idx, sizeof(v));
        return ntohs(v);
    }
    return 0;
}

uint32_t CBuffer::peek_uint32(size_t offset) const
{
    size_t idx = m_read_pos + offset;
    if (idx + sizeof(uint32_t) <= m_buf.size()) {
        uint32_t v;
        std::memcpy(&v, m_buf.data() + idx, sizeof(v));
        return ntohl(v);
    }
    return 0;
}

void CBuffer::consume(size_t n)
{
    m_read_pos += n;
    if (m_read_pos >= m_buf.size()) {
        // compact
        clear();
    } else if (m_read_pos > 4096) {
        // avoid unbounded growth, compact occasionally
        std::vector<uint8_t> tmp(m_buf.begin() + m_read_pos, m_buf.end());
        m_buf.swap(tmp);
        m_read_pos = 0;
    }
}

std::vector<uint8_t> CBuffer::to_vector() const
{
    if (m_read_pos >= m_buf.size()) return {};
    return std::vector<uint8_t>(m_buf.begin() + m_read_pos, m_buf.end());
}

uint8_t CBuffer::read_uint8()
{
    uint8_t v = peek_uint8(0);
    consume(1);
    return v;
}

uint16_t CBuffer::read_uint16()
{
    uint16_t v = peek_uint16(0);
    consume(sizeof(uint16_t));
    return v;
}

uint32_t CBuffer::read_uint32()
{
    uint32_t v = peek_uint32(0);
    consume(sizeof(uint32_t));
    return v;
}

std::string CBuffer::read_string()
{
    uint32_t len = read_uint32();
    if (len == 0) return {};
    if (!can_read(len)) return {};
    std::string s(reinterpret_cast<const char*>(m_buf.data() + m_read_pos), len);
    consume(len);
    return s;
}
