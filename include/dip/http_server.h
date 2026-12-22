#pragma once

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace dip {

/// 简化的 HTTP 请求对象
struct HttpRequest {
    std::string method;
    std::string path;
    std::string body;
    std::map<std::string, std::string> headers;
    std::map<std::string, std::string> params;   ///< 查询串与表单参数合并

    std::string param(const std::string& key, const std::string& fallback = std::string()) const;
    int intParam(const std::string& key, int fallback) const;
};

/// 简化的 HTTP 响应对象
struct HttpResponse {
    int status = 200;
    std::string contentType = "application/json; charset=utf-8";
    std::string body;

    static HttpResponse json(const std::string& payload, int status = 200);
    static HttpResponse text(const std::string& payload, const std::string& contentType, int status = 200);
};

/// 极简 HTTP 服务器：单线程 accept，按路径与方法分发，附带静态资源服务
class HttpServer {
public:
    using Handler = std::function<HttpResponse(const HttpRequest&)>;

    HttpServer(std::string host, int port);

    void route(const std::string& method, const std::string& path, Handler handler);
    /// 挂载静态目录，如 serveStatic("/", "web")
    void serveStatic(const std::string& directoryPrefix, const std::string& localDirectory);

    /// 阻塞式运行，返回 false 表示端口监听失败
    bool listenAndServe();

    /// JSON 字符串转义
    static std::string escapeJson(const std::string& text);

private:
    struct Route {
        std::string method;
        std::string path;
        Handler handler;
    };

    std::string host_;
    int port_;
    std::vector<Route> routes_;
    std::vector<std::pair<std::string, std::string>> staticDirs_;

    HttpResponse dispatch(const HttpRequest& request) const;
    HttpResponse serveFile(const std::string& path) const;
    static std::string urlDecode(const std::string& text);
    static void parseQuery(const std::string& query, std::map<std::string, std::string>& out);
};

}  // namespace dip
