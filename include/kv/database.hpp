#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>

namespace kv {

struct DatabaseOptions {
    std::filesystem::path data_dir{"./data"};
    std::uint64_t memtable_flush_bytes{4 * 1024 * 1024};
    std::uint32_t sstable_block_size{4096};
    std::uint32_t compact_l0_threshold{4};
    bool sync_wal{true};
};

class Database {
public:
    explicit Database(DatabaseOptions options = {});
    ~Database();

    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;

    void open();
    void close();

    void put(std::string key, std::string value);
    std::optional<std::string> get(const std::string& key);
    void remove(std::string key);
    void flush();
    void compact();

private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace kv
