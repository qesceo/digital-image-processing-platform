#pragma once

#include <map>
#include <string>
#include <vector>

namespace dip {

/// 参数配置项：支持版本管理与回滚
struct ParamItem {
    std::string key;
    std::string value;
    std::string group;      ///< 分组：增强参数 / 系统参数 / 告警参数
    std::string description;
    int version = 1;
    std::string updatedAt;
    std::string updatedBy;
};

class ParamService {
public:
    explicit ParamService(std::string dataDir);

    /// 加载配置；首次运行写入默认值
    void load();

    std::vector<ParamItem> all() const;
    std::map<std::string, std::string> snapshot() const;
    std::string valueOf(const std::string& key, const std::string& fallback = std::string()) const;

    /// 批量更新，失败的键在 error 中说明
    bool update(const std::map<std::string, std::string>& values, const std::string& operatorName,
                std::string* error);

    /// 版本历史（旧值快照）
    std::vector<std::string> history() const { return history_; }

private:
    std::string dataDir_;
    std::vector<ParamItem> items_;
    std::vector<std::string> history_;

    void persist() const;
    void persistHistory() const;
    void seedDefaults();
};

}  // namespace dip
