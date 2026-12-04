#include "core/logger.h"

#include <cstdio>
#include <ctime>
#include <fstream>
#include <filesystem>

namespace pig {

namespace {

const char* levelTag(LogLevel lv) {
    switch (lv) {
        case LogLevel::Error: return "ERROR";
        case LogLevel::Warn:  return "WARN";
        case LogLevel::Info:  return "INFO";
        case LogLevel::Debug: return "DEBUG";
    }
    return "INFO";
}

std::string formatTimestamp() {
    std::time_t now = std::time(nullptr);
    std::tm tmBuf{};
#ifdef _WIN32
    localtime_s(&tmBuf, &now);
#else
    localtime_r(&now, &tmBuf);
#endif
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d %02d:%02d:%02d",
                  tmBuf.tm_year + 1900, tmBuf.tm_mon + 1, tmBuf.tm_mday,
                  tmBuf.tm_hour, tmBuf.tm_min, tmBuf.tm_sec);
    return std::string(buf);
}

} // namespace

Logger& Logger::instance() {
    static Logger inst;
    return inst;
}

void Logger::setLevel(LogLevel level) {
    std::lock_guard<std::mutex> lock(mutex_);
    level_ = level;
}

LogLevel Logger::level() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return level_;
}

void Logger::configureFile(const std::string& path, size_t maxBytes) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (path.empty()) {
        std::string().swap(filePath_);
    } else {
        filePath_ = path;
    }
    maxFileBytes_ = (maxBytes < 1024) ? 1024 : maxBytes;
}

void Logger::log(LogLevel lv, const char* module, const std::string& message) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (static_cast<int>(lv) > static_cast<int>(level_)) {
        return;
    }

    std::string line = "[" + formatTimestamp() + "][" + levelTag(lv) + "][" +
                       (module ? module : "core") + "] " + message;

    ring_.push_back(line);
    while (ring_.size() > kMaxRingEntries) {
        ring_.pop_front();
    }

    if (!filePath_.empty()) {
        writeFileLocked(line);
    }
}

std::vector<std::string> Logger::recentEntries() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return std::vector<std::string>(ring_.begin(), ring_.end());
}

void Logger::clearRing() {
    std::lock_guard<std::mutex> lock(mutex_);
    std::deque<std::string>().swap(ring_);
}

void Logger::rotateIfNeededLocked(size_t incomingBytes) {
    std::error_code ec;
    const auto sz = std::filesystem::file_size(filePath_, ec);
    if (ec) return;
    if (sz + incomingBytes <= maxFileBytes_) return;

    const std::string backupPath = filePath_ + ".1";
    std::filesystem::remove(backupPath, ec);
    std::filesystem::rename(filePath_, backupPath, ec);
    if (ec) {
        // 如果重命名失败则截断主文件，确保磁盘空间受限
        std::ofstream truncOut(filePath_, std::ios::binary | std::ios::trunc);
    }
}

void Logger::writeFileLocked(const std::string& line) {
    rotateIfNeededLocked(line.size() + 1);
    std::ofstream out(filePath_, std::ios::binary | std::ios::app);
    if (!out.is_open()) return;
    out.write(line.data(), static_cast<std::streamsize>(line.size()));
    out.put('\n');
}

} // namespace pig
