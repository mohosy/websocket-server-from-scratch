#include "../src/protocol/frame.h"
#include "../src/protocol/handshake.h"
#include <iostream>
#include <cassert>
#include <cstring>

static int passed = 0, failed = 0;

#define TEST(name) void name()
#define RUN(name) do { \
    std::cout << "  " #name "... "; \
    try { name(); std::cout << "PASS\n"; passed++; } \
    catch (const std::exception& e) { std::cout << "FAIL: " << e.what() << "\n"; failed++; } \
    catch (...) { std::cout << "FAIL (unknown)\n"; failed++; } \
} while(0)
#define ASSERT(cond) do { if (!(cond)) throw std::runtime_error("assertion failed: " #cond); } while(0)

TEST(test_base64_encode) {
    // RFC 4648 test vectors
    ASSERT(ws::base64_encode({}) == "");
    ASSERT(ws::base64_encode({'f'}) == "Zg==");
    ASSERT(ws::base64_encode({'f','o'}) == "Zm8=");
    ASSERT(ws::base64_encode({'f','o','o'}) == "Zm9v");
    ASSERT(ws::base64_encode({'f','o','o','b'}) == "Zm9vYg==");
    ASSERT(ws::base64_encode({'f','o','o','b','a'}) == "Zm9vYmE=");
    ASSERT(ws::base64_encode({'f','o','o','b','a','r'}) == "Zm9vYmFy");
}

TEST(test_sha1_hash) {
    // SHA-1("") = da39a3ee5e6b4b0d3255bfef95601890afd80709
    auto h = ws::sha1("");
    ASSERT(h.size() == 20);
    ASSERT(h[0] == 0xda && h[1] == 0x39 && h[2] == 0xa3 && h[3] == 0xee);
    // SHA-1("abc") = a9993e364706816aba3e25717850c26c9cd0d89d
    auto h2 = ws::sha1("abc");
    ASSERT(h2[0] == 0xa9 && h2[1] == 0x99 && h2[2] == 0x3e && h2[3] == 0x36);
}

TEST(test_compute_accept_key) {
    // RFC 6455 Section 4.2.2 example
    std::string key = "dGhlIHNhbXBsZSBub25jZQ==";
    std::string accept = ws::compute_accept_key(key);
    ASSERT(accept == "sYalLz2WFJNbaY8gS8kXUfMRmSU=");
}

TEST(test_parse_http_request) {
    std::string raw = "GET /chat HTTP/1.1\r\nHost: example.com\r\nUpgrade: websocket\r\n\r\n";
    auto req = ws::parse_http_request(raw);
    ASSERT(req.method == "GET");
    ASSERT(req.path == "/chat");
    ASSERT(req.version == "HTTP/1.1");
    ASSERT(req.headers["host"] == "example.com");
    ASSERT(req.headers["upgrade"] == "websocket");
}

TEST(test_validate_upgrade) {
    std::string raw = "GET / HTTP/1.1\r\n"
                      "Upgrade: websocket\r\n"
                      "Connection: Upgrade\r\n"
                      "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n"
                      "Sec-WebSocket-Version: 13\r\n\r\n";
    auto req = ws::parse_http_request(raw);
    ASSERT(ws::validate_websocket_upgrade(req));

    // Missing version
    std::string raw2 = "GET / HTTP/1.1\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                       "Sec-WebSocket-Key: abc\r\n\r\n";
    auto req2 = ws::parse_http_request(raw2);
    ASSERT(!ws::validate_websocket_upgrade(req2));
}

TEST(test_frame_serialize_roundtrip_text) {
    auto f = ws::create_text_frame("Hello, World!");
    auto data = ws::serialize_frame(f);
    size_t consumed = 0;
    auto f2 = ws::parse_frame(data.data(), data.size(), consumed);
    ASSERT(consumed == data.size());
    ASSERT(f2.fin == true);
    ASSERT(f2.opcode == ws::Opcode::TEXT);
    std::string payload(f2.payload.begin(), f2.payload.end());
    ASSERT(payload == "Hello, World!");
}

TEST(test_frame_serialize_roundtrip_binary) {
    std::vector<uint8_t> bin = {0x00, 0x01, 0xFF, 0x80, 0x42};
    auto f = ws::create_binary_frame(bin);
    auto data = ws::serialize_frame(f);
    size_t consumed = 0;
    auto f2 = ws::parse_frame(data.data(), data.size(), consumed);
    ASSERT(f2.opcode == ws::Opcode::BINARY);
    ASSERT(f2.payload == bin);
}

