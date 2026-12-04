#pragma once
#include <cstddef>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

namespace pig {

enum class LogLevel : int {
    Error = 0,
    Warn  = 1,
    Info  = 2,
    Debug = 3
};

class Logger {
public:
    static constexpr size_t kMaxRingEntries = 512;
    static constexpr size_t kDefaultMaxFileBytes = 2 * 1024 * 1024; // 2 MB

    static Logger& instance();

    void setLevel(LogLevel level);
    LogLevel level() const;

    // 传空字符串关闭文件落盘，仅保留内存环形缓冲
    void configureFile(const std::string& path, size_t maxBytes = kDefaultMaxFileBytes);
    void log(LogLevel level, const char* module, const std::string& message);

    std::vector<std::string> recentEntries() const;
    void clearRing();

private:
    Logger() = default;
    void writeFileLocked(const std::string& line);
    void rotateIfNeededLocked(size_t incomingBytes);

    mutable std::mutex mutex_;
    LogLevel level_ = LogLevel::Warn;
    std::string filePath_;
    size_t maxFileBytes_ = kDefaultMaxFileBytes;
    std::deque<std::string> ring_;
};

#define PIG_LOG_ERROR(mod, msg) ::pig::Logger::instance().log(::pig::LogLevel::Error, (mod), (msg))
#define PIG_LOG_WARN(mod, msg)  ::pig::Logger::instance().log(::pig::LogLevel::Warn,  (mod), (msg))
#define PIG_LOG_INFO(mod, msg)  ::pig::Logger::instance().log(::pig::LogLevel::Info,  (mod), (msg))
#define PIG_LOG_DEBUG(mod, msg) ::pig::Logger::instance().log(::pig::LogLevel::Debug, (mod), (msg))

} // namespace pig
