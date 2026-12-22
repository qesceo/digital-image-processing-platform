#pragma once

#include <string>
#include <vector>

namespace dip {

/// 知识库文档版本
struct KnowledgeVersion {
    std::string version;
    std::string updatedAt;
    std::string updatedBy;
    std::string summary;
};

/// 知识库文档
struct KnowledgeDoc {
    std::string id;
    std::string title;
    std::string category;   ///< 算法说明 / 操作指南 / 常见问题 / 技术文档
    std::string content;
    std::string version;
    std::string updatedAt;
    std::vector<KnowledgeVersion> history;
};

/// 检索结果，score 为相关度
struct KnowledgeHit {
    KnowledgeDoc doc;
    int score = 0;
};

/// 知识库服务：文档维护、全文检索、版本管理
class KnowledgeService {
public:
    explicit KnowledgeService(std::string dataDir);

    void load();
    /// 首次运行写入内置的算法说明与常见问题
    void seedIfEmpty();

    std::vector<KnowledgeDoc> all() const { return docs_; }
    std::vector<KnowledgeHit> search(const std::string& keyword) const;

    bool save(KnowledgeDoc doc, const std::string& operatorName, std::string* error);
    bool remove(const std::string& id);

private:
    std::string dataDir_;
    std::vector<KnowledgeDoc> docs_;

    void persist() const;
};

}  // namespace dip
