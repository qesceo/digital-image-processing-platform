#pragma once

#include <string>

namespace dip {

class AlarmService;
class AuthService;
class HistoryService;
class HttpServer;
class KnowledgeService;
class ParamService;
class ReportService;
class TaskService;

/// 业务服务的集合，由 main 装配后交给路由模块
struct PlatformContext {
    AlarmService* alarm = nullptr;
    AuthService* auth = nullptr;
    TaskService* task = nullptr;
    HistoryService* history = nullptr;
    ParamService* params = nullptr;
    KnowledgeService* knowledge = nullptr;
    ReportService* report = nullptr;
    std::string sampleDir;
    std::string outputDir;
};

/// 注册全部 REST 接口
void registerRoutes(HttpServer& server, const PlatformContext& context);

}  // namespace dip
