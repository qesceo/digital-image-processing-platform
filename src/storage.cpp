#include "dip/storage.h"

#include <atomic>
#include <cctype>
#include <fstream>
#include <iomanip>
#include <sstream>

#if defined(_WIN32)
#include <direct.h>
#else
#include <sys/stat.h>
#endif

namespace dip {
namespace storage {
namespace {

std::atomic<long> g_sequence{0};

std::string parentDirectory(const std::string& path) {
    const std::size_t pos = path.find_last_of("/\\");
    if (pos == std::string::npos) {
        return std::string(".");
    }
    return path.substr(0, pos);
}

}  // namespace

std::vector<std::string> split(const std::string& text, char separator) {
    std::vector<std::string> parts;
    std::string current;
    for (const char ch : text) {
        if (ch == separator) {
            parts.push_back(current);
            current.clear();
        } else {
            current.push_back(ch);
        }
    }
    parts.push_back(current);
    return parts;
}

std::string join(const std::vector<std::string>& parts, char separator) {
    std::string result;
    for (std::size_t i = 0; i < parts.size(); ++i) {
        if (i > 0) {
            result.push_back(separator);
        }
        result += parts[i];
    }
    return result;
}

std::string trim(const std::string& text) {
    std::size_t begin = 0;
    std::size_t end = text.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(text[begin])) != 0) {
        ++begin;
    }
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1])) != 0) {
        --end;
    }
    return text.substr(begin, end - begin);
}

std::string sanitize(const std::string& text) {
    std::string result = text;
    for (char& ch : result) {
        if (ch == '\t' || ch == '\n' || ch == '\r' || ch == '|') {
            ch = ' ';
        }
    }
    return result;
}

std::string now() {
    return formatEpoch(nowEpoch());
}

std::time_t nowEpoch() {
    return std::time(nullptr);
}

std::string formatEpoch(std::time_t value) {
    std::tm tmValue{};
#if defined(_WIN32)
    localtime_s(&tmValue, &value);
#else
    localtime_r(&value, &tmValue);
#endif
    char buffer[32] = {0};
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", &tmValue);
    return std::string(buffer);
}

std::time_t parseTime(const std::string& text) {
    std::tm tmValue{};
    std::istringstream iss(text);
    iss >> std::get_time(&tmValue, "%Y-%m-%d %H:%M:%S");
    if (iss.fail()) {
        return 0;
    }
    return std::mktime(&tmValue);
}

std::string nextId(const std::string& prefix) {
    std::tm tmValue{};
    const std::time_t nowValue = nowEpoch();
#if defined(_WIN32)
    localtime_s(&tmValue, &nowValue);
#else
    localtime_r(&nowValue, &tmValue);
#endif
    char buffer[16] = {0};
    std::strftime(buffer, sizeof(buffer), "%Y%m%d%H%M%S", &tmValue);
    const long seq = ++g_sequence;
    std::ostringstream oss;
    oss << prefix << "-" << buffer << "-";
    if (seq < 1000) {
        oss << "0";
    }
    if (seq < 100) {
        oss << "0";
    }
    if (seq < 10) {
        oss << "0";
    }
    oss << seq;
    return oss.str();
}

std::vector<std::string> readLines(const std::string& path) {
    std::vector<std::string> lines;
    std::ifstream in(path);
    if (!in) {
        return lines;
    }
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty()) {
            lines.push_back(line);
        }
    }
    return lines;
}

bool ensureDirectory(const std::string& path) {
    if (path.empty() || path == ".") {
        return true;
    }
    const std::string parent = parentDirectory(path);
    if (parent != path && parent != ".") {
        ensureDirectory(parent);
    }
#if defined(_WIN32)
    _mkdir(path.c_str());
#else
    mkdir(path.c_str(), 0755);
#endif
    return true;
}

bool writeLines(const std::string& path, const std::vector<std::string>& lines) {
    ensureDirectory(parentDirectory(path));
    std::ofstream out(path, std::ios::trunc);
    if (!out) {
        return false;
    }
    for (const std::string& line : lines) {
        out << line << "\n";
    }
    return static_cast<bool>(out);
}

bool appendLine(const std::string& path, const std::string& line) {
    ensureDirectory(parentDirectory(path));
    std::ofstream out(path, std::ios::app);
    if (!out) {
        return false;
    }
    out << line << "\n";
    return static_cast<bool>(out);
}

std::string readFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return std::string();
    }
    std::ostringstream oss;
    oss << in.rdbuf();
    return oss.str();
}

bool writeFile(const std::string& path, const std::string& content) {
    ensureDirectory(parentDirectory(path));
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        return false;
    }
    out << content;
    return static_cast<bool>(out);
}

}  // namespace storage
}  // namespace dip
