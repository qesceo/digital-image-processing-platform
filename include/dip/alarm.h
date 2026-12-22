#pragma once

#include <map>
#include <string>
#include <vector>

namespace dip {

/// 告警级别，数值越大越严重
enum class AlarmLevel {
    Info = 1,
    Warn = 2,
    Error = 3,
    Critical = 4
};

std::string toString(AlarmLevel level);
AlarmLevel parseLevel(const std::string& text);

/// 告警规则：某类告警的触发阈值、通知渠道与静默周期
struct AlarmRule {
    std::string id;
    std::string type;              ///< 告警类型，如 GPU 不足、处理超时、资源不足
    AlarmLevel level = AlarmLevel::Warn;
    double threshold = 0.0;        ///< 触发阈值，如使用率 80
    std::string notifyChannel;     ///< 通知渠道：邮件 / 短信 / 站内
    std::string receivers;         ///< 接收人账号列表，逗号分隔
    int silenceMinutes = 5;        ///< 静默周期，同类型重复告警的最小间隔
    bool enabled = true;
    std::string updatedAt;
};

/// 告警记录
struct AlarmRecord {
    std::string id;
    std::string type;
    AlarmLevel level = AlarmLevel::Warn;
    std::string module;            ///< 触发模块，如 图像增强、任务调度
    std::string message;
    std::string createdAt;
    bool read = false;
    std::string status;            ///< 待处理 / 处理中 / 已解决
    std::string handler;           ///< 处理人
    std::string handledAt;
};

/// 告警订阅：用户只接收其订阅类型的告警
struct AlarmSubscription {
    std::string userId;
    std::vector<std::string> types;
    std::string timeWindow;        ///< 允许推送的时间段，如 09:00-21:00
    std::string channel;           ///< 偏好通知方式
    bool active = true;
    std::string updatedAt;
};

/// 告警查询条件
struct AlarmQuery {
    std::string type;
    std::string level;
    std::string module;
    std::string status;
    bool onlyUnread = false;
    std::string beginTime;
    std::string endTime;
};

/// 告警统计结果，对应"告警统计"页面
struct AlarmStatistics {
    int total = 0;
    int unread = 0;
    AlarmLevel highestLevel = AlarmLevel::Info;
    std::string latestTime;
    int resolved = 0;
    int open = 0;
    double resolutionRate = 0.0;
    double averageResponseMinutes = 0.0;
    std::string mostActiveModule;
    std::map<std::string, int> byModule;
    std::map<std::string, int> byType;
    std::map<std::string, int> byLevel;
};

/// 告警服务：规则维护、告警产生与静默、查询、处理、订阅、统计
class AlarmService {
public:
    explicit AlarmService(std::string dataDir);

    /// 从磁盘加载规则、记录、订阅
    void load();

    /* ---------- 规则 ---------- */
    bool upsertRule(AlarmRule rule, std::string* error);
    bool removeRule(const std::string& id);
    std::vector<AlarmRule> rules() const { return rules_; }
    const AlarmRule* findRuleByType(const std::string& type) const;

    /* ---------- 告警 ---------- */
    /// 按规则触发告警；命中静默周期时返回 false
    bool raise(const std::string& type, const std::string& module, const std::string& message, std::string* alarmId);
    /// 直接登记一条告警（绕过规则）
    std::string raiseDirect(const AlarmRecord& record);
    std::vector<AlarmRecord> query(const AlarmQuery& filter) const;
    bool markRead(const std::string& id);
    bool close(const std::string& id, const std::string& handler, const std::string& solution);
    AlarmStatistics statistics() const;

    /* ---------- 订阅 ---------- */
    bool updateSubscription(AlarmSubscription subscription);
    AlarmSubscription subscriptionOf(const std::string& userId) const;

    /// 导出的订阅配置（JSON 文本）
    std::string exportSubscription(const std::string& userId) const;

private:
    std::string dataDir_;
    std::vector<AlarmRule> rules_;
    std::vector<AlarmRecord> records_;
    std::vector<AlarmSubscription> subscriptions_;
    std::map<std::string, std::string> lastTriggered_;

    void persistRules() const;
    void persistRecords() const;
    void persistSubscriptions() const;
    bool inSilenceWindow(const std::string& type) const;
};

}  // namespace dip
