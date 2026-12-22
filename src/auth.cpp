#include "dip/auth.h"

#include <algorithm>
#include <cstdio>

#include "dip/storage.h"

namespace dip {
namespace {

const char kSeparator = '\t';
const std::size_t kAuditLimit = 5000;

/// 十六进制摘要，平台内部演示用的口令散列（固定盐参与计算，避免明文落盘）
std::string hexDigest(const std::string& text) {
    unsigned long long h1 = 1469598103934665603ULL;
    unsigned long long h2 = 1099511628211ULL;
    for (const char ch : text) {
        h1 ^= static_cast<unsigned char>(ch);
        h1 *= 1099511628211ULL;
        h2 = (h2 << 7) ^ (h2 >> 3);
        h2 += static_cast<unsigned char>(ch) * 131ULL;
    }
    char buffer[40] = {0};
    std::snprintf(buffer, sizeof(buffer), "%016llx%016llx", h1, h2);
    return std::string(buffer);
}

}  // namespace

AuthService::AuthService(std::string dataDir) : dataDir_(std::move(dataDir)) {
    storage::ensureDirectory(dataDir_);
}

int AuthService::sessionMinutes() {
    return 480;
}

std::string AuthService::hashPassword(const std::string& password, const std::string& salt) {
    return hexDigest(salt + "#" + password + "#dip-platform");
}

void AuthService::load() {
    users_.clear();
    roles_.clear();
    auditEntries_.clear();

    roles_ = {
        {"admin", "系统管理员，拥有全部权限", {"*"}},
        {"analyst", "图像分析人员，可处理图像与查看数据",
         {"view", "image.process", "image.batch", "task.manage", "history.view", "report.generate",
          "knowledge.view"}},
        {"viewer", "只读用户，仅可查看数据", {"view", "history.view", "knowledge.view"}}};

    for (const std::string& line : storage::readLines(dataDir_ + "/users.tsv")) {
        const std::vector<std::string> f = storage::split(line, kSeparator);
        if (f.size() < 8) {
            continue;
        }
        User user;
        user.id = f[0];
        user.username = f[1];
        user.displayName = f[2];
        user.passwordHash = f[3];
        user.role = f[4];
        user.enabled = f[5] == "1";
        user.createdAt = f[6];
        user.lastLoginAt = f[7];
        users_.push_back(user);
    }

    for (const std::string& line : storage::readLines(dataDir_ + "/audit.log")) {
        const std::vector<std::string> f = storage::split(line, kSeparator);
        if (f.size() < 6) {
            continue;
        }
        AuditEntry entry;
        entry.id = f[0];
        entry.username = f[1];
        entry.action = f[2];
        entry.detail = f[3];
        entry.ip = f[4];
        entry.createdAt = f[5];
        auditEntries_.push_back(entry);
    }
}

void AuthService::ensureDefaultAdmin() {
    if (userByName("admin") != nullptr) {
        return;
    }
    User admin;
    admin.id = storage::nextId("USR");
    admin.username = "admin";
    admin.displayName = "系统管理员";
    admin.passwordHash = hashPassword("admin123", admin.username);
    admin.role = "admin";
    admin.enabled = true;
    admin.createdAt = storage::now();
    users_.push_back(admin);
    persistUsers();
    audit("system", "初始化", "创建默认管理员账号 admin", "127.0.0.1");
}

void AuthService::persistUsers() const {
    std::vector<std::string> lines;
    lines.reserve(users_.size());
    for (const User& user : users_) {
        lines.push_back(storage::join({user.id, user.username, user.displayName, user.passwordHash, user.role,
                                       user.enabled ? "1" : "0", user.createdAt, user.lastLoginAt},
                                      kSeparator));
    }
    storage::writeLines(dataDir_ + "/users.tsv", lines);
}

void AuthService::persistAudit() const {
    std::vector<std::string> lines;
    lines.reserve(auditEntries_.size());
    for (const AuditEntry& entry : auditEntries_) {
        lines.push_back(storage::join({entry.id, entry.username, entry.action, storage::sanitize(entry.detail),
                                       entry.ip, entry.createdAt},
                                      kSeparator));
    }
    storage::writeLines(dataDir_ + "/audit.log", lines);
}

bool AuthService::login(const std::string& username, const std::string& password, std::string* token,
                        std::string* error) {
    const User* user = userByName(username);
    if (user == nullptr || user->passwordHash != hashPassword(password, user->username)) {
        audit(username, "登录失败", "用户名或密码错误", "127.0.0.1");
        if (error != nullptr) {
            *error = "用户名或密码错误";
        }
        return false;
    }
    if (!user->enabled) {
        audit(username, "登录失败", "账号已被禁用", "127.0.0.1");
        if (error != nullptr) {
            *error = "账号已被禁用";
        }
        return false;
    }
    Session session;
    session.token = storage::nextId("TOK");
    session.userId = user->id;
    session.createdAt = storage::now();
    session.expireAt = storage::formatEpoch(storage::nowEpoch() + sessionMinutes() * 60);
    sessions_.push_back(session);

    for (User& item : users_) {
        if (item.id == user->id) {
            item.lastLoginAt = session.createdAt;
        }
    }
    persistUsers();
    if (token != nullptr) {
        *token = session.token;
    }
    audit(username, "登录", "登录成功", "127.0.0.1");
    return true;
}

bool AuthService::logout(const std::string& token) {
    const auto it = std::remove_if(sessions_.begin(), sessions_.end(),
                                   [&token](const Session& session) { return session.token == token; });
    if (it == sessions_.end()) {
        return false;
    }
    sessions_.erase(it, sessions_.end());
    return true;
}

const User* AuthService::userByToken(const std::string& token) const {
    for (const Session& session : sessions_) {
        if (session.token != token) {
            continue;
        }
        if (storage::parseTime(session.expireAt) < storage::nowEpoch()) {
            return nullptr;
        }
        for (const User& user : users_) {
            if (user.id == session.userId && user.enabled) {
                return &user;
            }
        }
    }
    return nullptr;
}

const User* AuthService::userByName(const std::string& username) const {
    for (const User& user : users_) {
        if (user.username == username) {
            return &user;
        }
    }
    return nullptr;
}

bool AuthService::hasPermission(const User& user, const std::string& permission) const {
    for (const Role& role : roles_) {
        if (role.name != user.role) {
            continue;
        }
        for (const std::string& item : role.permissions) {
            if (item == "*" || item == permission) {
                return true;
            }
        }
        return false;
    }
    return false;
}

bool AuthService::createUser(User user, const std::string& password, std::string* error) {
    if (storage::trim(user.username).empty() || password.size() < 6) {
        if (error != nullptr) {
            *error = "用户名不能为空，密码长度不少于 6 位";
        }
        return false;
    }
    if (userByName(user.username) != nullptr) {
        if (error != nullptr) {
            *error = "用户名已存在";
        }
        return false;
    }
    const bool roleExists = std::any_of(roles_.begin(), roles_.end(),
                                        [&user](const Role& role) { return role.name == user.role; });
    if (!roleExists) {
        if (error != nullptr) {
            *error = "角色不存在：" + user.role;
        }
        return false;
    }
    user.id = storage::nextId("USR");
    user.passwordHash = hashPassword(password, user.username);
    user.createdAt = storage::now();
    users_.push_back(user);
    persistUsers();
    return true;
}

bool AuthService::setEnabled(const std::string& id, bool enabled) {
    for (User& user : users_) {
        if (user.id == id) {
            user.enabled = enabled;
            persistUsers();
            return true;
        }
    }
    return false;
}

void AuthService::audit(const std::string& username, const std::string& action, const std::string& detail,
                        const std::string& ip) {
    AuditEntry entry;
    entry.id = storage::nextId("LOG");
    entry.username = username;
    entry.action = action;
    entry.detail = detail;
    entry.ip = ip;
    entry.createdAt = storage::now();
    auditEntries_.push_back(entry);
    if (auditEntries_.size() > kAuditLimit) {
        auditEntries_.erase(auditEntries_.begin(), auditEntries_.begin() + static_cast<std::ptrdiff_t>(auditEntries_.size() - kAuditLimit));
    }
    persistAudit();
}

std::vector<AuditEntry> AuthService::auditLog(const AuditQuery& filter) const {
    std::vector<AuditEntry> result;
    const std::time_t begin = filter.beginTime.empty() ? 0 : storage::parseTime(filter.beginTime);
    const std::time_t end = filter.endTime.empty() ? 0 : storage::parseTime(filter.endTime);
    for (const AuditEntry& entry : auditEntries_) {
        if (!filter.username.empty() && entry.username != filter.username) {
            continue;
        }
        if (!filter.action.empty() && entry.action != filter.action) {
            continue;
        }
        const std::time_t created = storage::parseTime(entry.createdAt);
        if (begin > 0 && created < begin) {
            continue;
        }
        if (end > 0 && created > end) {
            continue;
        }
        result.push_back(entry);
    }
    std::sort(result.begin(), result.end(), [](const AuditEntry& a, const AuditEntry& b) {
        return a.createdAt > b.createdAt;
    });
    if (filter.limit > 0 && static_cast<int>(result.size()) > filter.limit) {
        result.resize(static_cast<std::size_t>(filter.limit));
    }
    return result;
}

}  // namespace dip
