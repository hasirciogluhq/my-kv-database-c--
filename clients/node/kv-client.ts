import net from "node:net";

const PACKET_PUT = 10;
const PACKET_GET = 11;
const PACKET_DELETE = 12;
const PACKET_FLUSH = 13;
const PACKET_COMPACT = 14;
const PACKET_RESPONSE = 100;

const STATUS_OK = 0;
const STATUS_NOT_FOUND = 1;
const STATUS_ERROR = 2;

function writeString(parts: Buffer[], value: string) {
  const body = Buffer.from(value);
  const len = Buffer.alloc(4);
  len.writeUInt32BE(body.length);
  parts.push(len, body);
}

function readString(buffer: Buffer, offset: number): [string, number] {
  const len = buffer.readUInt32BE(offset);
  const start = offset + 4;
  return [buffer.subarray(start, start + len).toString(), start + len];
}

export class KvClient {
  private socket: net.Socket;
  private corrId = 1;
  private pending = new Map<number, (frame: { packetId: number; payload: Buffer }) => void>();
  private inbox = Buffer.alloc(0);

  constructor(private host = "127.0.0.1", private port = 9000) {
    this.socket = new net.Socket();
    this.socket.on("data", (chunk) => this.onData(chunk));
  }

  connect(): Promise<void> {
    return new Promise((resolve, reject) => {
      this.socket.once("error", reject);
      this.socket.connect(this.port, this.host, () => {
        this.socket.off("error", reject);
        resolve();
      });
    });
  }

  close() {
    this.socket.end();
  }

  async put(key: string, value: string) {
    const payload: Buffer[] = [];
    writeString(payload, key);
    writeString(payload, value);
    this.expectOk(await this.request(PACKET_PUT, Buffer.concat(payload)));
  }

  async get(key: string): Promise<string | undefined> {
    const payload: Buffer[] = [];
    writeString(payload, key);
    const frame = await this.request(PACKET_GET, Buffer.concat(payload));
    if (frame.packetId !== PACKET_RESPONSE) throw new Error("invalid response packet");
    const status = frame.payload.readUInt8(0);
    if (status === STATUS_NOT_FOUND) return undefined;
    if (status === STATUS_ERROR) throw new Error(readString(frame.payload, 1)[0]);
    return readString(frame.payload, 1)[0];
  }

  async delete(key: string) {
    const payload: Buffer[] = [];
    writeString(payload, key);
    this.expectOk(await this.request(PACKET_DELETE, Buffer.concat(payload)));
  }

  async flush() {
    this.expectOk(await this.request(PACKET_FLUSH, Buffer.alloc(0)));
  }

  async compact() {
    this.expectOk(await this.request(PACKET_COMPACT, Buffer.alloc(0)));
  }

  private request(packetId: number, payload: Buffer): Promise<{ packetId: number; payload: Buffer }> {
    const corrId = this.corrId++;
    const header = Buffer.alloc(10);
    header.writeUInt16BE(packetId, 0);
    header.writeUInt32BE(corrId, 2);
    header.writeUInt32BE(payload.length, 6);
    this.socket.write(Buffer.concat([header, payload]));
    return new Promise((resolve) => this.pending.set(corrId, resolve));
  }

  private expectOk(frame: { packetId: number; payload: Buffer }) {
    if (frame.packetId !== PACKET_RESPONSE) throw new Error("invalid response packet");
    const status = frame.payload.readUInt8(0);
    if (status === STATUS_ERROR) throw new Error(readString(frame.payload, 1)[0]);
    if (status !== STATUS_OK) throw new Error("operation failed");
  }

  private onData(chunk: Buffer) {
    this.inbox = Buffer.concat([this.inbox, chunk]);
    while (this.inbox.length >= 10) {
      const packetId = this.inbox.readUInt16BE(0);
      const corrId = this.inbox.readUInt32BE(2);
      const len = this.inbox.readUInt32BE(6);
      if (this.inbox.length < 10 + len) return;
      const payload = this.inbox.subarray(10, 10 + len);
      this.inbox = this.inbox.subarray(10 + len);
      const resolve = this.pending.get(corrId);
      if (resolve) {
        this.pending.delete(corrId);
        resolve({ packetId, payload });
      }
    }
  }
}
