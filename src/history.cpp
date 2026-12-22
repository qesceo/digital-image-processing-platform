#include "dip/history.h"

#include <algorithm>
#include <map>

#include "dip/storage.h"

namespace dip {
namespace {

const char kSeparator = '\t';

}  // namespace

HistoryService::HistoryService(std::string dataDir) : dataDir_(std::move(dataDir)) {
    storage::ensureDirectory(dataDir_);
}

void HistoryService::load() {
    records_.clear();
    for (const std::string& line : storage::readLines(dataDir_ + "/history.tsv")) {
        const std::vector<std::string> f = storage::split(line, kSeparator);
        if (f.size() < 10) {
            continue;
        }
        HistoryRecord record;
        record.id = f[0];
        record.operatorName = f[1];
        record.imageName = f[2];
        record.outputName = f[3];
        record.algorithm = f[4];
        record.paramSummary = f[5];
        record.status = f[6];
        record.message = f[7];
        record.costMs = std::stoll(f[8]);
        record.createdAt = f[9];
        records_.push_back(record);
    }
}

void HistoryService::persist() const {
    std::vector<std::string> lines;
    lines.reserve(records_.size());
    for (const HistoryRecord& record : records_) {
        lines.push_back(storage::join({record.id,
                                       record.operatorName,
                                       record.imageName,
                                       record.outputName,
                                       record.algorithm,
                                       storage::sanitize(record.paramSummary),
                                       record.status,
                                       storage::sanitize(record.message),
                                       std::to_string(record.costMs),
                                       record.createdAt},
                                      kSeparator));
    }
    storage::writeLines(dataDir_ + "/history.tsv", lines);
}

std::string HistoryService::add(HistoryRecord record) {
    if (record.id.empty()) {
        record.id = storage::nextId("HIS");
    }
    if (record.createdAt.empty()) {
        record.createdAt = storage::now();
    }
    records_.push_back(record);
    persist();
    return record.id;
}

std::vector<HistoryRecord> HistoryService::query(const HistoryQuery& filter) const {
    std::vector<HistoryRecord> result;
    const std::time_t begin = filter.beginTime.empty() ? 0 : storage::parseTime(filter.beginTime);
    const std::time_t end = filter.endTime.empty() ? 0 : storage::parseTime(filter.endTime);
    for (const HistoryRecord& record : records_) {
        if (!filter.operatorName.empty() && record.operatorName != filter.operatorName) {
            continue;
        }
        if (!filter.algorithm.empty() && record.algorithm != filter.algorithm) {
            continue;
        }
        if (!filter.status.empty() && record.status != filter.status) {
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
    std::sort(result.begin(), result.end(), [](const HistoryRecord& a, const HistoryRecord& b) {
        return a.createdAt > b.createdAt;
    });
    return result;
}

std::vector<HistoryRecord> HistoryService::latest(int count) const {
    std::vector<HistoryRecord> result = records_;
    std::sort(result.begin(), result.end(), [](const HistoryRecord& a, const HistoryRecord& b) {
        return a.createdAt > b.createdAt;
    });
    if (static_cast<int>(result.size()) > count) {
        result.resize(static_cast<std::size_t>(count));
    }
    return result;
}

std::vector<std::pair<std::string, int>> HistoryService::algorithmUsage() const {
    std::map<std::string, int> counter;
    for (const HistoryRecord& record : records_) {
        ++counter[record.algorithm];
    }
    std::vector<std::pair<std::string, int>> usage(counter.begin(), counter.end());
    std::sort(usage.begin(), usage.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
    return usage;
}

}  // namespace dip
