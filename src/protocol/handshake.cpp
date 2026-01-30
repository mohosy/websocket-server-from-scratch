#include "handshake.h"
#include <sstream>
#include <algorithm>
#include <cstring>
#include <cstdint>

namespace ws {

// --- SHA-1 implementation ---
static uint32_t sha1_rotl(uint32_t v, int bits) { return (v << bits) | (v >> (32 - bits)); }

std::vector<uint8_t> sha1(const std::string& input) {
    // Pre-processing
    std::vector<uint8_t> msg(input.begin(), input.end());
    uint64_t bit_len = msg.size() * 8;
    msg.push_back(0x80);
    while (msg.size() % 64 != 56) msg.push_back(0x00);
    for (int i = 7; i >= 0; i--) msg.push_back(static_cast<uint8_t>((bit_len >> (i * 8)) & 0xFF));

    uint32_t h0 = 0x67452301, h1 = 0xEFCDAB89, h2 = 0x98BADCFE, h3 = 0x10325476, h4 = 0xC3D2E1F0;

    for (size_t chunk = 0; chunk < msg.size(); chunk += 64) {
        uint32_t w[80];
        for (int i = 0; i < 16; i++)
            w[i] = (uint32_t(msg[chunk+i*4])<<24)|(uint32_t(msg[chunk+i*4+1])<<16)|
                   (uint32_t(msg[chunk+i*4+2])<<8)|uint32_t(msg[chunk+i*4+3]);
        for (int i = 16; i < 80; i++)
            w[i] = sha1_rotl(w[i-3]^w[i-8]^w[i-14]^w[i-16], 1);

        uint32_t a=h0, b=h1, c=h2, d=h3, e=h4;
        for (int i = 0; i < 80; i++) {
            uint32_t f, k;
            if (i < 20)      { f = (b&c)|((~b)&d); k = 0x5A827999; }
            else if (i < 40) { f = b^c^d;           k = 0x6ED9EBA1; }
            else if (i < 60) { f = (b&c)|(b&d)|(c&d); k = 0x8F1BBCDC; }
            else              { f = b^c^d;           k = 0xCA62C1D6; }
            uint32_t temp = sha1_rotl(a,5) + f + e + k + w[i];
            e=d; d=c; c=sha1_rotl(b,30); b=a; a=temp;
        }
        h0+=a; h1+=b; h2+=c; h3+=d; h4+=e;
    }

    std::vector<uint8_t> digest(20);
    for (int i=0;i<4;i++) {
        digest[i]    = (h0>>(24-i*8))&0xFF;
        digest[i+4]  = (h1>>(24-i*8))&0xFF;
        digest[i+8]  = (h2>>(24-i*8))&0xFF;
        digest[i+12] = (h3>>(24-i*8))&0xFF;
        digest[i+16] = (h4>>(24-i*8))&0xFF;
    }
    return digest;
}

// --- Base64 ---
std::string base64_encode(const std::vector<uint8_t>& data) {
    static const char* tbl = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    int val = 0, valb = -6;
    for (uint8_t c : data) {
        val = (val << 8) + c;
        valb += 8;
        while (valb >= 0) {
            out.push_back(tbl[(val >> valb) & 0x3F]);
            valb -= 6;
        }
    }
    if (valb > -6) out.push_back(tbl[((val << 8) >> (valb + 8)) & 0x3F]);
    while (out.size() % 4) out.push_back('=');
    return out;
}

// --- HTTP parsing ---
static std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    size_t b = s.find_last_not_of(" \t\r\n");
    return (a == std::string::npos) ? "" : s.substr(a, b - a + 1);
}

static std::string to_lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), ::tolower);
    return s;
}

HttpRequest parse_http_request(const std::string& raw) {
    HttpRequest req;
    std::istringstream stream(raw);
    std::string line;
    if (std::getline(stream, line)) {
        line = trim(line);
        std::istringstream ls(line);
        ls >> req.method >> req.path >> req.version;
    }
    while (std::getline(stream, line)) {
        line = trim(line);
        if (line.empty()) break;
        auto colon = line.find(':');
        if (colon != std::string::npos) {
            std::string key = to_lower(trim(line.substr(0, colon)));
            std::string val = trim(line.substr(colon + 1));
            req.headers[key] = val;
        }
    }
    return req;
}

bool validate_websocket_upgrade(const HttpRequest& req) {
    if (req.method != "GET") return false;
    auto it = req.headers.find("upgrade");
    if (it == req.headers.end() || to_lower(it->second) != "websocket") return false;
    it = req.headers.find("connection");
    if (it == req.headers.end() || to_lower(it->second).find("upgrade") == std::string::npos) return false;
    it = req.headers.find("sec-websocket-version");
    if (it == req.headers.end() || it->second != "13") return false;
    if (req.headers.find("sec-websocket-key") == req.headers.end()) return false;
    return true;
}

std::string compute_accept_key(const std::string& client_key) {
    std::string combined = client_key + "258EAFA5-E914-47DA-95CA-5AB9141728ED";
    auto hash = sha1(combined);
    return base64_encode(hash);
}

std::string build_upgrade_response(const std::string& accept_key, const std::string& protocol) {
    std::string r = "HTTP/1.1 101 Switching Protocols\r\n"
                    "Upgrade: websocket\r\n"
                    "Connection: Upgrade\r\n"
                    "Sec-WebSocket-Accept: " + accept_key + "\r\n";
    if (!protocol.empty())
        r += "Sec-WebSocket-Protocol: " + protocol + "\r\n";
    r += "\r\n";
    return r;
}

} // namespace ws
