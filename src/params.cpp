#include "dip/params.h"

#include <algorithm>

#include "dip/storage.h"

namespace dip {
namespace {

const char kSeparator = '\t';
const std::size_t kHistoryLimit = 200;

}  // namespace

ParamService::ParamService(std::string dataDir) : dataDir_(std::move(dataDir)) {
    storage::ensureDirectory(dataDir_);
}

void ParamService::seedDefaults() {
    items_ = {
        {"enhance.defaultGamma", "1.0", "增强参数", "默认伽马值", 1, storage::now(), "system"},
        {"enhance.defaultContrast", "1.0", "增强参数", "默认对比度系数", 1, storage::now(), "system"},
        {"enhance.defaultBrightness", "0", "增强参数", "默认亮度增益", 1, storage::now(), "system"},
        {"enhance.sharpenRadius", "2", "增强参数", "锐化半径", 1, storage::now(), "system"},
        {"batch.maxConcurrency", "4", "系统参数", "批量处理最大并发数", 1, storage::now(), "system"},
        {"task.scanIntervalSeconds", "30", "系统参数", "调度扫描间隔", 1, storage::now(), "system"},
        {"alarm.usageThreshold", "85", "告警参数", "资源使用率告警阈值", 1, storage::now(), "system"},
        {"alarm.timeoutSeconds", "120", "告警参数", "处理超时告警阈值", 1, storage::now(), "system"},
        {"report.template", "standard", "系统参数", "报告模板标识", 1, storage::now(), "system"}};
}

void ParamService::load() {
    items_.clear();
    history_.clear();
    for (const std::string& line : storage::readLines(dataDir_ + "/params.tsv")) {
        const std::vector<std::string> f = storage::split(line, kSeparator);
        if (f.size() < 7) {
            continue;
        }
        ParamItem item;
        item.key = f[0];
        item.value = f[1];
        item.group = f[2];
        item.description = f[3];
        item.version = std::stoi(f[4]);
        item.updatedAt = f[5];
        item.updatedBy = f[6];
        items_.push_back(item);
    }
    for (const std::string& line : storage::readLines(dataDir_ + "/params_history.tsv")) {
        history_.push_back(line);
    }
    if (items_.empty()) {
        seedDefaults();
        persist();
    }
}

void ParamService::persist() const {
    std::vector<std::string> lines;
    lines.reserve(items_.size());
    for (const ParamItem& item : items_) {
        lines.push_back(storage::join({item.key, item.value, item.group, item.description,
                                       std::to_string(item.version), item.updatedAt, item.updatedBy},
                                      kSeparator));
    }
    storage::writeLines(dataDir_ + "/params.tsv", lines);
}

void ParamService::persistHistory() const {
    storage::writeLines(dataDir_ + "/params_history.tsv", history_);
}

std::vector<ParamItem> ParamService::all() const {
    return items_;
}

std::map<std::string, std::string> ParamService::snapshot() const {
    std::map<std::string, std::string> result;
    for (const ParamItem& item : items_) {
        result[item.key] = item.value;
    }
    return result;
}

std::string ParamService::valueOf(const std::string& key, const std::string& fallback) const {
    for (const ParamItem& item : items_) {
        if (item.key == key) {
            return item.value;
        }
    }
    return fallback;
}

bool ParamService::update(const std::map<std::string, std::string>& values, const std::string& operatorName,
                          std::string* error) {
    if (values.empty()) {
        if (error != nullptr) {
            *error = "没有需要更新的参数";
        }
        return false;
    }
    // 先校验键是否存在，避免部分写入
    for (const auto& entry : values) {
        const bool found = std::any_of(items_.begin(), items_.end(),
                                       [&entry](const ParamItem& item) { return item.key == entry.first; });
        if (!found) {
            if (error != nullptr) {
                *error = "未知参数键：" + entry.first;
            }
            return false;
        }
        if (storage::trim(entry.second).empty()) {
            if (error != nullptr) {
                *error = "参数值不能为空：" + entry.first;
            }
            return false;
        }
    }
    std::string change;
    for (ParamItem& item : items_) {
        const auto it = values.find(item.key);
        if (it == values.end() || it->second == item.value) {
            continue;
        }
        change += item.key + ":" + item.value + "->" + it->second + " ";
        item.value = it->second;
        ++item.version;
        item.updatedAt = storage::now();
        item.updatedBy = operatorName.empty() ? "admin" : operatorName;
    }
    if (!change.empty()) {
        history_.push_back(storage::now() + " " + (operatorName.empty() ? "admin" : operatorName) + " " + change);
        if (history_.size() > kHistoryLimit) {
            history_.erase(history_.begin());
        }
        persist();
        persistHistory();
    }
    return true;
}

}  // namespace dip
