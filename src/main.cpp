#include <cmath>
#include <cstdlib>
#include <iostream>
#include <string>

#include "dip/alarm.h"
#include "dip/api.h"
#include "dip/auth.h"
#include "dip/history.h"
#include "dip/http_server.h"
#include "dip/image.h"
#include "dip/image_io.h"
#include "dip/knowledge.h"
#include "dip/params.h"
#include "dip/report.h"
#include "dip/storage.h"
#include "dip/task.h"

namespace {

/// 生成示例图像：低光照渐变图、加噪棋盘图、同心圆图，用于功能演示
void generateSamples(const std::string& sampleDir) {
    dip::storage::ensureDirectory(sampleDir);

    dip::Image gradient(320, 240, dip::ChannelMode::RGB);
    for (int y = 0; y < gradient.height(); ++y) {
        for (int x = 0; x < gradient.width(); ++x) {
            const double t = static_cast<double>(x) / static_cast<double>(gradient.width() - 1);
            const int value = static_cast<int>(30.0 + 120.0 * t);
            gradient.at(x, y, 0) = static_cast<std::uint8_t>(value);
            gradient.at(x, y, 1) = static_cast<std::uint8_t>(value * 0.85);
            gradient.at(x, y, 2) = static_cast<std::uint8_t>(value * 0.7);
        }
    }
    dip::ImageIO::save(gradient, sampleDir + "/sample_gradient.bmp");

    dip::Image noise(320, 240, dip::ChannelMode::Gray);
    for (int y = 0; y < noise.height(); ++y) {
        for (int x = 0; x < noise.width(); ++x) {
            const int base = ((x / 20) + (y / 20)) % 2 == 0 ? 190 : 70;
            const int jitter = (std::rand() % 41) - 20;
            noise.at(x, y) = dip::clampToByte(base + jitter);
        }
    }
    dip::ImageIO::save(noise, sampleDir + "/sample_noise.bmp");

    dip::Image rings(320, 240, dip::ChannelMode::Gray);
    const double centerX = 160.0;
    const double centerY = 120.0;
    for (int y = 0; y < rings.height(); ++y) {
        for (int x = 0; x < rings.width(); ++x) {
            const double dx = x - centerX;
            const double dy = y - centerY;
            const double distance = std::sqrt(dx * dx + dy * dy);
            const int value = static_cast<int>(128.0 + 100.0 * std::sin(distance / 8.0));
            rings.at(x, y) = dip::clampToByte(value);
        }
    }
    dip::ImageIO::save(rings, sampleDir + "/sample_rings.bmp");
}

/// 首次运行时写入默认告警规则
void seedAlarmRules(dip::AlarmService& alarm) {
    if (!alarm.rules().empty()) {
        return;
    }
    std::string error;
    dip::AlarmRule gpu;
    gpu.type = "GPU 不足";
    gpu.level = dip::AlarmLevel::Error;
    gpu.threshold = 80;
    gpu.notifyChannel = "邮件";
    gpu.receivers = "admin";
    gpu.silenceMinutes = 10;
    alarm.upsertRule(gpu, &error);

    dip::AlarmRule memory;
    memory.type = "资源不足";
    memory.level = dip::AlarmLevel::Warn;
    memory.threshold = 70;
    memory.notifyChannel = "站内";
    memory.receivers = "admin";
    memory.silenceMinutes = 5;
    alarm.upsertRule(memory, &error);

    dip::AlarmRule timeout;
    timeout.type = "处理超时";
    timeout.level = dip::AlarmLevel::Critical;
    timeout.threshold = 120;
    timeout.notifyChannel = "短信";
    timeout.receivers = "admin";
    timeout.silenceMinutes = 15;
    alarm.upsertRule(timeout, &error);

    dip::AlarmRule taskFail;
    taskFail.type = "任务执行失败";
    taskFail.level = dip::AlarmLevel::Error;
    taskFail.threshold = 0;
    taskFail.notifyChannel = "站内";
    taskFail.receivers = "admin";
    taskFail.silenceMinutes = 0;
    alarm.upsertRule(taskFail, &error);

    dip::AlarmRule processFail;
    processFail.type = "图像处理异常";
    processFail.level = dip::AlarmLevel::Warn;
    processFail.threshold = 0;
    processFail.notifyChannel = "站内";
    processFail.receivers = "admin";
    processFail.silenceMinutes = 0;
    alarm.upsertRule(processFail, &error);
}

}  // namespace

int main(int argc, char** argv) {
    int port = 8080;
    std::string dataDir = "data";
    std::string webDir = "web";

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--port" && i + 1 < argc) {
            port = std::atoi(argv[++i]);
        } else if (arg == "--data" && i + 1 < argc) {
            dataDir = argv[++i];
        } else if (arg == "--web" && i + 1 < argc) {
            webDir = argv[++i];
        } else if (arg == "--help") {
            std::cout << "用法：dip_platform [--port 8080] [--data data] [--web web]" << std::endl;
            return 0;
        }
    }

    const std::string sampleDir = dataDir + "/samples";
    const std::string outputDir = dataDir + "/output";
    const std::string reportDir = dataDir + "/reports";
    dip::storage::ensureDirectory(sampleDir);
    dip::storage::ensureDirectory(outputDir);
    dip::storage::ensureDirectory(reportDir);

    dip::AlarmService alarm(dataDir);
    alarm.load();
    dip::AuthService auth(dataDir);
    auth.load();
    auth.ensureDefaultAdmin();
    dip::HistoryService history(dataDir);
    history.load();
    dip::ParamService params(dataDir);
    params.load();
    dip::KnowledgeService knowledge(dataDir);
    knowledge.load();
    knowledge.seedIfEmpty();
    dip::TaskService task(dataDir, alarm, history, outputDir);
    task.load();
    dip::ReportService report(reportDir, alarm, history);
    report.load();

    generateSamples(sampleDir);
    seedAlarmRules(alarm);

    dip::PlatformContext context;
    context.alarm = &alarm;
    context.auth = &auth;
    context.task = &task;
    context.history = &history;
    context.params = &params;
    context.knowledge = &knowledge;
    context.report = &report;
    context.sampleDir = sampleDir;
    context.outputDir = outputDir;

    dip::HttpServer server("0.0.0.0", port);
    dip::registerRoutes(server, context);
    server.serveStatic("/samples", sampleDir);
    server.serveStatic("/output", outputDir);
    server.serveStatic("/", webDir);

    std::cout << "默认管理员账号 admin / admin123" << std::endl;
    if (!server.listenAndServe()) {
        std::cerr << "服务启动失败" << std::endl;
        return 1;
    }
    return 0;
}
