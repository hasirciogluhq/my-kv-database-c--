import { KvClient } from "./kv-client";

const client = new KvClient(process.argv[2] ?? "127.0.0.1", Number(process.argv[3] ?? 9000));

await client.connect();
await client.put("hello", "world");
console.log("hello=", await client.get("hello"));
await client.delete("hello");
console.log("after delete=", await client.get("hello"));
await client.flush();
await client.compact();
client.close();
