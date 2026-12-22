#pragma once

#include <string>
#include <utility>
#include <vector>

namespace dip {

/// 图像处理历史记录，对应"历史记录"模块
struct HistoryRecord {
    std::string id;
    std::string operatorName;
    std::string imageName;
    std::string outputName;
    std::string algorithm;
    std::string paramSummary;
    std::string status;      ///< 成功 / 失败
    std::string message;
    long long costMs = 0;    ///< 处理耗时，单位毫秒
    std::string createdAt;
};

/// 历史记录查询条件
struct HistoryQuery {
    std::string operatorName;
    std::string algorithm;
    std::string status;
    std::string beginTime;
    std::string endTime;
};

class HistoryService {
public:
    explicit HistoryService(std::string dataDir);

    void load();

    /// 追加一条记录，返回记录 ID
    std::string add(HistoryRecord record);

    std::vector<HistoryRecord> query(const HistoryQuery& filter) const;
    std::vector<HistoryRecord> latest(int count) const;

    /// 按算法维度统计调用次数，用于报表
    std::vector<std::pair<std::string, int>> algorithmUsage() const;

private:
    std::string dataDir_;
    std::vector<HistoryRecord> records_;
    void persist() const;
};

}  // namespace dip
