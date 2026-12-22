#include "dip/http_server.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>

#include "dip/storage.h"

#if defined(_WIN32)
#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "ws2_32.lib")
using SocketHandle = SOCKET;
constexpr SocketHandle kInvalidSocket = INVALID_SOCKET;
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
using SocketHandle = int;
constexpr SocketHandle kInvalidSocket = -1;
#endif

namespace dip {
namespace {

#if defined(_WIN32)
void closeSocket(SocketHandle socket) {
    closesocket(socket);
}
#else
void closeSocket(SocketHandle socket) {
    close(socket);
}
#endif

std::string mimeTypeOf(const std::string& path) {
    const std::size_t dot = path.find_last_of('.');
    const std::string ext = dot == std::string::npos ? std::string() : path.substr(dot + 1);
    if (ext == "html" || ext == "htm") {
        return "text/html; charset=utf-8";
    }
    if (ext == "css") {
        return "text/css; charset=utf-8";
    }
    if (ext == "js") {
        return "application/javascript; charset=utf-8";
    }
    if (ext == "json") {
        return "application/json; charset=utf-8";
    }
    if (ext == "png") {
        return "image/png";
    }
    if (ext == "jpg" || ext == "jpeg") {
        return "image/jpeg";
    }
    if (ext == "bmp") {
        return "image/bmp";
    }
    if (ext == "svg") {
        return "image/svg+xml";
    }
    return "application/octet-stream";
}

}  // namespace

std::string HttpRequest::param(const std::string& key, const std::string& fallback) const {
    const auto it = params.find(key);
    return it == params.end() ? fallback : it->second;
}

int HttpRequest::intParam(const std::string& key, int fallback) const {
    const auto it = params.find(key);
    if (it == params.end() || it->second.empty()) {
        return fallback;
    }
    return std::atoi(it->second.c_str());
}

HttpResponse HttpResponse::json(const std::string& payload, int status) {
    HttpResponse response;
    response.status = status;
    response.contentType = "application/json; charset=utf-8";
    response.body = payload;
    return response;
}

HttpResponse HttpResponse::text(const std::string& payload, const std::string& contentType, int status) {
    HttpResponse response;
    response.status = status;
    response.contentType = contentType;
    response.body = payload;
    return response;
}

std::string HttpServer::escapeJson(const std::string& text) {
    std::string result;
    result.reserve(text.size() + 8);
    for (const char ch : text) {
        switch (ch) {
            case '"':
                result += "\\\"";
                break;
            case '\\':
                result += "\\\\";
                break;
            case '\n':
                result += "\\n";
                break;
            case '\r':
                result += "\\r";
                break;
            case '\t':
                result += "\\t";
                break;
            default:
                if (static_cast<unsigned char>(ch) < 0x20) {
                    result += ' ';
                } else {
                    result.push_back(ch);
                }
                break;
        }
    }
    return result;
}

std::string HttpServer::urlDecode(const std::string& text) {
    std::string result;
    result.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '+') {
            result.push_back(' ');
        } else if (text[i] == '%' && i + 2 < text.size()) {
            const std::string hex = text.substr(i + 1, 2);
            char ch = static_cast<char>(std::strtol(hex.c_str(), nullptr, 16));
            result.push_back(ch);
            i += 2;
        } else {
            result.push_back(text[i]);
        }
    }
    return result;
}

void HttpServer::parseQuery(const std::string& query, std::map<std::string, std::string>& out) {
    for (const std::string& pair : storage::split(query, '&')) {
        if (pair.empty()) {
            continue;
        }
        const std::size_t pos = pair.find('=');
        if (pos == std::string::npos) {
            out[urlDecode(pair)] = std::string();
        } else {
            out[urlDecode(pair.substr(0, pos))] = urlDecode(pair.substr(pos + 1));
        }
    }
}

HttpServer::HttpServer(std::string host, int port) : host_(std::move(host)), port_(port) {}

void HttpServer::route(const std::string& method, const std::string& path, Handler handler) {
    routes_.push_back({method, path, std::move(handler)});
}

void HttpServer::serveStatic(const std::string& directoryPrefix, const std::string& localDirectory) {
    staticDirs_.emplace_back(directoryPrefix, localDirectory);
}

HttpResponse HttpServer::dispatch(const HttpRequest& request) const {
    for (const Route& route : routes_) {
        if (route.method == request.method && route.path == request.path) {
            return route.handler(request);
        }
    }
    if (request.path.rfind("/api/", 0) == 0) {
        return HttpResponse::json("{\"success\":false,\"message\":\"接口不存在\"}", 404);
    }
    return serveFile(request.path);
}

HttpResponse HttpServer::serveFile(const std::string& path) const {
    for (const auto& entry : staticDirs_) {
        if (path.rfind(entry.first, 0) != 0) {
            continue;
        }
        std::string relative = path.substr(entry.first.size());
        if (relative.empty() || relative == "/") {
            relative = "/index.html";
        }
        if (relative.find("..") != std::string::npos) {
            break;
        }
        const std::string fullPath = entry.second + relative;
        std::ifstream in(fullPath, std::ios::binary);
        if (!in) {
            continue;
        }
        std::ostringstream oss;
        oss << in.rdbuf();
        return HttpResponse::text(oss.str(), mimeTypeOf(fullPath));
    }
    return HttpResponse::text("<h1>404 Not Found</h1>", "text/html; charset=utf-8", 404);
}

