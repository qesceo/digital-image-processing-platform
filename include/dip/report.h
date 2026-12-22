#pragma once

#include <string>
#include <vector>

namespace dip {

class AlarmService;
class HistoryService;

/// 报告生成请求
struct ReportRequest {
    std::string title;
    std::string type = "日报";       ///< 日报 / 周报 / 自定义
    std::string beginTime;
    std::string endTime;
    std::string operatorName;
    std::string format = "html";    ///< html / markdown
};

/// 报告记录
struct ReportResult {
    std::string id;
    std::string title;
    std::string type;
    std::string fileName;
    std::string path;
    std::string createdAt;
    std::string summary;
};

/// 报告服务：汇总告警与处理数据，输出结构化报告
class ReportService {
public:
    ReportService(std::string reportDir, AlarmService& alarm, HistoryService& history);

    void load();

    ReportResult generate(const ReportRequest& request);
    std::vector<ReportResult> list() const;
    /// 读取报告正文，未找到返回空串
    std::string contentOf(const std::string& id) const;

private:
    std::string reportDir_;
    AlarmService& alarm_;
    HistoryService& history_;
    std::vector<ReportResult> reports_;

    void persist() const;
};

}  // namespace dip
