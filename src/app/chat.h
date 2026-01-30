#pragma once
#include "../server/server.h"
#include <string>
#include <map>
#include <set>
#include <vector>
#include <tuple>
#include <ctime>

namespace ws {

class ChatRoom {
public:
    std::string name;
    std::set<std::string> members;
    std::vector<std::tuple<time_t, std::string, std::string>> history;

    ChatRoom() = default;
    explicit ChatRoom(const std::string& name) : name(name) {}
    void join(const std::string& conn_id, const std::string& nickname);
    void leave(const std::string& conn_id);
    void add_message(const std::string& nickname, const std::string& message);
    std::string get_history(int last_n = 50);
};

class ChatApp {
public:
    std::map<std::string, ChatRoom> rooms;

    void handle_message(WebSocketServer& server, Connection& conn, const std::string& msg);
    void handle_connect(WebSocketServer& server, Connection& conn);
    void handle_disconnect(WebSocketServer& server, Connection& conn);
};

} // namespace ws