bool HttpServer::listenAndServe() {
#if defined(_WIN32)
    WSADATA wsaData{};
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        std::cerr << "Winsock 初始化失败" << std::endl;
        return false;
    }
#endif
    const SocketHandle serverSocket = socket(AF_INET, SOCK_STREAM, 0);
    if (serverSocket == kInvalidSocket) {
        std::cerr << "创建套接字失败" << std::endl;
        return false;
    }
    int reuse = 1;
    setsockopt(serverSocket, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(static_cast<unsigned short>(port_));
    address.sin_addr.s_addr = (host_.empty() || host_ == "0.0.0.0") ? INADDR_ANY : inet_addr(host_.c_str());

    if (bind(serverSocket, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0) {
        std::cerr << "端口绑定失败，可能已被占用：" << port_ << std::endl;
        closeSocket(serverSocket);
        return false;
    }
    if (listen(serverSocket, 16) != 0) {
        std::cerr << "监听失败" << std::endl;
        closeSocket(serverSocket);
        return false;
    }

    std::cout << "数字图像处理平台已启动：http://127.0.0.1:" << port_ << std::endl;

    while (true) {
        sockaddr_in clientAddress{};
#if defined(_WIN32)
        int clientLength = sizeof(clientAddress);
#else
        socklen_t clientLength = sizeof(clientAddress);
#endif
        const SocketHandle client = accept(serverSocket, reinterpret_cast<sockaddr*>(&clientAddress), &clientLength);
        if (client == kInvalidSocket) {
            continue;
        }

        std::string raw;
        char buffer[8192];
        std::size_t headerEnd = std::string::npos;
        while (true) {
            const int received = recv(client, buffer, sizeof(buffer), 0);
            if (received <= 0) {
                break;
            }
            raw.append(buffer, static_cast<std::size_t>(received));
            headerEnd = raw.find("\r\n\r\n");
            if (headerEnd != std::string::npos) {
                break;
            }
            if (raw.size() > 1024 * 1024) {
                break;
            }
        }

        HttpResponse response = HttpResponse::text("<h1>400 Bad Request</h1>", "text/html; charset=utf-8", 400);
        if (headerEnd != std::string::npos) {
            HttpRequest request;
            std::istringstream headerStream(raw.substr(0, headerEnd));
            std::string requestLine;
            std::getline(headerStream, requestLine);
            {
                std::istringstream lineStream(requestLine);
                std::string target;
                std::string version;
                lineStream >> request.method >> target >> version;
                const std::size_t question = target.find('?');
                request.path = question == std::string::npos ? target : target.substr(0, question);
                if (question != std::string::npos) {
                    parseQuery(target.substr(question + 1), request.params);
                }
            }
            std::string headerLine;
            std::size_t contentLength = 0;
            while (std::getline(headerStream, headerLine)) {
                if (!headerLine.empty() && headerLine.back() == '\r') {
                    headerLine.pop_back();
                }
                const std::size_t colon = headerLine.find(':');
                if (colon == std::string::npos) {
                    continue;
                }
                std::string key = headerLine.substr(0, colon);
                std::string value = storage::trim(headerLine.substr(colon + 1));
                std::transform(key.begin(), key.end(), key.begin(),
                               [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                if (key == "content-length") {
                    contentLength = static_cast<std::size_t>(std::atoi(value.c_str()));
                }
                request.headers[key] = value;
            }

            std::string body = raw.substr(headerEnd + 4);
            while (body.size() < contentLength) {
                const int received = recv(client, buffer, sizeof(buffer), 0);
                if (received <= 0) {
                    break;
                }
                body.append(buffer, static_cast<std::size_t>(received));
            }
            request.body = body;
            if (!body.empty()) {
                const std::string contentType = request.headers["content-type"];
                if (contentType.find("application/x-www-form-urlencoded") != std::string::npos) {
                    parseQuery(body, request.params);
                }
            }
            response = dispatch(request);
        }

        std::ostringstream oss;
        oss << "HTTP/1.1 " << response.status << " OK\r\n"
            << "Content-Type: " << response.contentType << "\r\n"
            << "Content-Length: " << response.body.size() << "\r\n"
            << "Connection: close\r\n"
            << "Cache-Control: no-store\r\n\r\n"
            << response.body;
        const std::string payload = oss.str();
        std::size_t sent = 0;
        while (sent < payload.size()) {
            const int chunk = send(client, payload.c_str() + sent, static_cast<int>(payload.size() - sent), 0);
            if (chunk <= 0) {
                break;
            }
            sent += static_cast<std::size_t>(chunk);
        }
        closeSocket(client);
    }
}

}  // namespace dip
