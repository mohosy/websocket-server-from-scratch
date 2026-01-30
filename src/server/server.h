#pragma once
#include "connection.h"
#include "../protocol/handshake.h"
#include <map>
#include <set>
#include <string>
#include <functional>
#include <pthread.h>
#include <cstdint>

namespace ws {

struct ServerConfig {
    uint16_t port = 9001;
    int max_connections = 100;
    int backlog = 10;
    size_t max_frame_size = 1048576;
    int ping_interval_sec = 30;
    int ping_timeout_sec = 10;
};

class WebSocketServer {
public:
    ServerConfig config;
    int listen_fd = -1;
    std::map<std::string, Connection*> connections;
    std::map<std::string, std::set<std::string>> channels;
    pthread_mutex_t connections_mutex;
    bool running = false;

    std::function<void(Connection&)> on_connect;
    std::function<void(Connection&, const std::string&, Opcode)> on_message;
    std::function<void(Connection&, uint16_t, const std::string&)> on_close;
    std::function<void(Connection&, const std::string&)> on_error;

    WebSocketServer();
    ~WebSocketServer();
    void start();
    void stop();
    static void* client_thread(void* arg);
    void handle_frame(Connection& conn, const Frame& frame);
    void broadcast(const std::string& message, const std::string& exclude_id = "");
    void publish(const std::string& channel, const std::string& message);
    void subscribe(Connection& conn, const std::string& channel);
    void unsubscribe(Connection& conn, const std::string& channel);
    size_t connection_count();
    std::string get_stats_json();

    void send_to(const std::string& conn_id, const std::string& message);
};

struct ClientThreadArg {
    WebSocketServer* server;
    Connection* conn;
};

} // namespace ws
