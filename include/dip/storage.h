#pragma once

#include <ctime>
#include <string>
#include <vector>

namespace dip {

/// 通用工具：字符串切分、时间格式化、唯一 ID、行式文件读写
namespace storage {

std::vector<std::string> split(const std::string& text, char separator);

std::string join(const std::vector<std::string>& parts, char separator);

std::string trim(const std::string& text);

/// 把文本中的分隔符与换行替换为空格，避免破坏行式存储
std::string sanitize(const std::string& text);

/// 当前时间，格式 yyyy-MM-dd HH:mm:ss
std::string now();

/// 当前 Unix 时间戳（秒）
std::time_t nowEpoch();

/// 时间戳转 yyyy-MM-dd HH:mm:ss
std::string formatEpoch(std::time_t value);

/// 解析 yyyy-MM-dd HH:mm:ss，失败返回 0
std::time_t parseTime(const std::string& text);

/// 生成带前缀的唯一 ID，如 ALM-20260518103012-0001
std::string nextId(const std::string& prefix);

/// 读取全部非空行，文件不存在时返回空
std::vector<std::string> readLines(const std::string& path);

/// 覆盖写入全部行，自动创建父目录
bool writeLines(const std::string& path, const std::vector<std::string>& lines);

/// 追加一行，自动创建父目录
bool appendLine(const std::string& path, const std::string& line);

/// 确保目录存在，递归创建
bool ensureDirectory(const std::string& path);

/// 读取整个文本文件，失败返回空串
std::string readFile(const std::string& path);

/// 写入整个文本文件
bool writeFile(const std::string& path, const std::string& content);

}  // namespace storage
}  // namespace dip
