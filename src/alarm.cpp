#include "dip/alarm.h"

#include <algorithm>
#include <cmath>
#include <sstream>

#include "dip/storage.h"

namespace dip {
namespace {

const char kSeparator = '\t';

std::string joinFields(const std::vector<std::string>& fields) {
    return storage::join(fields, kSeparator);
}

std::vector<std::string> splitFields(const std::string& line) {
    return storage::split(line, kSeparator);
}

}  // namespace

std::string toString(AlarmLevel level) {
    switch (level) {
        case AlarmLevel::Info:
            return "信息";
        case AlarmLevel::Warn:
            return "警告";
        case AlarmLevel::Error:
            return "错误";
        case AlarmLevel::Critical:
            return "紧急";
    }
    return "警告";
}

AlarmLevel parseLevel(const std::string& text) {
    if (text == "信息" || text == "info" || text == "Info") {
        return AlarmLevel::Info;
    }
    if (text == "错误" || text == "error" || text == "Error") {
        return AlarmLevel::Error;
    }
    if (text == "紧急" || text == "critical" || text == "Critical") {
        return AlarmLevel::Critical;
    }
    return AlarmLevel::Warn;
}

AlarmService::AlarmService(std::string dataDir) : dataDir_(std::move(dataDir)) {
    storage::ensureDirectory(dataDir_);
}

void AlarmService::load() {
    rules_.clear();
    records_.clear();
    subscriptions_.clear();

    for (const std::string& line : storage::readLines(dataDir_ + "/alarm_rules.tsv")) {
        const std::vector<std::string> f = splitFields(line);
        if (f.size() < 9) {
            continue;
        }
        AlarmRule rule;
        rule.id = f[0];
        rule.type = f[1];
        rule.level = parseLevel(f[2]);
        rule.threshold = std::stod(f[3]);
        rule.notifyChannel = f[4];
        rule.receivers = f[5];
        rule.silenceMinutes = std::stoi(f[6]);
        rule.enabled = f[7] == "1";
        rule.updatedAt = f[8];
        rules_.push_back(rule);
    }

    for (const std::string& line : storage::readLines(dataDir_ + "/alarm_records.tsv")) {
        const std::vector<std::string> f = splitFields(line);
        if (f.size() < 10) {
            continue;
        }
        AlarmRecord record;
        record.id = f[0];
        record.type = f[1];
        record.level = parseLevel(f[2]);
        record.module = f[3];
        record.message = f[4];
        record.createdAt = f[5];
        record.read = f[6] == "1";
        record.status = f[7];
        record.handler = f[8];
        record.handledAt = f[9];
        records_.push_back(record);
    }

    for (const std::string& line : storage::readLines(dataDir_ + "/alarm_subscriptions.tsv")) {
        const std::vector<std::string> f = splitFields(line);
        if (f.size() < 6) {
            continue;
        }
        AlarmSubscription sub;
        sub.userId = f[0];
        for (const std::string& type : storage::split(f[1], ',')) {
            if (!type.empty()) {
                sub.types.push_back(type);
            }
        }
        sub.timeWindow = f[2];
        sub.channel = f[3];
        sub.active = f[4] == "1";
        sub.updatedAt = f[5];
        subscriptions_.push_back(sub);
    }
}

void AlarmService::persistRules() const {
    std::vector<std::string> lines;
    lines.reserve(rules_.size());
    for (const AlarmRule& rule : rules_) {
        lines.push_back(joinFields({rule.id, rule.type, toString(rule.level), std::to_string(rule.threshold),
                                    rule.notifyChannel, rule.receivers, std::to_string(rule.silenceMinutes),
                                    rule.enabled ? "1" : "0", rule.updatedAt}));
    }
    storage::writeLines(dataDir_ + "/alarm_rules.tsv", lines);
}

void AlarmService::persistRecords() const {
    std::vector<std::string> lines;
    lines.reserve(records_.size());
    for (const AlarmRecord& record : records_) {
        lines.push_back(joinFields({record.id, record.type, toString(record.level), record.module,
                                    storage::sanitize(record.message), record.createdAt, record.read ? "1" : "0",
                                    record.status, record.handler, record.handledAt}));
    }
    storage::writeLines(dataDir_ + "/alarm_records.tsv", lines);
}

void AlarmService::persistSubscriptions() const {
    std::vector<std::string> lines;
    lines.reserve(subscriptions_.size());
    for (const AlarmSubscription& sub : subscriptions_) {
        lines.push_back(joinFields({sub.userId, storage::join(sub.types, ','), sub.timeWindow, sub.channel,
                                    sub.active ? "1" : "0", sub.updatedAt}));
    }
    storage::writeLines(dataDir_ + "/alarm_subscriptions.tsv", lines);
}

bool AlarmService::upsertRule(AlarmRule rule, std::string* error) {
    if (storage::trim(rule.type).empty()) {
        if (error != nullptr) {
            *error = "告警类型不能为空";
        }
        return false;
    }
    if (rule.threshold < 0.0 || rule.threshold > 100.0) {
        if (error != nullptr) {
            *error = "阈值应在 [0, 100] 区间";
        }
        return false;
    }
    if (rule.silenceMinutes < 0 || rule.silenceMinutes > 1440) {
        if (error != nullptr) {
            *error = "静默周期应在 [0, 1440] 分钟区间";
        }
        return false;
    }
    if (rule.notifyChannel.empty()) {
        rule.notifyChannel = "站内";
    }
    rule.updatedAt = storage::now();
    if (rule.id.empty()) {
        rule.id = storage::nextId("RULE");
        rules_.push_back(rule);
    } else {
        bool replaced = false;
        for (AlarmRule& existing : rules_) {
            if (existing.id == rule.id) {
                existing = rule;
                replaced = true;
                break;
            }
        }
        if (!replaced) {
            rules_.push_back(rule);
        }
    }
    persistRules();
    return true;
}

bool AlarmService::removeRule(const std::string& id) {
    const auto it = std::remove_if(rules_.begin(), rules_.end(),
                                   [&id](const AlarmRule& rule) { return rule.id == id; });
    if (it == rules_.end()) {
        return false;
    }
    rules_.erase(it, rules_.end());
    persistRules();
    return true;
}

const AlarmRule* AlarmService::findRuleByType(const std::string& type) const {
    for (const AlarmRule& rule : rules_) {
        if (rule.type == type) {
            return &rule;
        }
    }
    return nullptr;
}

bool AlarmService::inSilenceWindow(const std::string& type) const {
    const auto it = lastTriggered_.find(type);
    if (it == lastTriggered_.end()) {
        return false;
    }
    const AlarmRule* rule = findRuleByType(type);
    const int silence = rule != nullptr ? rule->silenceMinutes : 0;
    if (silence <= 0) {
        return false;
    }
    const std::time_t last = storage::parseTime(it->second);
    if (last == 0) {
        return false;
    }
    return static_cast<double>(storage::nowEpoch() - last) < silence * 60.0;
}

bool AlarmService::raise(const std::string& type, const std::string& module, const std::string& message,
                         std::string* alarmId) {
    const AlarmRule* rule = findRuleByType(type);
    if (rule != nullptr && !rule->enabled) {
        return false;
    }
    if (inSilenceWindow(type)) {
        return false;
    }
    AlarmRecord record;
    record.id = storage::nextId("ALM");
    record.type = type;
    record.level = rule != nullptr ? rule->level : AlarmLevel::Warn;
    record.module = module;
    record.message = message;
    record.createdAt = storage::now();
    record.read = false;
    record.status = "待处理";
    record.handler = rule != nullptr ? rule->receivers : std::string();
    records_.push_back(record);
    lastTriggered_[type] = record.createdAt;
    persistRecords();
    if (alarmId != nullptr) {
        *alarmId = record.id;
    }
    return true;
}

std::string AlarmService::raiseDirect(const AlarmRecord& record) {
    AlarmRecord copy = record;
    if (copy.id.empty()) {
        copy.id = storage::nextId("ALM");
    }
    if (copy.createdAt.empty()) {
        copy.createdAt = storage::now();
    }
    if (copy.status.empty()) {
        copy.status = "待处理";
    }
    records_.push_back(copy);
    persistRecords();
    return copy.id;
}

std::vector<AlarmRecord> AlarmService::query(const AlarmQuery& filter) const {
    std::vector<AlarmRecord> result;
    const std::time_t begin = filter.beginTime.empty() ? 0 : storage::parseTime(filter.beginTime);
    const std::time_t end = filter.endTime.empty() ? 0 : storage::parseTime(filter.endTime);
    for (const AlarmRecord& record : records_) {
        if (!filter.type.empty() && record.type != filter.type) {
            continue;
        }
        if (!filter.level.empty() && toString(record.level) != filter.level) {
            continue;
        }
        if (!filter.module.empty() && record.module != filter.module) {
            continue;
        }
        if (!filter.status.empty() && record.status != filter.status) {
            continue;
        }
        if (filter.onlyUnread && record.read) {
            continue;
        }
        const std::time_t created = storage::parseTime(record.createdAt);
        if (begin > 0 && created < begin) {
            continue;
        }
        if (end > 0 && created > end) {
            continue;
        }
        result.push_back(record);
    }
    std::sort(result.begin(), result.end(), [](const AlarmRecord& a, const AlarmRecord& b) {
        return a.createdAt > b.createdAt;
    });
    return result;
}

bool AlarmService::markRead(const std::string& id) {
    for (AlarmRecord& record : records_) {
        if (record.id == id) {
            record.read = true;
            persistRecords();
            return true;
        }
    }
    return false;
}

bool AlarmService::close(const std::string& id, const std::string& handler, const std::string& solution) {
    for (AlarmRecord& record : records_) {
        if (record.id != id) {
            continue;
        }
        record.status = "已解决";
        record.handler = handler.empty() ? record.handler : handler;
        record.handledAt = storage::now();
        record.read = true;
        if (!solution.empty()) {
            record.message += "｜处理方案：" + solution;
        }
        persistRecords();
        return true;
    }
    return false;
}

AlarmStatistics AlarmService::statistics() const {
    AlarmStatistics stats;
    stats.total = static_cast<int>(records_.size());
    double handledMinutesSum = 0.0;
    int handledCount = 0;
    std::map<std::string, int> moduleCount;
    for (const AlarmRecord& record : records_) {
        if (!record.read) {
            ++stats.unread;
        }
        if (static_cast<int>(record.level) > static_cast<int>(stats.highestLevel)) {
            stats.highestLevel = record.level;
        }
        if (record.createdAt > stats.latestTime) {
            stats.latestTime = record.createdAt;
        }
        if (record.status == "已解决") {
            ++stats.resolved;
            const std::time_t created = storage::parseTime(record.createdAt);
            const std::time_t handled = storage::parseTime(record.handledAt);
            if (created > 0 && handled > created) {
                handledMinutesSum += static_cast<double>(handled - created) / 60.0;
                ++handledCount;
            }
        } else {
            ++stats.open;
        }
        ++stats.byModule[record.module];
        ++stats.byType[record.type];
        ++stats.byLevel[toString(record.level)];
    }
    if (stats.total > 0) {
        stats.resolutionRate = std::round(static_cast<double>(stats.resolved) / stats.total * 1000.0) / 10.0;
    }
    if (handledCount > 0) {
        stats.averageResponseMinutes = std::round(handledMinutesSum / handledCount * 10.0) / 10.0;
    }
    int maxCount = 0;
    for (const auto& entry : stats.byModule) {
        if (entry.second > maxCount) {
            maxCount = entry.second;
            stats.mostActiveModule = entry.first;
        }
    }
    return stats;
}

bool AlarmService::updateSubscription(AlarmSubscription subscription) {
    if (subscription.userId.empty()) {
        return false;
    }
    subscription.updatedAt = storage::now();
    if (subscription.timeWindow.empty()) {
        subscription.timeWindow = "00:00-23:59";
    }
    if (subscription.channel.empty()) {
        subscription.channel = "站内";
    }
    bool replaced = false;
    for (AlarmSubscription& existing : subscriptions_) {
        if (existing.userId == subscription.userId) {
            existing = subscription;
            replaced = true;
            break;
        }
    }
    if (!replaced) {
        subscriptions_.push_back(subscription);
    }
    persistSubscriptions();
    return true;
}

AlarmSubscription AlarmService::subscriptionOf(const std::string& userId) const {
    for (const AlarmSubscription& sub : subscriptions_) {
        if (sub.userId == userId) {
            return sub;
        }
    }
    AlarmSubscription empty;
    empty.userId = userId;
    empty.timeWindow = "00:00-23:59";
    empty.channel = "站内";
    empty.active = true;
    return empty;
}

std::string AlarmService::exportSubscription(const std::string& userId) const {
    const AlarmSubscription sub = subscriptionOf(userId);
    std::ostringstream oss;
    oss << "{\"userId\":\"" << sub.userId << "\",\"types\":[";
    for (std::size_t i = 0; i < sub.types.size(); ++i) {
        if (i > 0) {
            oss << ",";
        }
        oss << "\"" << sub.types[i] << "\"";
    }
    oss << "],\"timeWindow\":\"" << sub.timeWindow << "\",\"channel\":\"" << sub.channel
        << "\",\"active\":" << (sub.active ? "true" : "false") << "}";
    return oss.str();
}

}  // namespace dip
