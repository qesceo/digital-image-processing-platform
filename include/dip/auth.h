#pragma once

#include <map>
#include <string>
#include <vector>

namespace dip {

/// 平台用户
struct User {
    std::string id;
    std::string username;
    std::string displayName;
    std::string passwordHash;
    std::string role;      ///< admin / analyst / viewer
    bool enabled = true;
    std::string createdAt;
    std::string lastLoginAt;
};

/// 角色与权限点
struct Role {
    std::string name;
    std::string description;
    std::vector<std::string> permissions;  ///< "*" 表示全部权限
};

/// 操作日志
struct AuditEntry {
    std::string id;
    std::string username;
    std::string action;
    std::string detail;
    std::string ip;
    std::string createdAt;
};

/// 操作日志查询条件
struct AuditQuery {
    std::string username;
    std::string action;
    std::string beginTime;
    std::string endTime;
    int limit = 200;
};

/// 登录会话
struct Session {
    std::string token;
    std::string userId;
    std::string createdAt;
    std::string expireAt;
};

/// 认证与权限服务：登录、会话、角色权限、操作日志
class AuthService {
public:
    explicit AuthService(std::string dataDir);

    void load();
    /// 首次运行创建默认管理员 admin / admin123
    void ensureDefaultAdmin();

    bool login(const std::string& username, const std::string& password, std::string* token, std::string* error);
    bool logout(const std::string& token);

    /// 根据会话令牌取用户，令牌无效返回 nullptr
    const User* userByToken(const std::string& token) const;
    const User* userByName(const std::string& username) const;

    bool hasPermission(const User& user, const std::string& permission) const;
    std::vector<Role> roles() const { return roles_; }

    std::vector<User> users() const { return users_; }
    bool createUser(User user, const std::string& password, std::string* error);
    bool setEnabled(const std::string& id, bool enabled);

    void audit(const std::string& username, const std::string& action, const std::string& detail,
               const std::string& ip);
    std::vector<AuditEntry> auditLog(const AuditQuery& filter) const;

    /// 会话有效期（分钟）
    static int sessionMinutes();

private:
    std::string dataDir_;
    std::vector<User> users_;
    std::vector<Role> roles_;
    std::vector<Session> sessions_;
    std::vector<AuditEntry> auditEntries_;

    void persistUsers() const;
    void persistAudit() const;

    static std::string hashPassword(const std::string& password, const std::string& salt);
};

}  // namespace dip
