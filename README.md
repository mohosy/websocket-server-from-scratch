![C++](https://img.shields.io/badge/C++-17-blue?logo=cplusplus)
![License](https://img.shields.io/badge/license-MIT-green)
![Tests](https://img.shields.io/badge/tests-passing-brightgreen)
![Dependencies](https://img.shields.io/badge/dependencies-zero-orange)

# websocket-server-from-scratch

A **WebSocket server** implemented from scratch in C++17 using raw POSIX TCP sockets — no libraries, no frameworks. Implements the full RFC 6455 WebSocket protocol including HTTP upgrade handshake with hand-rolled SHA-1 and Base64, binary frame parsing with masking, ping/pong keep-alive, message fragmentation, pub/sub channels, and a multi-room chat application.

## Features

- **RFC 6455 Compliant** — Full WebSocket frame format: FIN/RSV bits, opcodes, 7/16/64-bit payload lengths, XOR masking
- **HTTP Upgrade Handshake** — Parse HTTP/1.1 requests, validate WebSocket headers, compute `Sec-WebSocket-Accept` key
- **SHA-1 From Scratch** — Complete SHA-1 implementation (padding, 80-round compression) for handshake key derivation
- **Base64 Encoder** — RFC 4648 Base64 encoding for accept key
- **Frame Types** — Text, Binary, Close, Ping, Pong, Continuation (fragmentation)
- **Multi-threaded** — Per-client threads via pthreads with mutex-protected shared state
- **Pub/Sub Channels** — Subscribe/unsubscribe to named channels, publish messages to subscribers
- **Chat Application** — Multi-room chat with nicknames, room listing, user listing, message history
- **Connection Management** — Tracking, stats (bytes/frames sent/received), timeouts, graceful close

## Architecture

```
┌─────────────────────────────────────────────────────┐
│                  Chat Application                    │
│   /join · /leave · /nick · /rooms · /who · /help    │
├─────────────────────────────────────────────────────┤
│                 WebSocket Server                     │
│  accept loop · client threads · broadcast · pub/sub  │
├─────────────────────────────────────────────────────┤
│              Connection Manager                      │
│  recv buffer · frame extraction · send queue         │
├──────────────────────┬──────────────────────────────┤
│   Frame Protocol     │   HTTP Handshake             │
│   parse/serialize    │   upgrade validation          │
│   masking/unmasking  │   SHA-1 + Base64             │
├──────────────────────┴──────────────────────────────┤
│              POSIX TCP Sockets                       │
│         socket · bind · listen · accept · read       │
└─────────────────────────────────────────────────────┘
```

## Technical Highlights

| Component | Detail | Complexity |
|-----------|--------|------------|
| Frame parsing | Variable-length payload (7/16/64-bit), XOR mask/unmask | O(n) payload |
| SHA-1 | 512-bit blocks, 80-round compression, hand-rolled | O(n) message |
| Base64 | 6-bit encoding with padding | O(n) input |
| HTTP parsing | Line-by-line header extraction | O(n) request |
| Pub/sub | Channel → subscriber set mapping | O(k) subscribers |
| Thread model | One thread per connection, mutex locks | O(1) per op |

## WebSocket Frame Format (RFC 6455)

```
 0                   1                   2                   3
 0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1
+-+-+-+-+-------+-+-------------+-------------------------------+
|F|R|R|R| opcode|M| Payload len |    Extended payload length    |
|I|S|S|S|  (4)  |A|     (7)     |           (16/64)             |
|N|V|V|V|       |S|             |   (if payload len==126/127)   |
| |1|2|3|       |K|             |                               |
+-+-+-+-+-------+-+-------------+-------------------------------+
|                Masking-key (if MASK set)                       |
+-------------------------------+-------------------------------+
|                        Payload Data                           |
+---------------------------------------------------------------+
```

## Usage

```bash
# Build
make

# Run tests
make test

# Start server
./websocket-server --port 8080

# Run demo (self-contained, no browser needed)
./websocket-server --demo
make demo
```

## Chat Commands

| Command | Description |
|---------|-------------|
| `/join <room>` | Join a chat room |
| `/leave` | Leave current room |
| `/nick <name>` | Set nickname |
| `/rooms` | List all rooms |
| `/who` | List users in current room |
| `/help` | Show commands |
| `<message>` | Send message to current room |

## Project Structure

```
websocket-server-from-scratch/
├── src/
│   ├── protocol/
│   │   ├── frame.h / frame.cpp       # WebSocket frame parse/serialize
│   │   └── handshake.h / handshake.cpp # HTTP upgrade + SHA-1 + Base64
│   ├── server/
│   │   ├── connection.h / connection.cpp # Per-client connection state
│   │   └── server.h / server.cpp       # Multi-threaded WebSocket server
│   ├── app/
│   │   └── chat.h / chat.cpp          # Multi-room chat application
│   └── main.cpp                        # Entry point and CLI
├── tests/
│   └── test_protocol.cpp              # Protocol unit tests
├── Makefile
└── README.md
```

## RFC 6455 Compliance

- ✅ HTTP/1.1 Upgrade handshake
- ✅ `Sec-WebSocket-Accept` key derivation (SHA-1 + Base64)
- ✅ Text and binary message frames
- ✅ Ping/pong control frames with auto-reply
- ✅ Close frame with status code and reason
- ✅ Payload masking/unmasking (client → server)
- ✅ 7-bit, 16-bit, and 64-bit payload length encoding
- ✅ Message fragmentation via continuation frames

## Author

**Mo Shirmohammadi** — CS @ University of Southern California  
[GitHub](https://github.com/mohosy)
