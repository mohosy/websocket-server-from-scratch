#pragma once
#include <string>
#include <map>
#include <vector>

namespace ws {

struct HttpRequest {
    std::string method;
    std::string path;
    std::string version;
    std::map<std::string, std::string> headers;
};

HttpRequest parse_http_request(const std::string& raw);
bool validate_websocket_upgrade(const HttpRequest& req);
std::string compute_accept_key(const std::string& client_key);
std::string build_upgrade_response(const std::string& accept_key, const std::string& protocol = "");

std::vector<uint8_t> sha1(const std::string& input);
std::string base64_encode(const std::vector<uint8_t>& data);

} // namespace ws
