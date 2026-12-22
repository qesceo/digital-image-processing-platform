#include "dip/report.h"

#include <algorithm>
#include <sstream>

#include "dip/alarm.h"
#include "dip/history.h"
#include "dip/storage.h"

namespace dip {
namespace {

const char kSeparator = '\t';

std::string htmlEscape(const std::string& text) {
    std::string result;
    result.reserve(text.size());
    for (const char ch : text) {
        switch (ch) {
            case '<':
                result += "&lt;";
                break;
            case '>':
                result += "&gt;";
                break;
            case '&':
                result += "&amp;";
                break;
            case '"':
                result += "&quot;";
                break;
            default:
                result.push_back(ch);
                break;
        }
    }
    return result;
}

}  // namespace

ReportService::ReportService(std::string reportDir, AlarmService& alarm, HistoryService& history)
    : reportDir_(std::move(reportDir)), alarm_(alarm), history_(history) {
    storage::ensureDirectory(reportDir_);
}

void ReportService::load() {
    reports_.clear();
    for (const std::string& line : storage::readLines(reportDir_ + "/reports.tsv")) {
        const std::vector<std::string> f = storage::split(line, kSeparator);
        if (f.size() < 7) {
            continue;
        }
        ReportResult result;
        result.id = f[0];
        result.title = f[1];
        result.type = f[2];
        result.fileName = f[3];
        result.path = f[4];
        result.createdAt = f[5];
        result.summary = f[6];
        reports_.push_back(result);
    }
}

void ReportService::persist() const {
    std::vector<std::string> lines;
    lines.reserve(reports_.size());
    for (const ReportResult& result : reports_) {
        lines.push_back(storage::join({result.id, storage::sanitize(result.title), result.type, result.fileName,
                                       result.path, result.createdAt, storage::sanitize(result.summary)},
                                      kSeparator));
    }
    storage::writeLines(reportDir_ + "/reports.tsv", lines);
}

ReportResult ReportService::generate(const ReportRequest& request) {
    const AlarmStatistics stats = alarm_.statistics();
    const std::vector<std::pair<std::string, int>> usage = history_.algorithmUsage();
    const std::vector<HistoryRecord> latest = history_.latest(10);

    ReportResult result;
    result.id = storage::nextId("RPT");
    result.title = request.title.empty() ? ("图像处理平台运行" + request.type) : request.title;
    result.type = request.type;
    result.createdAt = storage::now();
    result.fileName = "report_" + result.id + (request.format == "markdown" ? ".md" : ".html");
    result.path = reportDir_ + "/" + result.fileName;

    std::ostringstream body;
    if (request.format == "markdown") {
        body << "# " << result.title << "\n\n";
        body << "- 报告类型：" << request.type << "\n";
        body << "- 统计区间：" << (request.beginTime.empty() ? "全部" : request.beginTime) << " ~ "
             << (request.endTime.empty() ? "当前" : request.endTime) << "\n";
        body << "- 生成人：" << (request.operatorName.empty() ? "system" : request.operatorName) << "\n\n";
        body << "## 告警概览\n\n";
        body << "- 告警总数：" << stats.total << "\n- 未读告警：" << stats.unread << "\n";
        body << "- 最高级别：" << toString(stats.highestLevel) << "\n";
        body << "- 已解决：" << stats.resolved << "，待处理：" << stats.open << "\n";
        body << "- 解决率：" << stats.resolutionRate << "%\n";
        body << "- 平均响应时长：" << stats.averageResponseMinutes << " 分钟\n";
        body << "- 最活跃模块：" << (stats.mostActiveModule.empty() ? "无" : stats.mostActiveModule) << "\n\n";
        body << "## 模块告警分布\n\n";
        for (const auto& entry : stats.byModule) {
            body << "- " << entry.first << "：" << entry.second << " 条\n";
        }
        body << "\n## 算法调用统计\n\n";
        for (const auto& entry : usage) {
            body << "- " << entry.first << "：" << entry.second << " 次\n";
        }
        body << "\n## 最近处理记录\n\n";
        for (const HistoryRecord& record : latest) {
            body << "- " << record.createdAt << " " << record.algorithm << " " << record.imageName << " -> "
                 << record.outputName << "（" << record.status << "）\n";
        }
    } else {
        body << "<!DOCTYPE html><html lang=\"zh-CN\"><head><meta charset=\"utf-8\">"
             << "<title>" << htmlEscape(result.title) << "</title>"
             << "<style>body{font-family:'Microsoft YaHei',Arial,sans-serif;background:#f5f7fb;color:#1f2d3d;"
                "margin:0;padding:32px}h1{font-size:22px}table{border-collapse:collapse;width:100%;background:#fff}"
                "th,td{border:1px solid #dfe6ef;padding:8px 12px;font-size:13px;text-align:left}"
                "th{background:#eef3fb}.card{background:#fff;border:1px solid #dfe6ef;border-radius:8px;"
                "padding:16px 20px;margin-bottom:18px}h2{font-size:16px;margin:0 0 12px}</style></head><body>";
        body << "<h1>" << htmlEscape(result.title) << "</h1>";
        body << "<div class=\"card\"><h2>报告信息</h2><table>"
             << "<tr><th>报告类型</th><td>" << htmlEscape(request.type) << "</td></tr>"
             << "<tr><th>统计区间</th><td>"
             << htmlEscape(request.beginTime.empty() ? "全部" : request.beginTime) << " ~ "
             << htmlEscape(request.endTime.empty() ? "当前" : request.endTime) << "</td></tr>"
             << "<tr><th>生成人</th><td>" << htmlEscape(request.operatorName.empty() ? "system" : request.operatorName)
             << "</td></tr><tr><th>生成时间</th><td>" << result.createdAt << "</td></tr></table></div>";

        body << "<div class=\"card\"><h2>告警概览</h2><table>"
             << "<tr><th>告警总数</th><td>" << stats.total << "</td></tr>"
             << "<tr><th>未读告警</th><td>" << stats.unread << "</td></tr>"
             << "<tr><th>最高级别</th><td>" << toString(stats.highestLevel) << "</td></tr>"
             << "<tr><th>已解决 / 待处理</th><td>" << stats.resolved << " / " << stats.open << "</td></tr>"
             << "<tr><th>解决率</th><td>" << stats.resolutionRate << "%</td></tr>"
             << "<tr><th>平均响应时长</th><td>" << stats.averageResponseMinutes << " 分钟</td></tr>"
             << "<tr><th>最活跃模块</th><td>" << htmlEscape(stats.mostActiveModule.empty() ? "无" : stats.mostActiveModule)
             << "</td></tr></table></div>";

        body << "<div class=\"card\"><h2>模块告警分布</h2><table><tr><th>模块</th><th>告警数</th></tr>";
        for (const auto& entry : stats.byModule) {
            body << "<tr><td>" << htmlEscape(entry.first) << "</td><td>" << entry.second << "</td></tr>";
        }
        body << "</table></div>";

        body << "<div class=\"card\"><h2>算法调用统计</h2><table><tr><th>算法</th><th>调用次数</th></tr>";
        for (const auto& entry : usage) {
            body << "<tr><td>" << htmlEscape(entry.first) << "</td><td>" << entry.second << "</td></tr>";
        }
        body << "</table></div>";

        body << "<div class=\"card\"><h2>最近处理记录</h2><table>"
             << "<tr><th>时间</th><th>算法</th><th>输入</th><th>输出</th><th>状态</th></tr>";
        for (const HistoryRecord& record : latest) {
            body << "<tr><td>" << record.createdAt << "</td><td>" << htmlEscape(record.algorithm) << "</td><td>"
                 << htmlEscape(record.imageName) << "</td><td>" << htmlEscape(record.outputName) << "</td><td>"
                 << htmlEscape(record.status) << "</td></tr>";
        }
        body << "</table></div></body></html>";
    }

    storage::writeFile(result.path, body.str());
    result.summary = "告警 " + std::to_string(stats.total) + " 条，解决率 " + std::to_string(stats.resolutionRate) + "%";
    reports_.push_back(result);
    persist();
    return result;
}

std::vector<ReportResult> ReportService::list() const {
    std::vector<ReportResult> result = reports_;
    std::sort(result.begin(), result.end(), [](const ReportResult& a, const ReportResult& b) {
        return a.createdAt > b.createdAt;
    });
    return result;
}

std::string ReportService::contentOf(const std::string& id) const {
    for (const ReportResult& result : reports_) {
        if (result.id == id) {
            return storage::readFile(result.path);
        }
    }
    return std::string();
}

}  // namespace dip
