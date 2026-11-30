/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

/**
 * @file
 * @brief Logger: the composition root of the pipeline. A named logger holds
 *        a level filter and a list of Sinks (输出流); each Sink owns a
 *        Formatter (格式器) and renders LogRecords (内容).
 *
 * Message formatting is lazy: the text is built once per log call, and only
 * sinks whose level filter passes format + write the record. All log calls
 * are thread-safe; output order is serialized per logger.
 */

#pragma once

#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "Format.h"
#include "LogLevel.h"
#include "LogRecord.h"
#include "Sink.h"

namespace wolif {
namespace logging {

class Logger {
public:
    explicit Logger(std::string name, LogLevel level = LogLevel::Info);
    ~Logger();

    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;

    const std::string& name() const { return name_; }

    LogLevel level() const;
    void setLevel(LogLevel level);

    void addSink(std::shared_ptr<Sink> sink);
    void clearSinks();
    std::size_t sinkCount() const;

    /// @brief Flush all sinks (e.g. at shutdown).
    void flush();

    /// @brief Core logging entry with fmt-style "{}" formatting.
    template <typename... Args>
    void log(LogLevel lv, const char* fmt, Args&&... args) {
        if (!shouldLog(level(), lv)) return;
        logImpl(lv, format(fmt, std::forward<Args>(args)...));
    }

    void log(LogLevel lv, const std::string& message);

    template <typename... Args>
    void trace(const char* fmt, Args&&... args) {
        log(LogLevel::Trace, fmt, std::forward<Args>(args)...);
    }
    template <typename... Args>
    void debug(const char* fmt, Args&&... args) {
        log(LogLevel::Debug, fmt, std::forward<Args>(args)...);
    }
    template <typename... Args>
    void info(const char* fmt, Args&&... args) {
        log(LogLevel::Info, fmt, std::forward<Args>(args)...);
    }
    template <typename... Args>
    void warn(const char* fmt, Args&&... args) {
        log(LogLevel::Warn, fmt, std::forward<Args>(args)...);
    }
    template <typename... Args>
    void error(const char* fmt, Args&&... args) {
        log(LogLevel::Error, fmt, std::forward<Args>(args)...);
    }
    template <typename... Args>
    void critical(const char* fmt, Args&&... args) {
        log(LogLevel::Critical, fmt, std::forward<Args>(args)...);
    }

private:
    void logImpl(LogLevel lv, std::string message);

    std::string name_;
    LogLevel level_;
    std::vector<std::shared_ptr<Sink>> sinks_;
    mutable std::mutex mtx_;
};

} // namespace logging
} // namespace wolif
