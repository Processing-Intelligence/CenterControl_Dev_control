/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

/**
 * @file
 * @brief Log severity levels. Numeric values intentionally match
 *        spdlog::level::level_enum so legacy call sites such as
 *        CC::Log::SetLevel(spdlog::level::level_enum(x)) convert cleanly.
 */

#pragma once

#include <string>

namespace wolif {
namespace logging {

enum class LogLevel : int {
    Trace    = 0,  ///< spdlog: trace
    Debug    = 1,  ///< spdlog: debug
    Info     = 2,  ///< spdlog: info
    Warn     = 3,  ///< spdlog: warn
    Error    = 4,  ///< spdlog: err
    Critical = 5,  ///< spdlog: critical
    Off      = 6,  ///< disable logging
};

/// @brief Lower-case level name (spdlog-compatible).
inline const char* levelToString(LogLevel lv) {
    switch (lv) {
        case LogLevel::Trace:    return "trace";
        case LogLevel::Debug:    return "debug";
        case LogLevel::Info:     return "info";
        case LogLevel::Warn:     return "warn";
        case LogLevel::Error:    return "error";
        case LogLevel::Critical: return "critical";
        case LogLevel::Off:      return "off";
    }
    return "unknown";
}

/// @brief True when a record of level @p lv passes the @p threshold filter.
inline bool shouldLog(LogLevel threshold, LogLevel lv) {
    return lv != LogLevel::Off && lv >= threshold;
}

} // namespace logging
} // namespace wolif
