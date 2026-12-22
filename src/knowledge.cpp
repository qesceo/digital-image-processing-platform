#include "dip/knowledge.h"

#include <algorithm>
#include <cctype>

#include "dip/storage.h"

namespace dip {
namespace {

const char kField = '\t';
const char kVersionField = ';';

std::string toLower(const std::string& text) {
    std::string result = text;
    std::transform(result.begin(), result.end(), result.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return result;
}

int countOccurrences(const std::string& haystack, const std::string& needle) {
    if (needle.empty()) {
        return 0;
    }
    int count = 0;
    std::size_t pos = haystack.find(needle);
    while (pos != std::string::npos) {
        ++count;
        pos = haystack.find(needle, pos + needle.size());
    }
    return count;
}

}  // namespace

KnowledgeService::KnowledgeService(std::string dataDir) : dataDir_(std::move(dataDir)) {
    storage::ensureDirectory(dataDir_);
}

void KnowledgeService::load() {
    docs_.clear();
    for (const std::string& line : storage::readLines(dataDir_ + "/knowledge.tsv")) {
        const std::vector<std::string> f = storage::split(line, kField);
        if (f.size() < 6) {
            continue;
        }
        KnowledgeDoc doc;
        doc.id = f[0];
        doc.title = f[1];
        doc.category = f[2];
        doc.content = f[3];
        doc.version = f[4];
        doc.updatedAt = f[5];
        if (f.size() > 6 && !f[6].empty()) {
            for (const std::string& item : storage::split(f[6], kVersionField)) {
                const std::vector<std::string> parts = storage::split(item, '|');
                if (parts.size() < 4) {
                    continue;
                }
                KnowledgeVersion version;
                version.version = parts[0];
                version.updatedAt = parts[1];
                version.updatedBy = parts[2];
                version.summary = parts[3];
                doc.history.push_back(version);
            }
        }
        docs_.push_back(doc);
    }
}

void KnowledgeService::persist() const {
    std::vector<std::string> lines;
    lines.reserve(docs_.size());
    for (const KnowledgeDoc& doc : docs_) {
        std::string versionText;
        for (std::size_t i = 0; i < doc.history.size(); ++i) {
            if (i > 0) {
                versionText += kVersionField;
            }
            versionText += doc.history[i].version + "|" + doc.history[i].updatedAt + "|" +
                           doc.history[i].updatedBy + "|" + storage::sanitize(doc.history[i].summary);
        }
        lines.push_back(storage::join({doc.id, storage::sanitize(doc.title), doc.category,
                                       storage::sanitize(doc.content), doc.version, doc.updatedAt, versionText},
                                      kField));
    }
    storage::writeLines(dataDir_ + "/knowledge.tsv", lines);
}

void KnowledgeService::seedIfEmpty() {
    if (!docs_.empty()) {
        return;
    }
    KnowledgeDoc gamma;
    gamma.id = storage::nextId("KB");
    gamma.title = "伽马校正参数怎么选";
    gamma.category = "算法说明";
    gamma.content =
        "伽马校正用于调整图像整体亮度分布。伽马值小于 1 会提亮暗部细节，适合低光照、欠曝图像；"
        "伽马值大于 1 会压暗高光，适合过曝图像。工业检测中常见取值 0.7-1.2，建议配合直方图观察后再定值。";
    gamma.version = "v1.0";
    gamma.updatedAt = storage::now();

    KnowledgeDoc sharpen;
    sharpen.id = storage::nextId("KB");
    sharpen.title = "锐化半径与强度的关系";
    sharpen.category = "算法说明";
    sharpen.content =
        "USM 锐化由半径与强度共同决定。半径决定参与计算的边缘宽度，强度决定细节叠加的比例。"
        "医学影像建议半径 1-2、强度 0.5-1.0；文本类图像可提高强度到 1.5，但过大易产生光晕。";
    sharpen.version = "v1.0";
    sharpen.updatedAt = storage::now();

    KnowledgeDoc faq;
    faq.id = storage::nextId("KB");
    faq.title = "批量处理任务卡在待执行怎么办";
    faq.category = "常见问题";
    faq.content =
        "1. 检查任务触发方式是否为依赖，前置任务是否已完成；2. 查看调度扫描间隔是否过长；"
        "3. 在任务详情中查看失败原因，若为路径错误请重新指定输入图像；4. 可在任务列表手动点击执行。";
    faq.version = "v1.0";
    faq.updatedAt = storage::now();

    docs_ = {gamma, sharpen, faq};
    persist();
}

std::vector<KnowledgeHit> KnowledgeService::search(const std::string& keyword) const {
    std::vector<KnowledgeHit> hits;
    const std::string key = toLower(storage::trim(keyword));
    if (key.empty()) {
        for (const KnowledgeDoc& doc : docs_) {
            KnowledgeHit hit;
            hit.doc = doc;
            hit.score = 0;
            hits.push_back(hit);
        }
        return hits;
    }
    for (const KnowledgeDoc& doc : docs_) {
        const int titleHit = countOccurrences(toLower(doc.title), key) * 10;
        const int categoryHit = countOccurrences(toLower(doc.category), key) * 3;
        const int contentHit = countOccurrences(toLower(doc.content), key);
        const int score = titleHit + categoryHit + contentHit;
        if (score > 0) {
            KnowledgeHit hit;
            hit.doc = doc;
            hit.score = score;
            hits.push_back(hit);
        }
    }
    std::sort(hits.begin(), hits.end(),
              [](const KnowledgeHit& a, const KnowledgeHit& b) { return a.score > b.score; });
    return hits;
}

bool KnowledgeService::save(KnowledgeDoc doc, const std::string& operatorName, std::string* error) {
    if (storage::trim(doc.title).empty() || storage::trim(doc.content).empty()) {
        if (error != nullptr) {
            *error = "标题与正文不能为空";
        }
        return false;
    }
    if (doc.category.empty()) {
        doc.category = "技术文档";
    }
    doc.updatedAt = storage::now();
    if (doc.id.empty()) {
        doc.id = storage::nextId("KB");
        doc.version = "v1.0";
        KnowledgeVersion version;
        version.version = doc.version;
        version.updatedAt = doc.updatedAt;
        version.updatedBy = operatorName.empty() ? "admin" : operatorName;
        version.summary = "首次创建";
        doc.history.push_back(version);
        docs_.push_back(doc);
    } else {
        bool found = false;
        for (KnowledgeDoc& existing : docs_) {
            if (existing.id != doc.id) {
                continue;
            }
            existing.title = doc.title;
            existing.category = doc.category;
            existing.content = doc.content;
            existing.updatedAt = doc.updatedAt;
            existing.version = "v1." + std::to_string(existing.history.size() + 1);
            KnowledgeVersion version;
            version.version = existing.version;
            version.updatedAt = existing.updatedAt;
            version.updatedBy = operatorName.empty() ? "admin" : operatorName;
            version.summary = "内容更新";
            existing.history.push_back(version);
            found = true;
            break;
        }
        if (!found) {
            if (error != nullptr) {
                *error = "文档不存在";
            }
            return false;
        }
    }
    persist();
    return true;
}

bool KnowledgeService::remove(const std::string& id) {
    const auto it = std::remove_if(docs_.begin(), docs_.end(),
                                   [&id](const KnowledgeDoc& doc) { return doc.id == id; });
    if (it == docs_.end()) {
        return false;
    }
    docs_.erase(it, docs_.end());
    persist();
    return true;
}

}  // namespace dip
