#include "kv/database.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <map>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <unordered_map>
#include <vector>

namespace kv {
namespace {

constexpr std::uint32_t kMagic = 0x4b565331; // KVS1
constexpr std::uint32_t kFooterSize = 48;
constexpr std::uint8_t kPut = 1;
constexpr std::uint8_t kDelete = 2;

struct VersionedValue {
    std::uint64_t seq{};
    bool deleted{};
    std::string value;
};

struct IndexEntry {
    std::string first_key;
    std::uint64_t offset{};
    std::uint32_t size{};
};

struct TableMeta {
    std::filesystem::path path;
    std::uint64_t id{};
    std::uint32_t level{};
    std::string min_key;
    std::string max_key;
};

void append_u8(std::string& out, std::uint8_t v) {
    out.push_back(static_cast<char>(v));
}

void append_u32(std::string& out, std::uint32_t v) {
    for (int i = 0; i < 4; ++i) out.push_back(static_cast<char>((v >> (i * 8)) & 0xff));
}

void append_u64(std::string& out, std::uint64_t v) {
    for (int i = 0; i < 8; ++i) out.push_back(static_cast<char>((v >> (i * 8)) & 0xff));
}

std::uint8_t read_u8(const std::string& in, std::size_t& pos) {
    if (pos + 1 > in.size()) throw std::runtime_error("corrupt data: u8");
    return static_cast<std::uint8_t>(in[pos++]);
}

std::uint32_t read_u32(const std::string& in, std::size_t& pos) {
    if (pos + 4 > in.size()) throw std::runtime_error("corrupt data: u32");
    std::uint32_t value = 0;
    for (int i = 0; i < 4; ++i) value |= static_cast<std::uint32_t>(static_cast<unsigned char>(in[pos++])) << (i * 8);
    return value;
}

std::uint64_t read_u64(const std::string& in, std::size_t& pos) {
    if (pos + 8 > in.size()) throw std::runtime_error("corrupt data: u64");
    std::uint64_t value = 0;
    for (int i = 0; i < 8; ++i) value |= static_cast<std::uint64_t>(static_cast<unsigned char>(in[pos++])) << (i * 8);
    return value;
}

std::string read_bytes(const std::string& in, std::size_t& pos, std::uint32_t len) {
    if (pos + len > in.size()) throw std::runtime_error("corrupt data: bytes");
    std::string value = in.substr(pos, len);
    pos += len;
    return value;
}

std::string read_file_range(const std::filesystem::path& path, std::uint64_t offset, std::uint32_t size) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("failed to open sstable: " + path.string());
    std::string data(size, '\0');
    file.seekg(static_cast<std::streamoff>(offset));
    file.read(data.data(), static_cast<std::streamsize>(size));
    if (file.gcount() != static_cast<std::streamsize>(size)) throw std::runtime_error("short sstable read");
    return data;
}

std::string table_filename(std::uint64_t id, std::uint32_t level) {
    std::ostringstream oss;
    oss << "sst_" << level << "_" << id << ".sst";
    return oss.str();
}

class Wal {
public:
    explicit Wal(std::filesystem::path path, bool sync) : path_(std::move(path)), sync_(sync) {}

    void open() {
        out_.open(path_, std::ios::binary | std::ios::app);
        if (!out_) throw std::runtime_error("failed to open WAL: " + path_.string());
    }

    void close() {
        if (out_.is_open()) out_.close();
    }

    void append(std::uint8_t op, std::uint64_t seq, const std::string& key, const std::string& value) {
        std::string record;
        append_u32(record, 1 + 8 + 4 + 4 + static_cast<std::uint32_t>(key.size()) + static_cast<std::uint32_t>(value.size()));
        append_u8(record, op);
        append_u64(record, seq);
        append_u32(record, static_cast<std::uint32_t>(key.size()));
        append_u32(record, static_cast<std::uint32_t>(value.size()));
        record.append(key);
        record.append(value);
        out_.write(record.data(), static_cast<std::streamsize>(record.size()));
        if (!out_) throw std::runtime_error("failed to append WAL");
        if (sync_) out_.flush();
    }

