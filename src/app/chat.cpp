#include "chat.h"
#include <sstream>
#include <algorithm>

namespace ws {

void ChatRoom::join(const std::string& conn_id, const std::string& nickname) {
    members.insert(conn_id);
    add_message("system", nickname + " joined the room");
}

void ChatRoom::leave(const std::string& conn_id) {
    members.erase(conn_id);
}

void ChatRoom::add_message(const std::string& nickname, const std::string& message) {
    history.emplace_back(time(nullptr), nickname, message);
    if (history.size() > 500) history.erase(history.begin(), history.begin() + 100);
}

std::string ChatRoom::get_history(int last_n) {
    std::ostringstream ss;
    int start = std::max(0, (int)history.size() - last_n);
    for (int i = start; i < (int)history.size(); i++) {
        auto& [ts, nick, msg] = history[i];
        ss << "[" << nick << "] " << msg << "\n";
    }
    return ss.str();
}

void ChatApp::handle_connect(WebSocketServer& /*server*/, Connection& conn) {
    conn.send_text("Welcome, " + conn.nickname + "! Type /help for commands.");
}

void ChatApp::handle_disconnect(WebSocketServer& server, Connection& conn) {
    if (!conn.current_room.empty()) {
        auto it = rooms.find(conn.current_room);
        if (it != rooms.end()) {
            it->second.leave(conn.id);
            it->second.add_message("system", conn.nickname + " left the room");
            for (auto& mid : it->second.members)
                server.send_to(mid, "[system] " + conn.nickname + " disconnected");
        }
    }
}

void ChatApp::handle_message(WebSocketServer& server, Connection& conn, const std::string& msg) {
    if (msg.empty()) return;

    if (msg[0] == '/') {
        std::istringstream iss(msg);
        std::string cmd, arg;
        iss >> cmd;
        std::getline(iss >> std::ws, arg);

        if (cmd == "/help") {
            conn.send_text("Commands: /join <room>, /leave, /nick <name>, /rooms, /who, /history, /help");
        } else if (cmd == "/join") {
            if (arg.empty()) { conn.send_text("Usage: /join <room>"); return; }
            if (!conn.current_room.empty()) {
                auto it = rooms.find(conn.current_room);
                if (it != rooms.end()) {
                    it->second.leave(conn.id);
                    for (auto& mid : it->second.members)
                        server.send_to(mid, "[system] " + conn.nickname + " left");
                }
            }
            rooms.try_emplace(arg, arg);
            rooms[arg].join(conn.id, conn.nickname);
            conn.current_room = arg;
            server.subscribe(conn, "room:" + arg);
            conn.send_text("Joined room: " + arg);
            for (auto& mid : rooms[arg].members) {
                if (mid != conn.id)
                    server.send_to(mid, "[system] " + conn.nickname + " joined");
            }
        } else if (cmd == "/leave") {
            if (conn.current_room.empty()) { conn.send_text("Not in a room"); return; }
            auto it = rooms.find(conn.current_room);
            if (it != rooms.end()) {
                it->second.leave(conn.id);
                for (auto& mid : it->second.members)
                    server.send_to(mid, "[system] " + conn.nickname + " left");
            }
            server.unsubscribe(conn, "room:" + conn.current_room);
            conn.send_text("Left room: " + conn.current_room);
            conn.current_room.clear();
        } else if (cmd == "/nick") {
            if (arg.empty()) { conn.send_text("Usage: /nick <name>"); return; }
            std::string old = conn.nickname;
            conn.nickname = arg;
            conn.send_text("Nickname changed to: " + arg);
            if (!conn.current_room.empty()) {
                auto it = rooms.find(conn.current_room);
                if (it != rooms.end())
                    for (auto& mid : it->second.members)
                        if (mid != conn.id)
                            server.send_to(mid, "[system] " + old + " is now " + arg);
            }
        } else if (cmd == "/rooms") {
            std::ostringstream ss;
            ss << "Rooms:\n";
            for (auto& [name, room] : rooms)
                ss << "  " << name << " (" << room.members.size() << " users)\n";
            conn.send_text(ss.str());
        } else if (cmd == "/who") {
            if (conn.current_room.empty()) { conn.send_text("Not in a room"); return; }
            auto it = rooms.find(conn.current_room);
            if (it == rooms.end()) return;
            std::ostringstream ss;
            ss << "Users in " << conn.current_room << ": ";
            // We'd need access to connections to get nicknames; simplified
            ss << it->second.members.size() << " connected";
            conn.send_text(ss.str());
        } else if (cmd == "/history") {
            if (conn.current_room.empty()) { conn.send_text("Not in a room"); return; }
            auto it = rooms.find(conn.current_room);
            if (it != rooms.end()) conn.send_text(it->second.get_history());
        } else {
            conn.send_text("Unknown command: " + cmd);
        }
    } else {
        if (conn.current_room.empty()) {
            conn.send_text("Join a room first with /join <room>");
            return;
        }
        auto it = rooms.find(conn.current_room);
        if (it != rooms.end()) {
            it->second.add_message(conn.nickname, msg);
            std::string broadcast_msg = "[" + conn.nickname + "] " + msg;
            for (auto& mid : it->second.members)
                server.send_to(mid, broadcast_msg);
        }
    }
}

} // namespace ws
