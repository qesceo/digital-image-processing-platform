#pragma once

#include <string>
#include <vector>

namespace dip {

class AlarmService;
class HistoryService;

/// 调度任务状态
enum class TaskStatus {
    Pending,
    Running,
    Success,
    Failed,
    Cancelled
};

std::string toString(TaskStatus status);
TaskStatus parseTaskStatus(const std::string& text);

/// 调度任务：支持定时、依赖、条件三种触发方式
struct TaskSpec {
    std::string id;
    std::string name;
    std::string type;            ///< 图像增强 / 批量处理 / 报告生成
    int priority = 5;            ///< 1-10，数值越大越优先
    std::string triggerMode;     ///< 定时 / 依赖 / 条件
    std::string scheduledAt;     ///< 计划执行时间
    int intervalMinutes = 0;     ///< 周期任务间隔，0 表示单次
    std::string dependsOn;       ///< 依赖的前置任务 ID
    std::string conditionExpr;   ///< 条件表达式，如 usage>80
    std::string inputPath;
    std::string outputPath;
    std::string paramSummary;
    TaskStatus status = TaskStatus::Pending;
    std::string message;
    std::string createdAt;
    std::string startedAt;
    std::string finishedAt;
};

/// 任务查询条件
struct TaskQuery {
    std::string status;
    std::string type;
    std::string triggerMode;
};

/// 任务调度服务：提交、排序、依赖检查、执行、调度扫描
class TaskService {
public:
    TaskService(std::string dataDir, AlarmService& alarm, HistoryService& history, std::string outputDir);

    void load();

    bool submit(TaskSpec task, std::string* error);
    bool cancel(const std::string& id, std::string* error);
    std::vector<TaskSpec> query(const TaskQuery& filter) const;

    /// 待执行队列，按优先级降序 + 计划时间升序排列
    std::vector<TaskSpec> scheduleQueue() const;

    /// 执行到点的任务，返回实际执行的条数（由调度线程周期调用）
    int runDue();

    /// 指定任务立即执行
    bool run(const std::string& id, std::string* error);

private:
    std::string dataDir_;
    std::string outputDir_;
    AlarmService& alarm_;
    HistoryService& history_;
    std::vector<TaskSpec> tasks_;

    void persist() const;
    TaskSpec* find(const std::string& id);
    const TaskSpec* find(const std::string& id) const;
    bool dependenciesSatisfied(const TaskSpec& task) const;
    bool execute(TaskSpec& task, std::string* error);
};

}  // namespace dip
