#include "frame.h"
#include <stdexcept>
#include <cstring>

namespace ws {

Frame parse_frame(const uint8_t* data, size_t len, size_t& bytes_consumed) {
    bytes_consumed = 0;
    if (len < 2) throw std::runtime_error("incomplete frame header");

    Frame f;
    size_t pos = 0;
    uint8_t b0 = data[pos++];
    uint8_t b1 = data[pos++];

    f.fin  = (b0 & 0x80) != 0;
    f.rsv1 = (b0 & 0x40) != 0;
    f.rsv2 = (b0 & 0x20) != 0;
    f.rsv3 = (b0 & 0x10) != 0;
    f.opcode = static_cast<Opcode>(b0 & 0x0F);
    f.masked = (b1 & 0x80) != 0;

    uint64_t plen = b1 & 0x7F;
    if (plen == 126) {
        if (len < pos + 2) throw std::runtime_error("incomplete frame length16");
        plen = (static_cast<uint64_t>(data[pos]) << 8) | data[pos+1];
        pos += 2;
    } else if (plen == 127) {
        if (len < pos + 8) throw std::runtime_error("incomplete frame length64");
        plen = 0;
        for (int i = 0; i < 8; i++)
            plen = (plen << 8) | data[pos + i];
        pos += 8;
    }
    f.payload_length = plen;

    if (f.masked) {
        if (len < pos + 4) throw std::runtime_error("incomplete masking key");
        std::memcpy(f.masking_key, data + pos, 4);
        pos += 4;
    }

    if (len < pos + plen) throw std::runtime_error("incomplete payload");

    f.payload.assign(data + pos, data + pos + plen);
    if (f.masked) {
        for (uint64_t i = 0; i < plen; i++)
            f.payload[i] ^= f.masking_key[i % 4];
    }

    bytes_consumed = pos + plen;
    return f;
}

std::vector<uint8_t> serialize_frame(const Frame& frame) {
    std::vector<uint8_t> out;
    uint8_t b0 = static_cast<uint8_t>(frame.opcode) & 0x0F;
    if (frame.fin)  b0 |= 0x80;
    if (frame.rsv1) b0 |= 0x40;
    if (frame.rsv2) b0 |= 0x20;
    if (frame.rsv3) b0 |= 0x10;
    out.push_back(b0);

    uint64_t plen = frame.payload.size();
    if (plen < 126) {
        out.push_back(static_cast<uint8_t>(plen));
    } else if (plen <= 0xFFFF) {
        out.push_back(126);
        out.push_back(static_cast<uint8_t>((plen >> 8) & 0xFF));
        out.push_back(static_cast<uint8_t>(plen & 0xFF));
    } else {
        out.push_back(127);
        for (int i = 7; i >= 0; i--)
            out.push_back(static_cast<uint8_t>((plen >> (i * 8)) & 0xFF));
    }

    out.insert(out.end(), frame.payload.begin(), frame.payload.end());
    return out;
}

Frame create_text_frame(const std::string& text, bool fin) {
    Frame f;
    f.fin = fin;
    f.opcode = Opcode::TEXT;
    f.payload.assign(text.begin(), text.end());
    f.payload_length = f.payload.size();
    return f;
}

Frame create_binary_frame(const std::vector<uint8_t>& data, bool fin) {
    Frame f;
    f.fin = fin;
    f.opcode = Opcode::BINARY;
    f.payload = data;
    f.payload_length = data.size();
    return f;
}

Frame create_close_frame(uint16_t code, const std::string& reason) {
    Frame f;
    f.fin = true;
    f.opcode = Opcode::CLOSE;
    f.payload.push_back(static_cast<uint8_t>((code >> 8) & 0xFF));
    f.payload.push_back(static_cast<uint8_t>(code & 0xFF));
    f.payload.insert(f.payload.end(), reason.begin(), reason.end());
    f.payload_length = f.payload.size();
    return f;
}

Frame create_ping_frame(const std::vector<uint8_t>& payload) {
    Frame f;
    f.fin = true;
    f.opcode = Opcode::PING;
    f.payload = payload;
    f.payload_length = payload.size();
    return f;
}

Frame create_pong_frame(const std::vector<uint8_t>& payload) {
    Frame f;
    f.fin = true;
    f.opcode = Opcode::PONG;
    f.payload = payload;
    f.payload_length = payload.size();
    return f;
}

std::string get_opcode_name(Opcode op) {
    switch (op) {
        case Opcode::CONTINUATION: return "CONTINUATION";
        case Opcode::TEXT:         return "TEXT";
        case Opcode::BINARY:       return "BINARY";
        case Opcode::CLOSE:        return "CLOSE";
        case Opcode::PING:         return "PING";
        case Opcode::PONG:         return "PONG";
        default:                   return "UNKNOWN";
    }
}

} // namespace ws