TEST(test_frame_close) {
    auto f = ws::create_close_frame(1001, "going away");
    auto data = ws::serialize_frame(f);
    size_t consumed = 0;
    auto f2 = ws::parse_frame(data.data(), data.size(), consumed);
    ASSERT(f2.opcode == ws::Opcode::CLOSE);
    ASSERT(f2.payload.size() >= 2);
    uint16_t code = (f2.payload[0] << 8) | f2.payload[1];
    ASSERT(code == 1001);
    std::string reason(f2.payload.begin() + 2, f2.payload.end());
    ASSERT(reason == "going away");
}

TEST(test_frame_ping_pong) {
    std::vector<uint8_t> pl = {0xAB, 0xCD};
    auto ping = ws::create_ping_frame(pl);
    ASSERT(ping.opcode == ws::Opcode::PING);
    ASSERT(ping.payload == pl);
    auto pong = ws::create_pong_frame(pl);
    ASSERT(pong.opcode == ws::Opcode::PONG);
    ASSERT(pong.payload == pl);
}

TEST(test_frame_masking) {
    // Build a masked frame manually
    std::string text = "Hello";
    std::vector<uint8_t> raw;
    raw.push_back(0x81); // fin + text
    raw.push_back(0x85); // masked + len 5
    uint8_t mask[4] = {0x37, 0xfa, 0x21, 0x3d};
    raw.insert(raw.end(), mask, mask + 4);
    for (size_t i = 0; i < text.size(); i++)
        raw.push_back(text[i] ^ mask[i % 4]);

    size_t consumed = 0;
    auto f = ws::parse_frame(raw.data(), raw.size(), consumed);
    ASSERT(f.masked == true);
    std::string decoded(f.payload.begin(), f.payload.end());
    ASSERT(decoded == "Hello");
}

TEST(test_frame_large_payload) {
    // 16-bit length (126-65535)
    std::string big(300, 'X');
    auto f = ws::create_text_frame(big);
    auto data = ws::serialize_frame(f);
    ASSERT(data[1] == 126); // 16-bit length indicator
    size_t consumed = 0;
    auto f2 = ws::parse_frame(data.data(), data.size(), consumed);
    std::string payload(f2.payload.begin(), f2.payload.end());
    ASSERT(payload == big);
}

TEST(test_frame_very_large_payload) {
    // 64-bit length header (>= 65536)
    std::vector<uint8_t> big(70000, 0x42);
    auto f = ws::create_binary_frame(big);
    auto data = ws::serialize_frame(f);
    ASSERT(data[1] == 127); // 64-bit length indicator
    size_t consumed = 0;
    auto f2 = ws::parse_frame(data.data(), data.size(), consumed);
    ASSERT(f2.payload == big);
}

TEST(test_create_text_frame) {
    auto f = ws::create_text_frame("test", false);
    ASSERT(f.fin == false);
    ASSERT(f.opcode == ws::Opcode::TEXT);
    ASSERT(f.payload.size() == 4);
}

TEST(test_opcode_names) {
    ASSERT(ws::get_opcode_name(ws::Opcode::TEXT) == "TEXT");
    ASSERT(ws::get_opcode_name(ws::Opcode::BINARY) == "BINARY");
    ASSERT(ws::get_opcode_name(ws::Opcode::CLOSE) == "CLOSE");
    ASSERT(ws::get_opcode_name(ws::Opcode::PING) == "PING");
    ASSERT(ws::get_opcode_name(ws::Opcode::PONG) == "PONG");
    ASSERT(ws::get_opcode_name(ws::Opcode::CONTINUATION) == "CONTINUATION");
}

int main() {
    std::cout << "Running WebSocket protocol tests...\n";
    RUN(test_base64_encode);
    RUN(test_sha1_hash);
    RUN(test_compute_accept_key);
    RUN(test_parse_http_request);
    RUN(test_validate_upgrade);
    RUN(test_frame_serialize_roundtrip_text);
    RUN(test_frame_serialize_roundtrip_binary);
    RUN(test_frame_close);
    RUN(test_frame_ping_pong);
    RUN(test_frame_masking);
    RUN(test_frame_large_payload);
    RUN(test_frame_very_large_payload);
    RUN(test_create_text_frame);
    RUN(test_opcode_names);

    std::cout << "\nResults: " << passed << " passed, " << failed << " failed\n";
    return failed > 0 ? 1 : 0;
}
