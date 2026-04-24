package kvclient

import (
	"bufio"
	"encoding/binary"
	"errors"
	"fmt"
	"io"
	"net"
	"sync"
)

const (
	PacketPut      uint16 = 10
	PacketGet      uint16 = 11
	PacketDelete   uint16 = 12
	PacketFlush    uint16 = 13
	PacketCompact  uint16 = 14
	PacketResponse uint16 = 100

	StatusOK       byte = 0
	StatusNotFound byte = 1
	StatusError    byte = 2
)

type Client struct {
	conn   net.Conn
	reader *bufio.Reader
	mu     sync.Mutex
	corrID uint32
}

type frame struct {
	packetID uint16
	corrID   uint32
	payload  []byte
}

func Dial(addr string) (*Client, error) {
	conn, err := net.Dial("tcp", addr)
	if err != nil {
		return nil, err
	}
	return &Client{conn: conn, reader: bufio.NewReader(conn), corrID: 1}, nil
}

func (c *Client) Close() error {
	return c.conn.Close()
}

func (c *Client) Put(key, value string) error {
	payload := appendString(appendString(nil, key), value)
	return c.expectOK(c.request(PacketPut, payload))
}

func (c *Client) Get(key string) (string, bool, error) {
	f, err := c.request(PacketGet, appendString(nil, key))
	if err != nil {
		return "", false, err
	}
	if f.packetID != PacketResponse || len(f.payload) == 0 {
		return "", false, errors.New("invalid response")
	}
	switch f.payload[0] {
	case StatusNotFound:
		return "", false, nil
	case StatusError:
		msg, _, _ := readString(f.payload, 1)
		return "", false, errors.New(msg)
	case StatusOK:
		value, _, err := readString(f.payload, 1)
		return value, true, err
	default:
		return "", false, errors.New("unknown status")
	}
}

func (c *Client) Delete(key string) error {
	return c.expectOK(c.request(PacketDelete, appendString(nil, key)))
}

func (c *Client) Flush() error {
	return c.expectOK(c.request(PacketFlush, nil))
}

func (c *Client) Compact() error {
	return c.expectOK(c.request(PacketCompact, nil))
}

func (c *Client) request(packetID uint16, payload []byte) (frame, error) {
	c.mu.Lock()
	defer c.mu.Unlock()

	corrID := c.corrID
	c.corrID++
	header := make([]byte, 10)
	binary.BigEndian.PutUint16(header[0:2], packetID)
	binary.BigEndian.PutUint32(header[2:6], corrID)
	binary.BigEndian.PutUint32(header[6:10], uint32(len(payload)))
	if _, err := c.conn.Write(append(header, payload...)); err != nil {
		return frame{}, err
	}
	f, err := c.readFrame()
	if err != nil {
		return frame{}, err
	}
	if f.corrID != corrID {
		return frame{}, fmt.Errorf("correlation mismatch: got %d want %d", f.corrID, corrID)
	}
	return f, nil
}

func (c *Client) readFrame() (frame, error) {
	header := make([]byte, 10)
	if _, err := io.ReadFull(c.reader, header); err != nil {
		return frame{}, err
	}
	length := binary.BigEndian.Uint32(header[6:10])
	payload := make([]byte, length)
	if _, err := io.ReadFull(c.reader, payload); err != nil {
		return frame{}, err
	}
	return frame{
		packetID: binary.BigEndian.Uint16(header[0:2]),
		corrID:   binary.BigEndian.Uint32(header[2:6]),
		payload:  payload,
	}, nil
}

func (c *Client) expectOK(f frame, err error) error {
	if err != nil {
		return err
	}
	if f.packetID != PacketResponse || len(f.payload) == 0 {
		return errors.New("invalid response")
	}
	if f.payload[0] == StatusError {
		msg, _, _ := readString(f.payload, 1)
		return errors.New(msg)
	}
	if f.payload[0] != StatusOK {
		return errors.New("operation failed")
	}
	return nil
}

func appendString(out []byte, value string) []byte {
	var lenBuf [4]byte
	binary.BigEndian.PutUint32(lenBuf[:], uint32(len(value)))
	out = append(out, lenBuf[:]...)
	return append(out, []byte(value)...)
}

func readString(in []byte, offset int) (string, int, error) {
	if offset+4 > len(in) {
		return "", offset, io.ErrUnexpectedEOF
	}
	length := int(binary.BigEndian.Uint32(in[offset : offset+4]))
	start := offset + 4
	end := start + length
	if end > len(in) {
		return "", offset, io.ErrUnexpectedEOF
	}
	return string(in[start:end]), end, nil
}
