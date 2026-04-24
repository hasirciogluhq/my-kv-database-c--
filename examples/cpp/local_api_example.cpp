#include <filesystem>
#include <iostream>

#include "kv/database.hpp"

int main() {
    auto dir = std::filesystem::temp_directory_path() / "mykvdb-local-api-example";
    std::filesystem::remove_all(dir);

    kv::Database db(kv::DatabaseOptions{.data_dir = dir, .memtable_flush_bytes = 1024});
    db.open();
    db.put("language", "cpp23");
    db.put("storage", "wal-memtable-sstable");
    db.flush();

    std::cout << "language=" << db.get("language").value_or("<missing>") << "\n";
    db.remove("language");
    std::cout << "language_after_delete=" << (db.get("language") ? "exists" : "missing") << "\n";
    db.compact();
    db.close();

    return 0;
}
