#pragma once
#include "../protocol/frame.h"
#include <string>
#include <vector>
#include <set>
#include <ctime>
#include <cstdint>

namespace ws {

enum class ConnectionState { CONNECTING, OPEN, CLOSING, CLOSED };

class Connection {
public:
    int fd;
    ConnectionState state;
    std::string id;
    std::string remote_addr;
    time_t connected_at;
    time_t last_activity;
    std::vector<uint8_t> recv_buffer;
    std::vector<Frame> fragment_buffer;
    std::set<std::string> subscriptions;
    std::string nickname;
    std::string current_room;

    uint64_t bytes_sent = 0;
    uint64_t bytes_received = 0;
    uint64_t frames_sent = 0;
    uint64_t frames_received = 0;
    uint64_t messages_sent = 0;

    Connection(int fd, const std::string& addr);
    void send_frame(const Frame& frame);
    void send_text(const std::string& msg);
    void send_binary(const std::vector<uint8_t>& data);
    void send_close(uint16_t code = 1000, const std::string& reason = "");
    void send_ping();
    void send_pong(const std::vector<uint8_t>& payload);
    bool read_data();
    std::vector<Frame> extract_frames();
    void close();
};

} // namespace ws
