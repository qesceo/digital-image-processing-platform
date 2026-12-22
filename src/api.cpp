#include "dip/api.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <stdexcept>
#include <vector>

#include "dip/alarm.h"
#include "dip/auth.h"
#include "dip/history.h"
#include "dip/http_server.h"
#include "dip/image_io.h"
#include "dip/image_ops.h"
#include "dip/knowledge.h"
#include "dip/params.h"
#include "dip/report.h"
#include "dip/storage.h"
#include "dip/task.h"

namespace dip {
namespace {

std::string quote(const std::string& text) {
    return "\"" + HttpServer::escapeJson(text) + "\"";
}

std::string boolText(bool value) {
    return value ? "true" : "false";
}

HttpResponse ok(const std::string& data, const std::string& message) {
    return HttpResponse::json("{\"success\":true,\"message\":" + quote(message) + ",\"data\":" + data + "}");
}

HttpResponse fail(const std::string& message, int status = 400) {
    return HttpResponse::json("{\"success\":false,\"message\":" + quote(message) + "}", status);
}

bool authorize(const HttpRequest& request, const PlatformContext& ctx, const User** user, HttpResponse* denied) {
    std::string token = request.param("token");
    if (token.empty()) {
        const auto it = request.headers.find("authorization");
        if (it != request.headers.end()) {
            const std::string& value = it->second;
            const std::size_t pos = value.find("Bearer ");
            token = pos == std::string::npos ? value : value.substr(pos + 7);
        }
    }
    const User* current = ctx.auth->userByToken(token);
    if (current == nullptr) {
        *denied = fail("未登录或会话已过期，请重新登录", 401);
        return false;
    }
    *user = current;
    return true;
}

std::string alarmJson(const AlarmRecord& record) {
    std::ostringstream oss;
    oss << "{\"id\":" << quote(record.id)
        << ",\"type\":" << quote(record.type)
        << ",\"level\":" << quote(toString(record.level))
        << ",\"module\":" << quote(record.module)
        << ",\"message\":" << quote(record.message)
        << ",\"createdAt\":" << quote(record.createdAt)
        << ",\"read\":" << boolText(record.read)
        << ",\"status\":" << quote(record.status)
        << ",\"handler\":" << quote(record.handler)
        << ",\"handledAt\":" << quote(record.handledAt)
        << "}";
    return oss.str();
}

std::string taskJson(const TaskSpec& task) {
    std::ostringstream oss;
    oss << "{\"id\":" << quote(task.id)
        << ",\"name\":" << quote(task.name)
        << ",\"type\":" << quote(task.type)
        << ",\"priority\":" << task.priority
        << ",\"triggerMode\":" << quote(task.triggerMode)
        << ",\"scheduledAt\":" << quote(task.scheduledAt)
        << ",\"intervalMinutes\":" << task.intervalMinutes
        << ",\"dependsOn\":" << quote(task.dependsOn)
        << ",\"status\":" << quote(toString(task.status))
        << ",\"message\":" << quote(task.message)
        << ",\"inputPath\":" << quote(task.inputPath)
        << ",\"outputPath\":" << quote(task.outputPath)
        << ",\"createdAt\":" << quote(task.createdAt)
        << ",\"startedAt\":" << quote(task.startedAt)
        << ",\"finishedAt\":" << quote(task.finishedAt)
        << "}";
    return oss.str();
}

std::string historyJson(const HistoryRecord& record) {
    std::ostringstream oss;
    oss << "{\"id\":" << quote(record.id)
        << ",\"operator\":" << quote(record.operatorName)
        << ",\"imageName\":" << quote(record.imageName)
        << ",\"outputName\":" << quote(record.outputName)
        << ",\"algorithm\":" << quote(record.algorithm)
        << ",\"params\":" << quote(record.paramSummary)
        << ",\"status\":" << quote(record.status)
        << ",\"message\":" << quote(record.message)
        << ",\"costMs\":" << record.costMs
        << ",\"createdAt\":" << quote(record.createdAt)
        << "}";
    return oss.str();
}

std::string paramJson(const ParamItem& item) {
    std::ostringstream oss;
    oss << "{\"key\":" << quote(item.key)
        << ",\"value\":" << quote(item.value)
        << ",\"group\":" << quote(item.group)
        << ",\"description\":" << quote(item.description)
        << ",\"version\":" << item.version
        << ",\"updatedAt\":" << quote(item.updatedAt)
        << ",\"updatedBy\":" << quote(item.updatedBy)
        << "}";
    return oss.str();
}

std::string docJson(const KnowledgeDoc& doc) {
    std::ostringstream oss;
    oss << "{\"id\":" << quote(doc.id)
        << ",\"title\":" << quote(doc.title)
        << ",\"category\":" << quote(doc.category)
        << ",\"content\":" << quote(doc.content)
        << ",\"version\":" << quote(doc.version)
        << ",\"updatedAt\":" << quote(doc.updatedAt)
        << ",\"historyCount\":" << doc.history.size()
        << "}";
    return oss.str();
}

std::string reportJson(const ReportResult& result) {
    std::ostringstream oss;
    oss << "{\"id\":" << quote(result.id)
        << ",\"title\":" << quote(result.title)
        << ",\"type\":" << quote(result.type)
        << ",\"fileName\":" << quote(result.fileName)
        << ",\"summary\":" << quote(result.summary)
        << ",\"createdAt\":" << quote(result.createdAt)
        << "}";
    return oss.str();
}

std::string userJson(const User& user) {
    std::ostringstream oss;
    oss << "{\"id\":" << quote(user.id)
        << ",\"username\":" << quote(user.username)
        << ",\"displayName\":" << quote(user.displayName)
        << ",\"role\":" << quote(user.role)
        << ",\"enabled\":" << boolText(user.enabled)
        << ",\"lastLoginAt\":" << quote(user.lastLoginAt)
        << "}";
    return oss.str();
}

std::string joinObjects(const std::vector<std::string>& objects) {
    std::string result = "[";
    for (std::size_t i = 0; i < objects.size(); ++i) {
        if (i > 0) {
            result += ",";
        }
        result += objects[i];
    }
    result += "]";
    return result;
}

double meanGray(const Image& image) {
    const Image gray = image.toGray();
    double sum = 0.0;
    for (int y = 0; y < gray.height(); ++y) {
        for (int x = 0; x < gray.width(); ++x) {
            sum += gray.at(x, y);
        }
    }
    const double pixels = static_cast<double>(gray.width()) * gray.height();
    return pixels > 0.0 ? sum / pixels : 0.0;
}

}  // namespace

void registerRoutes(HttpServer& server, const PlatformContext& context) {
    AlarmService& alarm = *context.alarm;
    AuthService& auth = *context.auth;
    TaskService& task = *context.task;
    HistoryService& history = *context.history;
    ParamService& params = *context.params;
    KnowledgeService& knowledge = *context.knowledge;
    ReportService& report = *context.report;

    server.route("GET", "/api/health", [](const HttpRequest&) {
        return ok("{\"version\":\"1.0\"}", "服务正常");
    });

    /* ---------- 登录与会话 ---------- */
    server.route("POST", "/api/login", [&auth](const HttpRequest& request) {
        std::string token;
        std::string error;
        if (!auth.login(request.param("username"), request.param("password"), &token, &error)) {
            return fail(error, 401);
        }
        const User* user = auth.userByToken(token);
        std::ostringstream oss;
        oss << "{\"token\":" << quote(token) << ",\"user\":"
            << (user != nullptr ? userJson(*user) : std::string("null")) << "}";
        return ok(oss.str(), "登录成功");
    });

    server.route("POST", "/api/logout", [&auth](const HttpRequest& request) {
        auth.logout(request.param("token"));
        return ok("null", "已退出登录");
    });

    /* ---------- 总览 ---------- */
    server.route("GET", "/api/overview", [&](const HttpRequest& request) {
        const User* user = nullptr;
        HttpResponse denied;
        if (!authorize(request, context, &user, &denied)) {
            return denied;
        }
        const AlarmStatistics stats = alarm.statistics();
        std::ostringstream oss;
        oss << "{\"alarmTotal\":" << stats.total
            << ",\"alarmUnread\":" << stats.unread
            << ",\"alarmHighestLevel\":" << quote(toString(stats.highestLevel))
            << ",\"alarmLatestTime\":" << quote(stats.latestTime.empty() ? "暂无告警" : stats.latestTime)
            << ",\"alarmResolutionRate\":" << stats.resolutionRate
            << ",\"alarmAverageResponseMinutes\":" << stats.averageResponseMinutes
            << ",\"mostActiveModule\":" << quote(stats.mostActiveModule)
            << ",\"handler\":" << quote(user->displayName)
            << ",\"pendingTasks\":" << task.scheduleQueue().size()
            << ",\"moduleDistribution\":{";
        bool first = true;
        for (const auto& entry : stats.byModule) {
            if (!first) {
                oss << ",";
            }
            first = false;
            oss << quote(entry.first) << ":" << entry.second;
        }
        oss << "},\"algorithmUsage\":[";
        const auto usage = history.algorithmUsage();
        for (std::size_t i = 0; i < usage.size(); ++i) {
            if (i > 0) {
                oss << ",";
            }
            oss << "{\"algorithm\":" << quote(usage[i].first) << ",\"count\":" << usage[i].second << "}";
        }
        oss << "],\"recentAlarms\":[";
        const auto recent = alarm.query(AlarmQuery{});
        for (std::size_t i = 0; i < recent.size() && i < 5; ++i) {
            if (i > 0) {
                oss << ",";
            }
            oss << alarmJson(recent[i]);
        }
        oss << "]}";
        return ok(oss.str(), "总览数据加载成功");
    });

    /* ---------- 图像增强与效果预览 ---------- */
    server.route("POST", "/api/enhance", [&](const HttpRequest& request) {
        const User* user = nullptr;
        HttpResponse denied;
        if (!authorize(request, context, &user, &denied)) {
            return denied;
        }
        if (!auth.hasPermission(*user, "image.process")) {
            return fail("当前账号无图像处理权限", 403);
        }
        const std::string sample = request.param("sample");
        if (sample.empty()) {
            return fail("请选择待处理图像");
        }
        EnhanceParams enhanceParams;
        enhanceParams.brightness = std::atof(request.param("brightness", "0").c_str());
        enhanceParams.contrast = std::atof(request.param("contrast", "1").c_str());
        enhanceParams.gamma = std::atof(request.param("gamma", "1").c_str());
        enhanceParams.sharpenAmount = std::atof(request.param("sharpen", "0").c_str());
        enhanceParams.medianSize = std::atoi(request.param("median", "0").c_str());
        enhanceParams.blurRadius = std::atoi(request.param("blur", "0").c_str());
        enhanceParams.equalize = request.param("equalize", "0") == "1";
        const std::string validation = enhanceParams.validate();
        if (!validation.empty()) {
            return fail(validation);
        }

        const std::string algorithm = request.param("algorithm", "组合增强");
        const auto begin = std::chrono::steady_clock::now();
        HistoryRecord record;
        record.operatorName = user->displayName;
        record.imageName = sample;
        record.algorithm = algorithm;
        record.paramSummary = enhanceParams.toString();

        std::string outputUrl;
        double before = 0.0;
        double after = 0.0;
        try {
            const std::string inputPath = context.sampleDir + "/" + sample;
            const Image original = ImageIO::load(inputPath);
            Image processed;
            if (algorithm == "直方图均衡") {
                processed = histogramEqualize(original);
            } else if (algorithm == "边缘检测") {
                processed = sobelEdge(original);
            } else if (algorithm == "自适应阈值") {
                processed = otsuThreshold(original);
            } else if (algorithm == "伪彩色") {
                processed = pseudoColor(original);
            } else {
                processed = enhance(original, enhanceParams);
            }
            const std::string outputName = "enhanced_" + storage::nextId("IMG").substr(4) + ".bmp";
            const std::string outputPath = context.outputDir + "/" + outputName;
            if (!ImageIO::save(processed, outputPath)) {
                throw std::runtime_error("输出文件写入失败");
            }
            outputUrl = "/output/" + outputName;
            before = meanGray(original);
            after = meanGray(processed);
            record.outputName = outputName;
            record.status = "成功";
            record.message = "平均灰度 " + std::to_string(static_cast<int>(before)) + " -> " +
                             std::to_string(static_cast<int>(after));
        } catch (const std::exception& ex) {
            record.status = "失败";
            record.message = ex.what();
            history.add(record);
            alarm.raise("图像处理异常", "图像增强", std::string("处理 ") + sample + " 失败：" + ex.what(), nullptr);
            return fail(std::string("处理失败：") + ex.what(), 500);
        }

        const auto end = std::chrono::steady_clock::now();
        record.costMs = std::chrono::duration_cast<std::chrono::milliseconds>(end - begin).count();
        history.add(record);
        auth.audit(user->username, "图像增强", sample + " / " + algorithm, "127.0.0.1");

        std::ostringstream oss;
        oss << "{\"output\":" << quote(outputUrl)
            << ",\"sample\":" << quote(sample)
            << ",\"algorithm\":" << quote(algorithm)
            << ",\"params\":" << quote(enhanceParams.toString())
            << ",\"costMs\":" << record.costMs
            << ",\"meanBefore\":" << static_cast<int>(before)
            << ",\"meanAfter\":" << static_cast<int>(after)
            << ",\"history\":" << historyJson(record)
            << "}";
        return ok(oss.str(), "处理完成");
    });

    server.route("GET", "/api/samples", [&](const HttpRequest&) {
        std::ostringstream oss;
        oss << "[";
        const std::vector<std::string> samples = {"sample_gradient.bmp", "sample_noise.bmp",
                                                  "sample_rings.bmp"};
        for (std::size_t i = 0; i < samples.size(); ++i) {
            if (i > 0) {
                oss << ",";
            }
            oss << "{\"name\":" << quote(samples[i]) << ",\"url\":" << quote("/samples/" + samples[i]) << "}";
        }
        oss << "]";
        return ok(oss.str(), "示例图像列表");
    });

    /* ---------- 历史记录 ---------- */
    server.route("GET", "/api/history", [&](const HttpRequest& request) {
        const User* user = nullptr;
        HttpResponse denied;
        if (!authorize(request, context, &user, &denied)) {
            return denied;
        }
        HistoryQuery filter;
        filter.algorithm = request.param("algorithm");
        filter.status = request.param("status");
        filter.beginTime = request.param("begin");
        filter.endTime = request.param("end");
        std::vector<std::string> objects;
        for (const HistoryRecord& record : history.query(filter)) {
            objects.push_back(historyJson(record));
        }
        return ok(joinObjects(objects), "历史记录加载成功");
    });

    /* ---------- 任务调度 ---------- */
    server.route("GET", "/api/tasks", [&](const HttpRequest& request) {
        const User* user = nullptr;
        HttpResponse denied;
        if (!authorize(request, context, &user, &denied)) {
            return denied;
        }
        TaskQuery filter;
        filter.status = request.param("status");
        filter.type = request.param("type");
        std::vector<std::string> objects;
        for (const TaskSpec& item : task.query(filter)) {
            objects.push_back(taskJson(item));
        }
        return ok(joinObjects(objects), "任务列表加载成功");
    });

    server.route("GET", "/api/tasks/queue", [&](const HttpRequest& request) {
        const User* user = nullptr;
        HttpResponse denied;
        if (!authorize(request, context, &user, &denied)) {
            return denied;
        }
        std::vector<std::string> objects;
        for (const TaskSpec& item : task.scheduleQueue()) {
            objects.push_back(taskJson(item));
        }
        return ok(joinObjects(objects), "调度队列生成成功");
    });

    server.route("POST", "/api/tasks", [&](const HttpRequest& request) {
        const User* user = nullptr;
        HttpResponse denied;
        if (!authorize(request, context, &user, &denied)) {
            return denied;
        }
        if (!auth.hasPermission(*user, "task.manage")) {
            return fail("当前账号无任务管理权限", 403);
        }
        TaskSpec spec;
        spec.name = request.param("name");
        spec.type = request.param("type", "图像增强");
        spec.priority = request.intParam("priority", 5);
        spec.triggerMode = request.param("triggerMode", "定时");
        spec.scheduledAt = request.param("scheduledAt", storage::now());
        spec.intervalMinutes = request.intParam("intervalMinutes", 0);
        spec.dependsOn = request.param("dependsOn");
        spec.inputPath = request.param("inputPath");
        spec.paramSummary = request.param("params");
        std::string error;
        if (!task.submit(spec, &error)) {
            return fail(error);
        }
        auth.audit(user->username, "提交任务", spec.name, "127.0.0.1");
        return ok("null", "任务提交成功");
    });

    server.route("POST", "/api/tasks/run", [&](const HttpRequest& request) {
        const User* user = nullptr;
        HttpResponse denied;
        if (!authorize(request, context, &user, &denied)) {
            return denied;
        }
        std::string error;
        if (!task.run(request.param("id"), &error)) {
            return fail(error);
        }
        auth.audit(user->username, "执行任务", request.param("id"), "127.0.0.1");
        return ok("null", "任务执行完成");
    });

    server.route("POST", "/api/tasks/cancel", [&](const HttpRequest& request) {
        const User* user = nullptr;
        HttpResponse denied;
        if (!authorize(request, context, &user, &denied)) {
            return denied;
        }
        std::string error;
        if (!task.cancel(request.param("id"), &error)) {
            return fail(error);
        }
        auth.audit(user->username, "取消任务", request.param("id"), "127.0.0.1");
        return ok("null", "任务已取消");
    });

    /// 触发一次调度扫描，执行所有到点的待执行任务
    server.route("POST", "/api/tasks/tick", [&](const HttpRequest& request) {
        const User* user = nullptr;
        HttpResponse denied;
        if (!authorize(request, context, &user, &denied)) {
            return denied;
        }
        const int executed = task.runDue();
        std::ostringstream oss;
        oss << "{\"executed\":" << executed << "}";
        return ok(oss.str(), "调度扫描完成");
    });

    /* ---------- 告警 ---------- */
    server.route("GET", "/api/alarms", [&](const HttpRequest& request) {
        const User* user = nullptr;
        HttpResponse denied;
        if (!authorize(request, context, &user, &denied)) {
            return denied;
        }
        AlarmQuery filter;
        filter.type = request.param("type");
        filter.level = request.param("level");
        filter.module = request.param("module");
        filter.status = request.param("status");
        filter.onlyUnread = request.param("unread", "0") == "1";
        filter.beginTime = request.param("begin");
        filter.endTime = request.param("end");
        std::vector<std::string> objects;
        for (const AlarmRecord& record : alarm.query(filter)) {
            objects.push_back(alarmJson(record));
        }
        return ok(joinObjects(objects), "告警列表加载成功");
    });

    server.route("GET", "/api/alarm/statistics", [&](const HttpRequest& request) {
        const User* user = nullptr;
        HttpResponse denied;
        if (!authorize(request, context, &user, &denied)) {
            return denied;
        }
        const AlarmStatistics stats = alarm.statistics();
        std::ostringstream oss;
        oss << "{\"total\":" << stats.total << ",\"unread\":" << stats.unread
            << ",\"highestLevel\":" << quote(toString(stats.highestLevel))
            << ",\"latestTime\":" << quote(stats.latestTime)
            << ",\"resolved\":" << stats.resolved << ",\"open\":" << stats.open
            << ",\"resolutionRate\":" << stats.resolutionRate
            << ",\"averageResponseMinutes\":" << stats.averageResponseMinutes
            << ",\"mostActiveModule\":" << quote(stats.mostActiveModule)
            << ",\"byType\":{";
        bool first = true;
        for (const auto& entry : stats.byType) {
            oss << (first ? "" : ",") << quote(entry.first) << ":" << entry.second;
            first = false;
        }
        oss << "},\"byModule\":{";
        first = true;
        for (const auto& entry : stats.byModule) {
            oss << (first ? "" : ",") << quote(entry.first) << ":" << entry.second;
            first = false;
        }
        oss << "},\"byLevel\":{";
        first = true;
        for (const auto& entry : stats.byLevel) {
            oss << (first ? "" : ",") << quote(entry.first) << ":" << entry.second;
            first = false;
        }
        oss << "}}";
        return ok(oss.str(), "告警统计完成");
    });

    server.route("POST", "/api/alarms/read", [&](const HttpRequest& request) {
        const User* user = nullptr;
        HttpResponse denied;
        if (!authorize(request, context, &user, &denied)) {
            return denied;
        }
        if (!alarm.markRead(request.param("id"))) {
            return fail("告警不存在");
        }
        return ok("null", "已标记为已读");
    });

    server.route("POST", "/api/alarms/close", [&](const HttpRequest& request) {
        const User* user = nullptr;
        HttpResponse denied;
        if (!authorize(request, context, &user, &denied)) {
            return denied;
        }
        if (!alarm.close(request.param("id"), user->displayName, request.param("solution"))) {
            return fail("告警不存在");
        }
        auth.audit(user->username, "处理告警", request.param("id"), "127.0.0.1");
        return ok("null", "告警已关闭");
    });

    server.route("GET", "/api/alarm/rules", [&](const HttpRequest& request) {
        const User* user = nullptr;
        HttpResponse denied;
        if (!authorize(request, context, &user, &denied)) {
            return denied;
        }
        std::vector<std::string> objects;
        for (const AlarmRule& rule : alarm.rules()) {
            std::ostringstream oss;
            oss << "{\"id\":" << quote(rule.id) << ",\"type\":" << quote(rule.type)
                << ",\"level\":" << quote(toString(rule.level)) << ",\"threshold\":" << rule.threshold
                << ",\"notifyChannel\":" << quote(rule.notifyChannel)
                << ",\"receivers\":" << quote(rule.receivers)
                << ",\"silenceMinutes\":" << rule.silenceMinutes
                << ",\"enabled\":" << boolText(rule.enabled)
                << ",\"updatedAt\":" << quote(rule.updatedAt) << "}";
            objects.push_back(oss.str());
        }
        return ok(joinObjects(objects), "告警规则加载成功");
    });

    server.route("POST", "/api/alarm/rules", [&](const HttpRequest& request) {
        const User* user = nullptr;
        HttpResponse denied;
        if (!authorize(request, context, &user, &denied)) {
            return denied;
        }
        if (!auth.hasPermission(*user, "task.manage")) {
            return fail("当前账号无配置权限", 403);
        }
        AlarmRule rule;
        rule.id = request.param("id");
        rule.type = request.param("type");
        rule.level = parseLevel(request.param("level", "警告"));
        rule.threshold = std::atof(request.param("threshold", "80").c_str());
        rule.notifyChannel = request.param("notifyChannel", "站内");
        rule.receivers = request.param("receivers");
        rule.silenceMinutes = request.intParam("silenceMinutes", 5);
        rule.enabled = request.param("enabled", "1") == "1";
        std::string error;
        if (!alarm.upsertRule(rule, &error)) {
            return fail(error);
        }
        auth.audit(user->username, "保存告警规则", rule.type, "127.0.0.1");
        return ok("null", "告警规则保存成功");
    });

    server.route("POST", "/api/alarm/rules/delete", [&](const HttpRequest& request) {
        const User* user = nullptr;
        HttpResponse denied;
        if (!authorize(request, context, &user, &denied)) {
            return denied;
        }
        if (!alarm.removeRule(request.param("id"))) {
            return fail("规则不存在");
        }
        auth.audit(user->username, "删除告警规则", request.param("id"), "127.0.0.1");
        return ok("null", "规则已删除");
    });

    server.route("GET", "/api/alarm/subscription", [&](const HttpRequest& request) {
        const User* user = nullptr;
        HttpResponse denied;
        if (!authorize(request, context, &user, &denied)) {
            return denied;
        }
        return ok(alarm.exportSubscription(user->username), "订阅配置加载成功");
    });

    server.route("POST", "/api/alarm/subscription", [&](const HttpRequest& request) {
        const User* user = nullptr;
        HttpResponse denied;
        if (!authorize(request, context, &user, &denied)) {
            return denied;
        }
        AlarmSubscription subscription;
        subscription.userId = user->username;
        for (const std::string& type : storage::split(request.param("types"), ',')) {
            if (!storage::trim(type).empty()) {
                subscription.types.push_back(storage::trim(type));
            }
        }
        subscription.timeWindow = request.param("timeWindow", "00:00-23:59");
        subscription.channel = request.param("channel", "站内");
        subscription.active = request.param("active", "1") == "1";
        if (!alarm.updateSubscription(subscription)) {
            return fail("订阅保存失败");
        }
        auth.audit(user->username, "更新告警订阅", subscription.timeWindow, "127.0.0.1");
        return ok("null", "订阅已更新");
    });

    /* ---------- 参数配置 ---------- */
    server.route("GET", "/api/params", [&](const HttpRequest& request) {
        const User* user = nullptr;
        HttpResponse denied;
        if (!authorize(request, context, &user, &denied)) {
            return denied;
        }
        std::vector<std::string> objects;
        for (const ParamItem& item : params.all()) {
            objects.push_back(paramJson(item));
        }
        std::string historyText;
        for (const std::string& line : params.history()) {
            historyText += (historyText.empty() ? "" : "|") + line;
        }
        return ok("{\"items\":" + joinObjects(objects) + ",\"history\":" + quote(historyText) + "}",
                  "参数配置加载成功");
    });

    server.route("POST", "/api/params", [&](const HttpRequest& request) {
        const User* user = nullptr;
        HttpResponse denied;
        if (!authorize(request, context, &user, &denied)) {
            return denied;
        }
        if (!auth.hasPermission(*user, "task.manage")) {
            return fail("当前账号无配置权限", 403);
        }
        std::map<std::string, std::string> values;
        for (const auto& entry : request.params) {
            if (entry.first.rfind("p.", 0) == 0) {
                values[entry.first.substr(2)] = entry.second;
            }
        }
        std::string error;
        if (!params.update(values, user->username, &error)) {
            return fail(error);
        }
        auth.audit(user->username, "修改参数", std::to_string(values.size()) + " 项", "127.0.0.1");
        return ok("null", "参数已保存");
    });

    /* ---------- 知识库 ---------- */
    server.route("GET", "/api/knowledge", [&](const HttpRequest& request) {
        const User* user = nullptr;
        HttpResponse denied;
        if (!authorize(request, context, &user, &denied)) {
            return denied;
        }
        std::vector<std::string> objects;
        for (const KnowledgeHit& hit : knowledge.search(request.param("q"))) {
            objects.push_back(docJson(hit.doc));
        }
        return ok(joinObjects(objects), "知识库检索完成");
    });

    server.route("POST", "/api/knowledge", [&](const HttpRequest& request) {
        const User* user = nullptr;
        HttpResponse denied;
        if (!authorize(request, context, &user, &denied)) {
            return denied;
        }
        KnowledgeDoc doc;
        doc.id = request.param("id");
        doc.title = request.param("title");
        doc.category = request.param("category", "技术文档");
        doc.content = request.param("content");
        std::string error;
        if (!knowledge.save(doc, user->displayName, &error)) {
            return fail(error);
        }
        auth.audit(user->username, "保存知识库文档", doc.title, "127.0.0.1");
        return ok("null", "文档已保存");
    });

    /* ---------- 报告 ---------- */
    server.route("GET", "/api/reports", [&](const HttpRequest& request) {
        const User* user = nullptr;
        HttpResponse denied;
        if (!authorize(request, context, &user, &denied)) {
            return denied;
        }
        std::vector<std::string> objects;
        for (const ReportResult& result : report.list()) {
            objects.push_back(reportJson(result));
        }
        return ok(joinObjects(objects), "报告列表加载成功");
    });

    server.route("POST", "/api/reports", [&](const HttpRequest& request) {
        const User* user = nullptr;
        HttpResponse denied;
        if (!authorize(request, context, &user, &denied)) {
            return denied;
        }
        if (!auth.hasPermission(*user, "report.generate")) {
            return fail("当前账号无报告生成权限", 403);
        }
        ReportRequest reportRequest;
        reportRequest.title = request.param("title");
        reportRequest.type = request.param("type", "日报");
        reportRequest.beginTime = request.param("begin");
        reportRequest.endTime = request.param("end");
        reportRequest.operatorName = user->displayName;
        reportRequest.format = request.param("format", "html");
        const ReportResult result = report.generate(reportRequest);
        auth.audit(user->username, "生成报告", result.fileName, "127.0.0.1");
        return ok(reportJson(result), "报告生成成功");
    });

    server.route("GET", "/api/reports/content", [&](const HttpRequest& request) {
        const User* user = nullptr;
        HttpResponse denied;
        if (!authorize(request, context, &user, &denied)) {
            return denied;
        }
        const std::string content = report.contentOf(request.param("id"));
        if (content.empty()) {
            return fail("报告不存在");
        }
        return HttpResponse::text(content, "text/html; charset=utf-8");
    });

    /* ---------- 用户与日志 ---------- */
    server.route("GET", "/api/users", [&](const HttpRequest& request) {
        const User* user = nullptr;
        HttpResponse denied;
        if (!authorize(request, context, &user, &denied)) {
            return denied;
        }
        std::vector<std::string> objects;
        for (const User& item : auth.users()) {
            objects.push_back(userJson(item));
        }
        return ok(joinObjects(objects), "用户列表加载成功");
    });

    server.route("POST", "/api/users", [&](const HttpRequest& request) {
        const User* user = nullptr;
        HttpResponse denied;
        if (!authorize(request, context, &user, &denied)) {
            return denied;
        }
        if (user->role != "admin") {
            return fail("仅管理员可创建用户", 403);
        }
        User created;
        created.username = request.param("username");
        created.displayName = request.param("displayName", created.username);
        created.role = request.param("role", "viewer");
        std::string error;
        if (!auth.createUser(created, request.param("password"), &error)) {
            return fail(error);
        }
        auth.audit(user->username, "创建用户", created.username, "127.0.0.1");
        return ok("null", "用户创建成功");
    });

    server.route("GET", "/api/logs", [&](const HttpRequest& request) {
        const User* user = nullptr;
        HttpResponse denied;
        if (!authorize(request, context, &user, &denied)) {
            return denied;
        }
        AuditQuery filter;
        filter.username = request.param("username");
        filter.action = request.param("action");
        filter.beginTime = request.param("begin");
        filter.endTime = request.param("end");
        filter.limit = request.intParam("limit", 100);
        std::vector<std::string> objects;
        for (const AuditEntry& entry : auth.auditLog(filter)) {
            std::ostringstream oss;
            oss << "{\"id\":" << quote(entry.id) << ",\"username\":" << quote(entry.username)
                << ",\"action\":" << quote(entry.action) << ",\"detail\":" << quote(entry.detail)
                << ",\"ip\":" << quote(entry.ip) << ",\"createdAt\":" << quote(entry.createdAt) << "}";
            objects.push_back(oss.str());
        }
        return ok(joinObjects(objects), "操作日志加载成功");
    });
}

}  // namespace dip