    std::map<std::string, VersionedValue> recover(std::uint64_t& max_seq) const {
        std::map<std::string, VersionedValue> mem;
        std::ifstream in(path_, std::ios::binary);
        if (!in) return mem;

        for (;;) {
            std::array<char, 4> len_bytes{};
            in.read(len_bytes.data(), 4);
            if (!in) break;
            std::string len_string(len_bytes.data(), 4);
            std::size_t pos = 0;
            std::uint32_t len = read_u32(len_string, pos);
            if (len == 0 || len > 64 * 1024 * 1024) break;

            std::string record(len, '\0');
            in.read(record.data(), static_cast<std::streamsize>(len));
            if (!in) break;

            pos = 0;
            std::uint8_t op = read_u8(record, pos);
            std::uint64_t seq = read_u64(record, pos);
            std::uint32_t key_len = read_u32(record, pos);
            std::uint32_t value_len = read_u32(record, pos);
            std::string key = read_bytes(record, pos, key_len);
            std::string value = read_bytes(record, pos, value_len);
            max_seq = std::max(max_seq, seq);
            mem[key] = VersionedValue{seq, op == kDelete, std::move(value)};
        }
        return mem;
    }

    void reset() {
        close();
        std::ofstream truncate(path_, std::ios::binary | std::ios::trunc);
        if (!truncate) throw std::runtime_error("failed to truncate WAL");
        truncate.close();
        open();
    }

private:
    std::filesystem::path path_;
    bool sync_{true};
    std::ofstream out_;
};

class SStableWriter {
public:
    SStableWriter(std::filesystem::path path, std::uint32_t block_size)
        : path_(std::move(path)), block_size_(block_size) {}

    TableMeta write(std::uint64_t id, std::uint32_t level, const std::map<std::string, VersionedValue>& entries) {
        if (entries.empty()) throw std::runtime_error("cannot write empty SSTable");
        std::ofstream out(path_, std::ios::binary | std::ios::trunc);
        if (!out) throw std::runtime_error("failed to create sstable: " + path_.string());

        std::vector<std::pair<std::string, VersionedValue>> block_entries;
        std::uint32_t approx = 4;
        for (const auto& item : entries) {
            const auto entry_size = static_cast<std::uint32_t>(4 + 4 + 8 + 1 + item.first.size() + item.second.value.size());
            if (!block_entries.empty() && approx + entry_size > block_size_) {
                flush_block(out, block_entries);
                block_entries.clear();
                approx = 4;
            }
            block_entries.push_back(item);
            approx += entry_size;
        }
        if (!block_entries.empty()) flush_block(out, block_entries);

        const auto index_offset = static_cast<std::uint64_t>(out.tellp());
        std::string index;
        append_u32(index, static_cast<std::uint32_t>(index_.size()));
        for (const auto& entry : index_) {
            append_u32(index, static_cast<std::uint32_t>(entry.first_key.size()));
            index.append(entry.first_key);
            append_u64(index, entry.offset);
            append_u32(index, entry.size);
        }
        out.write(index.data(), static_cast<std::streamsize>(index.size()));

        std::string footer;
        append_u32(footer, kMagic);
        append_u64(footer, index_offset);
        append_u64(footer, static_cast<std::uint64_t>(index.size()));
        append_u64(footer, id);
        append_u32(footer, level);
        append_u32(footer, block_size_);
        while (footer.size() < kFooterSize - 4) append_u8(footer, 0);
        append_u32(footer, kMagic);
        out.write(footer.data(), static_cast<std::streamsize>(footer.size()));
        out.close();

        return TableMeta{path_, id, level, entries.begin()->first, entries.rbegin()->first};
    }

private:
    void flush_block(std::ofstream& out, const std::vector<std::pair<std::string, VersionedValue>>& entries) {
        const auto offset = static_cast<std::uint64_t>(out.tellp());
        std::string block;
        append_u32(block, static_cast<std::uint32_t>(entries.size()));
        for (const auto& [key, value] : entries) {
            append_u32(block, static_cast<std::uint32_t>(key.size()));
            append_u32(block, static_cast<std::uint32_t>(value.value.size()));
            append_u64(block, value.seq);
            append_u8(block, value.deleted ? kDelete : kPut);
            block.append(key);
            block.append(value.value);
        }
        out.write(block.data(), static_cast<std::streamsize>(block.size()));
        index_.push_back(IndexEntry{entries.front().first, offset, static_cast<std::uint32_t>(block.size())});
    }

