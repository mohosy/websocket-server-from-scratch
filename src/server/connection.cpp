#include "connection.h"
#include <unistd.h>
#include <sys/socket.h>
#include <cstring>
#include <sstream>
#include <iomanip>
#include <random>

namespace ws {

static std::string generate_id() {
    static std::mt19937 rng(std::random_device{}());
    std::uniform_int_distribution<int> dist(0, 15);
    const char* hex = "0123456789abcdef";
    std::string id;
    for (int i = 0; i < 16; i++) id += hex[dist(rng)];
    return id;
}

Connection::Connection(int fd, const std::string& addr)
    : fd(fd), state(ConnectionState::CONNECTING), id(generate_id()),
      remote_addr(addr), connected_at(time(nullptr)), last_activity(time(nullptr)) {
    nickname = "user-" + id.substr(0, 6);
}

void Connection::send_frame(const Frame& frame) {
    if (state == ConnectionState::CLOSED) return;
    auto data = serialize_frame(frame);
    size_t total = 0;
    while (total < data.size()) {
        ssize_t n = ::send(fd, data.data() + total, data.size() - total, 0);
        if (n <= 0) break;
        total += n;
    }
    bytes_sent += total;
    frames_sent++;
}

void Connection::send_text(const std::string& msg) {
    send_frame(create_text_frame(msg));
    messages_sent++;
}

void Connection::send_binary(const std::vector<uint8_t>& data) {
    send_frame(create_binary_frame(data));
    messages_sent++;
}

void Connection::send_close(uint16_t code, const std::string& reason) {
    if (state == ConnectionState::OPEN || state == ConnectionState::CONNECTING) {
        state = ConnectionState::CLOSING;
        send_frame(create_close_frame(code, reason));
    }
}

void Connection::send_ping() {
    send_frame(create_ping_frame());
}

void Connection::send_pong(const std::vector<uint8_t>& payload) {
    send_frame(create_pong_frame(payload));
}

bool Connection::read_data() {
    uint8_t buf[4096];
    ssize_t n = ::recv(fd, buf, sizeof(buf), 0);
    if (n <= 0) return false;
    recv_buffer.insert(recv_buffer.end(), buf, buf + n);
    bytes_received += n;
    last_activity = time(nullptr);
    return true;
}

std::vector<Frame> Connection::extract_frames() {
    std::vector<Frame> frames;
    while (!recv_buffer.empty()) {
        size_t consumed = 0;
        try {
            Frame f = parse_frame(recv_buffer.data(), recv_buffer.size(), consumed);
            frames.push_back(std::move(f));
            frames_received++;
            recv_buffer.erase(recv_buffer.begin(), recv_buffer.begin() + consumed);
        } catch (...) {
            break;
        }
    }
    return frames;
}

void Connection::close() {
    if (state != ConnectionState::CLOSED) {
        state = ConnectionState::CLOSED;
        ::close(fd);
    }
}

} // namespace ws
