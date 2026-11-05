#pragma once
#include <string>
#include <vector>
#include <mutex>
#include <iostream>

namespace clo3d {

enum class LogLevel { INFO, WARNING, ERR, DEBUG };

struct LogEntry {
    LogLevel level;
    std::string message;
    std::string requestId;
};

class Logger {
public:
    static Logger& instance() {
        static Logger inst;
        return inst;
    }

    void log(LogLevel level, const std::string& msg, const std::string& reqId = "") {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_logs.push_back({level, msg, reqId});
        std::cout << "[LOG] " << msg << std::endl;
    }

    const std::vector<LogEntry>& getLogs() const { return m_logs; }

private:
    std::vector<LogEntry> m_logs;
    mutable std::mutex m_mutex;
};

} // namespace clo3d