    std::filesystem::path path_;
    std::uint32_t block_size_{4096};
    std::vector<IndexEntry> index_;
};

class SStableReader {
public:
    explicit SStableReader(TableMeta meta) : meta_(std::move(meta)) {
        load_index();
    }

    const TableMeta& meta() const { return meta_; }

    std::optional<VersionedValue> get(const std::string& key) const {
        if (key < meta_.min_key || key > meta_.max_key || index_.empty()) return std::nullopt;
        auto it = std::upper_bound(index_.begin(), index_.end(), key, [](const std::string& needle, const IndexEntry& entry) {
            return needle < entry.first_key;
        });
        if (it == index_.begin()) return std::nullopt;
        --it;

        auto block = read_file_range(meta_.path, it->offset, it->size);
        std::size_t pos = 0;
        std::uint32_t count = read_u32(block, pos);
        for (std::uint32_t i = 0; i < count; ++i) {
            std::uint32_t key_len = read_u32(block, pos);
            std::uint32_t value_len = read_u32(block, pos);
            std::uint64_t seq = read_u64(block, pos);
            std::uint8_t op = read_u8(block, pos);
            std::string current_key = read_bytes(block, pos, key_len);
            std::string value = read_bytes(block, pos, value_len);
            if (current_key == key) return VersionedValue{seq, op == kDelete, std::move(value)};
            if (current_key > key) break;
        }
        return std::nullopt;
    }

    std::map<std::string, VersionedValue> read_all() const {
        std::map<std::string, VersionedValue> out;
        for (const auto& entry : index_) {
            auto block = read_file_range(meta_.path, entry.offset, entry.size);
            std::size_t pos = 0;
            std::uint32_t count = read_u32(block, pos);
            for (std::uint32_t i = 0; i < count; ++i) {
                std::uint32_t key_len = read_u32(block, pos);
                std::uint32_t value_len = read_u32(block, pos);
                std::uint64_t seq = read_u64(block, pos);
                std::uint8_t op = read_u8(block, pos);
                std::string key = read_bytes(block, pos, key_len);
                std::string value = read_bytes(block, pos, value_len);
                out[key] = VersionedValue{seq, op == kDelete, std::move(value)};
            }
        }
        return out;
    }

private:
    void load_index() {
        const auto file_size = std::filesystem::file_size(meta_.path);
        if (file_size < kFooterSize) throw std::runtime_error("sstable footer missing");
        auto footer = read_file_range(meta_.path, file_size - kFooterSize, kFooterSize);
        std::size_t pos = 0;
        if (read_u32(footer, pos) != kMagic) throw std::runtime_error("bad sstable magic");
        std::uint64_t index_offset = read_u64(footer, pos);
        std::uint64_t index_size = read_u64(footer, pos);
        meta_.id = read_u64(footer, pos);
        meta_.level = read_u32(footer, pos);

        auto index_data = read_file_range(meta_.path, index_offset, static_cast<std::uint32_t>(index_size));
        pos = 0;
        std::uint32_t count = read_u32(index_data, pos);
        for (std::uint32_t i = 0; i < count; ++i) {
            std::uint32_t key_len = read_u32(index_data, pos);
            std::string first_key = read_bytes(index_data, pos, key_len);
            std::uint64_t offset = read_u64(index_data, pos);
            std::uint32_t size = read_u32(index_data, pos);
            index_.push_back(IndexEntry{std::move(first_key), offset, size});
        }
    }

