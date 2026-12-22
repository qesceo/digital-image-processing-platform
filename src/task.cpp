#include "dip/task.h"

#include <algorithm>
#include <chrono>
#include <ctime>

#include "dip/alarm.h"
#include "dip/history.h"
#include "dip/image_io.h"
#include "dip/image_ops.h"
#include "dip/storage.h"

namespace dip {
namespace {

const char kSeparator = '\t';

std::vector<std::string> toFields(const TaskSpec& task) {
    return {task.id,
            task.name,
            task.type,
            std::to_string(task.priority),
            task.triggerMode,
            task.scheduledAt,
            std::to_string(task.intervalMinutes),
            task.dependsOn,
            storage::sanitize(task.conditionExpr),
            task.inputPath,
            task.outputPath,
            storage::sanitize(task.paramSummary),
            toString(task.status),
            storage::sanitize(task.message),
            task.createdAt,
            task.startedAt,
            task.finishedAt};
}

std::string fileNameOf(const std::string& path) {
    const std::size_t pos = path.find_last_of("/\\");
    return pos == std::string::npos ? path : path.substr(pos + 1);
}

}  // namespace

std::string toString(TaskStatus status) {
    switch (status) {
        case TaskStatus::Pending:
            return "待执行";
        case TaskStatus::Running:
            return "执行中";
        case TaskStatus::Success:
            return "已完成";
        case TaskStatus::Failed:
            return "失败";
        case TaskStatus::Cancelled:
            return "已取消";
    }
    return "待执行";
}

TaskStatus parseTaskStatus(const std::string& text) {
    if (text == "执行中") {
        return TaskStatus::Running;
    }
    if (text == "已完成") {
        return TaskStatus::Success;
    }
    if (text == "失败") {
        return TaskStatus::Failed;
    }
    if (text == "已取消") {
        return TaskStatus::Cancelled;
    }
    return TaskStatus::Pending;
}

TaskService::TaskService(std::string dataDir, AlarmService& alarm, HistoryService& history, std::string outputDir)
    : dataDir_(std::move(dataDir)), outputDir_(std::move(outputDir)), alarm_(alarm), history_(history) {
    storage::ensureDirectory(dataDir_);
    storage::ensureDirectory(outputDir_);
}

void TaskService::load() {
    tasks_.clear();
    for (const std::string& line : storage::readLines(dataDir_ + "/tasks.tsv")) {
        const std::vector<std::string> f = storage::split(line, kSeparator);
        if (f.size() < 17) {
            continue;
        }
        TaskSpec task;
        task.id = f[0];
        task.name = f[1];
        task.type = f[2];
        task.priority = std::stoi(f[3]);
        task.triggerMode = f[4];
        task.scheduledAt = f[5];
        task.intervalMinutes = std::stoi(f[6]);
        task.dependsOn = f[7];
        task.conditionExpr = f[8];
        task.inputPath = f[9];
        task.outputPath = f[10];
        task.paramSummary = f[11];
        task.status = parseTaskStatus(f[12]);
        task.message = f[13];
        task.createdAt = f[14];
        task.startedAt = f[15];
        task.finishedAt = f[16];
        tasks_.push_back(task);
    }
}

void TaskService::persist() const {
    std::vector<std::string> lines;
    lines.reserve(tasks_.size());
    for (const TaskSpec& task : tasks_) {
        lines.push_back(storage::join(toFields(task), kSeparator));
    }
    storage::writeLines(dataDir_ + "/tasks.tsv", lines);
}

TaskSpec* TaskService::find(const std::string& id) {
    for (TaskSpec& task : tasks_) {
        if (task.id == id) {
            return &task;
        }
    }
    return nullptr;
}

const TaskSpec* TaskService::find(const std::string& id) const {
    for (const TaskSpec& task : tasks_) {
        if (task.id == id) {
            return &task;
        }
    }
    return nullptr;
}

bool TaskService::submit(TaskSpec task, std::string* error) {
    if (storage::trim(task.name).empty()) {
        if (error != nullptr) {
            *error = "任务名称不能为空";
        }
        return false;
    }
    if (task.priority < 1 || task.priority > 10) {
        if (error != nullptr) {
            *error = "任务优先级应在 [1, 10] 区间";
        }
        return false;
    }
    if (task.type.empty()) {
        task.type = "图像增强";
    }
    if (task.triggerMode.empty()) {
        task.triggerMode = "定时";
    }
    if (task.triggerMode == "依赖" && !task.dependsOn.empty() && find(task.dependsOn) == nullptr) {
        if (error != nullptr) {
            *error = "依赖的前置任务不存在：" + task.dependsOn;
        }
        return false;
    }
    if (task.scheduledAt.empty()) {
        task.scheduledAt = storage::now();
    }
    task.id = storage::nextId("TSK");
    task.status = TaskStatus::Pending;
    task.createdAt = storage::now();
    tasks_.push_back(task);
    persist();
    return true;
}

bool TaskService::cancel(const std::string& id, std::string* error) {
    TaskSpec* task = find(id);
    if (task == nullptr) {
        if (error != nullptr) {
            *error = "任务不存在";
        }
        return false;
    }
    if (task->status == TaskStatus::Running) {
        if (error != nullptr) {
            *error = "任务执行中，无法取消";
        }
        return false;
    }
    task->status = TaskStatus::Cancelled;
    task->message = "由用户取消";
    persist();
    return true;
}

std::vector<TaskSpec> TaskService::query(const TaskQuery& filter) const {
    std::vector<TaskSpec> result;
    for (const TaskSpec& task : tasks_) {
        if (!filter.status.empty() && toString(task.status) != filter.status) {
            continue;
        }
        if (!filter.type.empty() && task.type != filter.type) {
            continue;
        }
        if (!filter.triggerMode.empty() && task.triggerMode != filter.triggerMode) {
            continue;
        }
        result.push_back(task);
    }
    std::sort(result.begin(), result.end(), [](const TaskSpec& a, const TaskSpec& b) {
        return a.createdAt > b.createdAt;
    });
    return result;
}

std::vector<TaskSpec> TaskService::scheduleQueue() const {
    std::vector<TaskSpec> pending;
    for (const TaskSpec& task : tasks_) {
        if (task.status == TaskStatus::Pending) {
            pending.push_back(task);
        }
    }
    std::sort(pending.begin(), pending.end(), [](const TaskSpec& a, const TaskSpec& b) {
        if (a.priority != b.priority) {
            return a.priority > b.priority;
        }
        return a.scheduledAt < b.scheduledAt;
    });
    return pending;
}

bool TaskService::dependenciesSatisfied(const TaskSpec& task) const {
    if (task.triggerMode != "依赖" || task.dependsOn.empty()) {
        return true;
    }
    const TaskSpec* dependency = find(task.dependsOn);
    return dependency != nullptr && dependency->status == TaskStatus::Success;
}

int TaskService::runDue() {
    const std::time_t nowValue = storage::nowEpoch();
    std::vector<std::string> dueIds;
    for (const TaskSpec& task : tasks_) {
        if (task.status != TaskStatus::Pending) {
            continue;
        }
        const std::time_t scheduled = storage::parseTime(task.scheduledAt);
        if (scheduled > 0 && scheduled > nowValue) {
            continue;
        }
        if (!dependenciesSatisfied(task)) {
            continue;
        }
        dueIds.push_back(task.id);
    }
    int executed = 0;
    for (const std::string& id : dueIds) {
        std::string ignored;
        if (run(id, &ignored)) {
            ++executed;
        }
    }
    return executed;
}

bool TaskService::run(const std::string& id, std::string* error) {
    TaskSpec* task = find(id);
    if (task == nullptr) {
        if (error != nullptr) {
            *error = "任务不存在";
        }
        return false;
    }
    if (task->status == TaskStatus::Running) {
        if (error != nullptr) {
            *error = "任务正在执行中";
        }
        return false;
    }
    if (!dependenciesSatisfied(*task)) {
        if (error != nullptr) {
            *error = "前置依赖任务尚未完成";
        }
        return false;
    }
    return execute(*task, error);
}

bool TaskService::execute(TaskSpec& task, std::string* error) {
    task.status = TaskStatus::Running;
    task.startedAt = storage::now();
    persist();
    const auto begin = std::chrono::steady_clock::now();

    bool ok = true;
    std::string message;
    if (task.type == "报告生成") {
        const std::string fileName = "report_" + task.id + ".txt";
        const std::string fullPath = outputDir_ + "/" + fileName;
        const std::string content = "任务名称：" + task.name + "\n生成时间：" + storage::now() + "\n";
        ok = storage::writeFile(fullPath, content);
        message = ok ? "报告已生成：" + fileName : "报告写入失败";
        task.outputPath = fullPath;
    } else {
        if (task.inputPath.empty()) {
            ok = false;
            message = "未指定输入图像路径";
        } else if (!ImageIO::isSupported(task.inputPath)) {
            ok = false;
            message = "不支持的图像格式";
        } else {
            try {
                const Image original = ImageIO::load(task.inputPath);
                EnhanceParams params;
                if (!task.paramSummary.empty()) {
                    // 参数摘要形如 gamma=1.2;contrast=1.1，此处仅解析常用项
                    for (const std::string& pair : storage::split(task.paramSummary, ';')) {
                        const std::vector<std::string> kv = storage::split(pair, '=');
                        if (kv.size() != 2) {
                            continue;
                        }
                        const std::string key = storage::trim(kv[0]);
                        const double value = std::stod(kv[1]);
                        if (key == "gamma") {
                            params.gamma = value;
                        } else if (key == "contrast") {
                            params.contrast = value;
                        } else if (key == "brightness") {
                            params.brightness = value;
                        } else if (key == "sharpen") {
                            params.sharpenAmount = value;
                        }
                    }
                }
                const Image processed = enhance(original, params);
                const std::string fileName = "processed_" + task.id + ".bmp";
                const std::string fullPath = outputDir_ + "/" + fileName;
                ok = ImageIO::save(processed, fullPath);
                message = ok ? "处理完成，输出：" + fileName : "输出文件写入失败";
                task.outputPath = fullPath;
            } catch (const std::exception& ex) {
                ok = false;
                message = std::string("处理异常：") + ex.what();
            }
        }
    }

    const auto end = std::chrono::steady_clock::now();
    const long long costMs = std::chrono::duration_cast<std::chrono::milliseconds>(end - begin).count();
    task.finishedAt = storage::now();
    task.status = ok ? TaskStatus::Success : TaskStatus::Failed;
    task.message = message;

    HistoryRecord record;
    record.operatorName = "调度器";
    record.imageName = fileNameOf(task.inputPath);
    record.outputName = fileNameOf(task.outputPath);
    record.algorithm = task.type;
    record.paramSummary = task.paramSummary;
    record.status = ok ? "成功" : "失败";
    record.message = message;
    record.costMs = costMs;
    history_.add(record);

    if (ok) {
        if (task.intervalMinutes > 0) {
            // 周期任务：成功后顺延下一次执行时间并重置状态
            const std::time_t next = storage::parseTime(task.scheduledAt) + task.intervalMinutes * 60;
            TaskSpec followUp = task;
            followUp.id = storage::nextId("TSK");
            followUp.status = TaskStatus::Pending;
            followUp.scheduledAt = storage::formatEpoch(next > 0 ? next : storage::nowEpoch() + task.intervalMinutes * 60);
            followUp.createdAt = storage::now();
            followUp.startedAt.clear();
            followUp.finishedAt.clear();
            followUp.message = "周期任务自动排期";
            tasks_.push_back(followUp);
        }
    } else {
        alarm_.raise("任务执行失败", "任务调度", "任务 " + task.name + " 执行失败：" + message, nullptr);
        if (error != nullptr) {
            *error = message;
        }
    }
    persist();
    return ok;
}

}  // namespace dip
