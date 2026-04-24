# MyKvDb

C++23 key-value database using a WAL + MemTable + immutable SSTable storage model.

## Storage model

- Writes append to `wal.log` before entering the in-memory MemTable.
- MemTable is sorted by key and flushes into immutable SSTable files.
- SSTables are written as indexed data blocks with a default 4KB target block size.
- Reads check MemTable first, then SSTable indexes and only load the candidate block.
- Compaction merges SSTables, keeps newest sequence numbers, and drops tombstones.

## Build

```bash
cmake -S . -B build
cmake --build build
```

## Run server

```bash
./build/MyKvDb 9000 ./data
```

TCP frame format:

```text
[packet_id:uint16 BE][corr_id:uint32 BE][payload_len:uint32 BE][payload bytes]
```

Packets:

```text
10 PUT      payload: string key, string value
11 GET      payload: string key
12 DELETE   payload: string key
13 FLUSH    payload: empty
14 COMPACT  payload: empty
100 RESPONSE payload: uint8 status, optional string value/error
```

Strings are encoded as `uint32 BE length` followed by bytes.

## C++ embedded API

```cpp
#include "kv/database.hpp"

kv::Database db(kv::DatabaseOptions{.data_dir = "./data"});
db.open();
db.put("hello", "world");
auto value = db.get("hello");
db.remove("hello");
db.flush();
db.compact();
db.close();
```

Link another C++ target against `MyKvDbCore`.

## Clients

- C++ TCP client: `include/clients/cpp/kv_client.hpp`, linked by `MyKvDbCppClient`.
- Go TCP client: `clients/go`.
- Node/TypeScript TCP client: `clients/node`.

Examples:

```bash
./build/TestClient 127.0.0.1 9000
./build/KvCppClientExample 127.0.0.1 9000
./build/LocalApiExample
```