    TableMeta meta_;
    std::vector<IndexEntry> index_;
};

std::pair<std::string, std::string> discover_key_range(const std::filesystem::path& path) {
    TableMeta meta{path};
    SStableReader reader(meta);
    auto all = reader.read_all();
    if (all.empty()) return {"", ""};
    return {all.begin()->first, all.rbegin()->first};
}

} // namespace

class Database::Impl {
public:
    explicit Impl(DatabaseOptions options)
        : options_(std::move(options)), wal_(options_.data_dir / "wal.log", options_.sync_wal) {}

    void open() {
        std::lock_guard lock(mu_);
        std::filesystem::create_directories(options_.data_dir);
        load_manifest();
        memtable_ = wal_.recover(last_seq_);
        wal_.open();
        opened_ = true;
    }

    void close() {
        std::lock_guard lock(mu_);
        if (!opened_) return;
        flush_locked();
        wal_.close();
        opened_ = false;
    }

    void put(std::string key, std::string value) {
        if (key.empty()) throw std::invalid_argument("key must not be empty");
        std::lock_guard lock(mu_);
        ensure_open();
        const auto seq = ++last_seq_;
        wal_.append(kPut, seq, key, value);
        memtable_bytes_ += key.size() + value.size() + 32;
        memtable_[std::move(key)] = VersionedValue{seq, false, std::move(value)};
        maybe_flush_locked();
    }

    std::optional<std::string> get(const std::string& key) {
        std::lock_guard lock(mu_);
        ensure_open();
        if (auto it = memtable_.find(key); it != memtable_.end()) {
            if (it->second.deleted) return std::nullopt;
            return it->second.value;
        }

        for (auto it = tables_.rbegin(); it != tables_.rend(); ++it) {
            SStableReader reader(*it);
            if (auto value = reader.get(key)) {
                if (value->deleted) return std::nullopt;
                return value->value;
            }
        }
        return std::nullopt;
    }

    void remove(std::string key) {
        if (key.empty()) throw std::invalid_argument("key must not be empty");
        std::lock_guard lock(mu_);
        ensure_open();
        const auto seq = ++last_seq_;
        wal_.append(kDelete, seq, key, "");
        memtable_bytes_ += key.size() + 32;
        memtable_[std::move(key)] = VersionedValue{seq, true, ""};
        maybe_flush_locked();
    }

    void flush() {
        std::lock_guard lock(mu_);
        ensure_open();
        flush_locked();
    }

    void compact() {
        std::lock_guard lock(mu_);
        ensure_open();
        compact_locked();
    }

private:
    void ensure_open() const {
        if (!opened_) throw std::runtime_error("database is not open");
    }

    void maybe_flush_locked() {
        if (memtable_bytes_ >= options_.memtable_flush_bytes) flush_locked();
        const auto l0_count = std::count_if(tables_.begin(), tables_.end(), [](const TableMeta& meta) { return meta.level == 0; });
        if (l0_count >= options_.compact_l0_threshold) compact_locked();
    }

    void flush_locked() {
        if (memtable_.empty()) return;
        auto id = ++next_table_id_;
        auto path = options_.data_dir / table_filename(id, 0);
        SStableWriter writer(path, options_.sstable_block_size);
        tables_.push_back(writer.write(id, 0, memtable_));
        persist_manifest();
        memtable_.clear();
        memtable_bytes_ = 0;
        wal_.reset();
    }

