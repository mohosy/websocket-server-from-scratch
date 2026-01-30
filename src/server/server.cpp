#include "server.h"
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <cstring>
#include <iostream>
#include <sstream>

namespace ws {

WebSocketServer::WebSocketServer() {
    pthread_mutex_init(&connections_mutex, nullptr);
}

WebSocketServer::~WebSocketServer() {
    stop();
    pthread_mutex_destroy(&connections_mutex);
}

void WebSocketServer::start() {
    listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (listen_fd < 0) { perror("socket"); return; }

    int opt = 1;
    setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(config.port);

    if (bind(listen_fd, (struct sockaddr*)&addr, sizeof(addr)) < 0) { perror("bind"); return; }
    if (listen(listen_fd, config.backlog) < 0) { perror("listen"); return; }

    running = true;
    std::cout << "WebSocket server listening on port " << config.port << std::endl;

    while (running) {
        struct sockaddr_in client_addr{};
        socklen_t client_len = sizeof(client_addr);
        int client_fd = accept(listen_fd, (struct sockaddr*)&client_addr, &client_len);
        if (client_fd < 0) {
            if (running) perror("accept");
            break;
        }

        std::string remote = std::string(inet_ntoa(client_addr.sin_addr)) + ":" + std::to_string(ntohs(client_addr.sin_port));
        auto* conn = new Connection(client_fd, remote);

        pthread_mutex_lock(&connections_mutex);
        if ((int)connections.size() >= config.max_connections) {
            pthread_mutex_unlock(&connections_mutex);
            ::close(client_fd);
            delete conn;
            continue;
        }
        connections[conn->id] = conn;
        pthread_mutex_unlock(&connections_mutex);

        auto* arg = new ClientThreadArg{this, conn};
        pthread_t tid;
        pthread_create(&tid, nullptr, client_thread, arg);
        pthread_detach(tid);
    }
}

void WebSocketServer::stop() {
    running = false;
    if (listen_fd >= 0) { ::close(listen_fd); listen_fd = -1; }

    pthread_mutex_lock(&connections_mutex);
    for (auto& [id, conn] : connections) {
        conn->close();
        delete conn;
    }
    connections.clear();
    pthread_mutex_unlock(&connections_mutex);
}

void* WebSocketServer::client_thread(void* arg) {
    auto* cta = static_cast<ClientThreadArg*>(arg);
    auto* server = cta->server;
    auto* conn = cta->conn;
    delete cta;

    // Read HTTP upgrade request
    char buf[4096];
    std::string http_data;
    while (http_data.find("\r\n\r\n") == std::string::npos) {
        ssize_t n = recv(conn->fd, buf, sizeof(buf), 0);
        if (n <= 0) { conn->close(); goto cleanup; }
        http_data.append(buf, n);
    }

    {
        auto req = parse_http_request(http_data);
        if (!validate_websocket_upgrade(req)) {
            std::string err = "HTTP/1.1 400 Bad Request\r\n\r\n";
            send(conn->fd, err.c_str(), err.size(), 0);
            conn->close();
            goto cleanup;
        }

        std::string accept_key = compute_accept_key(req.headers["sec-websocket-key"]);
        std::string response = build_upgrade_response(accept_key);
        send(conn->fd, response.c_str(), response.size(), 0);
        conn->state = ConnectionState::OPEN;
    }

    if (server->on_connect) server->on_connect(*conn);

    while (conn->state == ConnectionState::OPEN && server->running) {
        if (!conn->read_data()) break;
        auto frames = conn->extract_frames();
        for (auto& frame : frames) {
            server->handle_frame(*conn, frame);
        }
    }

cleanup:
    if (conn->state != ConnectionState::CLOSED) {
        if (server->on_close) server->on_close(*conn, 1006, "connection lost");
    }
    conn->close();

    pthread_mutex_lock(&server->connections_mutex);
    server->connections.erase(conn->id);
    pthread_mutex_unlock(&server->connections_mutex);

    // Remove from channels
    for (auto& ch : conn->subscriptions) {
        pthread_mutex_lock(&server->connections_mutex);
        server->channels[ch].erase(conn->id);
        pthread_mutex_unlock(&server->connections_mutex);
    }

    delete conn;
    return nullptr;
}

void WebSocketServer::handle_frame(Connection& conn, const Frame& frame) {
    switch (frame.opcode) {
        case Opcode::TEXT: {
            std::string msg(frame.payload.begin(), frame.payload.end());
            if (on_message) on_message(conn, msg, Opcode::TEXT);
            break;
        }
        case Opcode::BINARY: {
            std::string msg(frame.payload.begin(), frame.payload.end());
            if (on_message) on_message(conn, msg, Opcode::BINARY);
            break;
        }
        case Opcode::PING:
            conn.send_pong(frame.payload);
            break;
        case Opcode::PONG:
            conn.last_activity = time(nullptr);
            break;
        case Opcode::CLOSE: {
            uint16_t code = 1000;
            std::string reason;
            if (frame.payload.size() >= 2) {
                code = (frame.payload[0] << 8) | frame.payload[1];
                if (frame.payload.size() > 2)
                    reason.assign(frame.payload.begin() + 2, frame.payload.end());
            }
            if (on_close) on_close(conn, code, reason);
            if (conn.state == ConnectionState::OPEN) {
                conn.send_close(code, reason);
            }
            conn.state = ConnectionState::CLOSED;
            break;
        }
        default:
            break;
    }
}

void WebSocketServer::broadcast(const std::string& message, const std::string& exclude_id) {
    pthread_mutex_lock(&connections_mutex);
    for (auto& [id, conn] : connections) {
        if (id != exclude_id && conn->state == ConnectionState::OPEN)
            conn->send_text(message);
    }
    pthread_mutex_unlock(&connections_mutex);
}

void WebSocketServer::publish(const std::string& channel, const std::string& message) {
    pthread_mutex_lock(&connections_mutex);
    auto it = channels.find(channel);
    if (it != channels.end()) {
        for (auto& cid : it->second) {
            auto cit = connections.find(cid);
            if (cit != connections.end() && cit->second->state == ConnectionState::OPEN)
                cit->second->send_text(message);
        }
    }
    pthread_mutex_unlock(&connections_mutex);
}

void WebSocketServer::subscribe(Connection& conn, const std::string& channel) {
    pthread_mutex_lock(&connections_mutex);
    channels[channel].insert(conn.id);
    conn.subscriptions.insert(channel);
    pthread_mutex_unlock(&connections_mutex);
}

void WebSocketServer::unsubscribe(Connection& conn, const std::string& channel) {
    pthread_mutex_lock(&connections_mutex);
    channels[channel].erase(conn.id);
    conn.subscriptions.erase(channel);
    pthread_mutex_unlock(&connections_mutex);
}

void WebSocketServer::send_to(const std::string& conn_id, const std::string& message) {
    pthread_mutex_lock(&connections_mutex);
    auto it = connections.find(conn_id);
    if (it != connections.end() && it->second->state == ConnectionState::OPEN)
        it->second->send_text(message);
    pthread_mutex_unlock(&connections_mutex);
}

size_t WebSocketServer::connection_count() {
    pthread_mutex_lock(&connections_mutex);
    size_t n = connections.size();
    pthread_mutex_unlock(&connections_mutex);
    return n;
}

std::string WebSocketServer::get_stats_json() {
    pthread_mutex_lock(&connections_mutex);
    std::ostringstream ss;
    ss << "{\"connections\":" << connections.size() << ",\"channels\":" << channels.size() << "}";
    pthread_mutex_unlock(&connections_mutex);
    return ss.str();
}

} // namespace ws
