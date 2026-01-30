#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace ws {

enum class Opcode : uint8_t {
    CONTINUATION = 0x0,
    TEXT         = 0x1,
    BINARY       = 0x2,
    CLOSE        = 0x8,
    PING         = 0x9,
    PONG         = 0xA
};

struct Frame {
    bool fin = true;
    bool rsv1 = false, rsv2 = false, rsv3 = false;
    Opcode opcode = Opcode::TEXT;
    bool masked = false;
    uint64_t payload_length = 0;
    uint8_t masking_key[4] = {0};
    std::vector<uint8_t> payload;
};

Frame parse_frame(const uint8_t* data, size_t len, size_t& bytes_consumed);
std::vector<uint8_t> serialize_frame(const Frame& frame);
Frame create_text_frame(const std::string& text, bool fin = true);
Frame create_binary_frame(const std::vector<uint8_t>& data, bool fin = true);
Frame create_close_frame(uint16_t code = 1000, const std::string& reason = "");
Frame create_ping_frame(const std::vector<uint8_t>& payload = {});
Frame create_pong_frame(const std::vector<uint8_t>& payload = {});
std::string get_opcode_name(Opcode op);

} // namespace ws