    void compact_locked() {
        if (tables_.size() <= 1) return;
        std::map<std::string, VersionedValue> merged;
        for (const auto& table : tables_) {
            SStableReader reader(table);
            for (auto [key, value] : reader.read_all()) {
                auto it = merged.find(key);
                if (it == merged.end() || it->second.seq < value.seq) {
                    merged[std::move(key)] = std::move(value);
                }
            }
        }
        for (auto it = merged.begin(); it != merged.end();) {
            if (it->second.deleted) it = merged.erase(it);
            else ++it;
        }
        if (merged.empty()) {
            for (const auto& table : tables_) std::filesystem::remove(table.path);
            tables_.clear();
            persist_manifest();
            return;
        }

        auto old_tables = tables_;
        auto id = ++next_table_id_;
        auto path = options_.data_dir / table_filename(id, 1);
        SStableWriter writer(path, options_.sstable_block_size);
        tables_.clear();
        tables_.push_back(writer.write(id, 1, merged));
        persist_manifest();
        for (const auto& table : old_tables) std::filesystem::remove(table.path);
    }

    void load_manifest() {
        tables_.clear();
        next_table_id_ = 0;
        std::ifstream manifest(options_.data_dir / "MANIFEST");
        if (!manifest) {
            discover_tables_from_directory();
            return;
        }

        std::string file;
        std::uint64_t id = 0;
        std::uint32_t level = 0;
        std::string min_key;
        std::string max_key;
        while (manifest >> id >> level >> std::quoted(file) >> std::quoted(min_key) >> std::quoted(max_key)) {
            auto path = options_.data_dir / file;
            if (std::filesystem::exists(path)) {
                tables_.push_back(TableMeta{path, id, level, min_key, max_key});
                next_table_id_ = std::max(next_table_id_, id);
            }
        }
    }

    void discover_tables_from_directory() {
        if (!std::filesystem::exists(options_.data_dir)) return;
        for (const auto& entry : std::filesystem::directory_iterator(options_.data_dir)) {
            if (!entry.is_regular_file() || entry.path().extension() != ".sst") continue;
            auto [min_key, max_key] = discover_key_range(entry.path());
            TableMeta meta{entry.path(), 0, 0, min_key, max_key};
            SStableReader reader(meta);
            meta = reader.meta();
            meta.min_key = min_key;
            meta.max_key = max_key;
            tables_.push_back(meta);
            next_table_id_ = std::max(next_table_id_, meta.id);
        }
        std::sort(tables_.begin(), tables_.end(), [](const TableMeta& a, const TableMeta& b) {
            return a.id < b.id;
        });
        persist_manifest();
    }

    void persist_manifest() {
        auto tmp = options_.data_dir / "MANIFEST.tmp";
        {
            std::ofstream out(tmp, std::ios::trunc);
            if (!out) throw std::runtime_error("failed to write manifest");
            for (const auto& table : tables_) {
                out << table.id << ' ' << table.level << ' '
                    << std::quoted(table.path.filename().string()) << ' '
                    << std::quoted(table.min_key) << ' '
                    << std::quoted(table.max_key) << '\n';
            }
        }
        std::filesystem::rename(tmp, options_.data_dir / "MANIFEST");
    }

    DatabaseOptions options_;
    mutable std::mutex mu_;
    Wal wal_;
    std::map<std::string, VersionedValue> memtable_;
    std::uint64_t memtable_bytes_{0};
    std::vector<TableMeta> tables_;
    std::uint64_t last_seq_{0};
    std::uint64_t next_table_id_{0};
    bool opened_{false};
};

Database::Database(DatabaseOptions options)
    : impl_(std::make_unique<Impl>(std::move(options))) {}

Database::~Database() {
    if (impl_) impl_->close();
}

void Database::open() { impl_->open(); }
void Database::close() { impl_->close(); }
void Database::put(std::string key, std::string value) { impl_->put(std::move(key), std::move(value)); }
std::optional<std::string> Database::get(const std::string& key) { return impl_->get(key); }
void Database::remove(std::string key) { impl_->remove(std::move(key)); }
void Database::flush() { impl_->flush(); }
void Database::compact() { impl_->compact(); }

} // namespace kv
