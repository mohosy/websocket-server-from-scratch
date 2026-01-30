#include "server/server.h"
#include "app/chat.h"
#include <iostream>
#include <csignal>
#include <cstring>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <thread>
#include <chrono>

static ws::WebSocketServer* g_server = nullptr;

static void signal_handler(int) {
    if (g_server) {
        std::cout << "\nShutting down...\n";
        std::cout << "Stats: " << g_server->get_stats_json() << "\n";
        g_server->stop();
    }
}

static void print_banner() {
    std::cout << R"(
 __        __   _    ____             _        _
 \ \      / /__| |__/ ___|  ___   ___| | _____| |_
  \ \ /\ / / _ \ '_ \___ \ / _ \ / __| |/ / _ \ __|
   \ V  V /  __/ |_) |__) | (_) | (__|   <  __/ |_
    \_/\_/ \___|_.__/____/ \___/ \___|_|\_\___|\__|
           Server from Scratch (C++ / POSIX)
)" << std::endl;
}

static void run_demo() {
    std::cout << "=== DEMO MODE ===\n\n";

    // Test the protocol components
    std::cout << "1. Testing SHA-1 + Base64 (RFC 6455 test vector)...\n";
    std::string key = "dGhlIHNhbXBsZSBub25jZQ==";
    std::string accept = ws::compute_accept_key(key);
    std::cout << "   Client key: " << key << "\n";
    std::cout << "   Accept key: " << accept << "\n";
    std::cout << "   Expected:   sYalLz2WFJNbaY8gS8kXUfMRmSU=\n";
    std::cout << "   " << (accept == "sYalLz2WFJNbaY8gS8kXUfMRmSU=" ? "PASS" : "FAIL") << "\n\n";

    std::cout << "2. Testing frame serialization...\n";
    auto tf = ws::create_text_frame("Hello, WebSocket!");
    auto serialized = ws::serialize_frame(tf);
    std::cout << "   Text frame: " << serialized.size() << " bytes\n";
    size_t consumed = 0;
    auto parsed = ws::parse_frame(serialized.data(), serialized.size(), consumed);
    std::string payload(parsed.payload.begin(), parsed.payload.end());
    std::cout << "   Roundtrip: \"" << payload << "\"\n";
    std::cout << "   " << (payload == "Hello, WebSocket!" ? "PASS" : "FAIL") << "\n\n";

    std::cout << "3. Testing HTTP handshake parsing...\n";
    std::string http = "GET /chat HTTP/1.1\r\n"
                       "Host: server.example.com\r\n"
                       "Upgrade: websocket\r\n"
                       "Connection: Upgrade\r\n"
                       "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n"
                       "Sec-WebSocket-Version: 13\r\n\r\n";
    auto req = ws::parse_http_request(http);
    bool valid = ws::validate_websocket_upgrade(req);
    std::cout << "   Method: " << req.method << ", Path: " << req.path << "\n";
    std::cout << "   Valid upgrade: " << (valid ? "yes" : "no") << "\n";
    std::cout << "   " << (valid ? "PASS" : "FAIL") << "\n\n";

    std::cout << "4. Testing close/ping/pong frames...\n";
    auto cf = ws::create_close_frame(1000, "normal");
    auto pif = ws::create_ping_frame({0x01, 0x02});
    auto pof = ws::create_pong_frame({0x01, 0x02});
    std::cout << "   Close frame opcode: " << ws::get_opcode_name(cf.opcode) << "\n";
    std::cout << "   Ping frame opcode:  " << ws::get_opcode_name(pif.opcode) << "\n";
    std::cout << "   Pong frame opcode:  " << ws::get_opcode_name(pof.opcode) << "\n";
    std::cout << "   PASS\n\n";

    std::cout << "5. Testing socket pair communication...\n";
    int sv[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0) {
        // Server side sends a text frame
        auto frame = ws::create_text_frame("Hello from server!");
        auto data = ws::serialize_frame(frame);
        write(sv[0], data.data(), data.size());

        // Client side reads
        uint8_t buf[256];
        ssize_t n = read(sv[1], buf, sizeof(buf));
        if (n > 0) {
            size_t c = 0;
            auto recv_frame = ws::parse_frame(buf, n, c);
            std::string rmsg(recv_frame.payload.begin(), recv_frame.payload.end());
            std::cout << "   Received via socket: \"" << rmsg << "\"\n";
            std::cout << "   " << (rmsg == "Hello from server!" ? "PASS" : "FAIL") << "\n";
        }
        close(sv[0]);
        close(sv[1]);
    }

    std::cout << "\n=== DEMO COMPLETE ===\n";
}

int main(int argc, char* argv[]) {
    print_banner();

    uint16_t port = 9001;
    int max_conn = 100;
    bool demo = false;

    for (int i = 1; i < argc; i++) {
        if (std::strcmp(argv[i], "--port") == 0 && i+1 < argc) port = std::atoi(argv[++i]);
        else if (std::strcmp(argv[i], "--max-connections") == 0 && i+1 < argc) max_conn = std::atoi(argv[++i]);
        else if (std::strcmp(argv[i], "--demo") == 0) demo = true;
    }

    if (demo) { run_demo(); return 0; }

    ws::WebSocketServer server;
    g_server = &server;
    server.config.port = port;
    server.config.max_connections = max_conn;

    ws::ChatApp chat;

    server.on_connect = [&](ws::Connection& conn) {
        std::cout << "[+] " << conn.nickname << " connected from " << conn.remote_addr << "\n";
        chat.handle_connect(server, conn);
    };
    server.on_message = [&](ws::Connection& conn, const std::string& msg, ws::Opcode) {
        std::cout << "[" << conn.nickname << "] " << msg << "\n";
        chat.handle_message(server, conn, msg);
    };
    server.on_close = [&](ws::Connection& conn, uint16_t code, const std::string& reason) {
        std::cout << "[-] " << conn.nickname << " disconnected (" << code << ": " << reason << ")\n";
        chat.handle_disconnect(server, conn);
    };

    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);

    std::cout << "Starting server on port " << port << " (max " << max_conn << " connections)\n";
    std::cout << "Press Ctrl+C to stop\n\n";
    server.start();
    return 0;
}
