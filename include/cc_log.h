/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

/**
 * @file
 * @brief CC::Log facade - the static logging interface used by the legacy
 *        control layer (CenterControlInterface.cpp calls CC::Log::InitLog /
 *        SetLevel / Trace / Debug / Info / Warn / Error ...).
 *
 * The level is accepted as spdlog::level::level_enum for source
 * compatibility. If real spdlog is available on the include path it is used
 * as-is; otherwise a minimal compatible enum is provided (values match
 * upstream: trace=0 ... critical=5, off=6).
 */

#pragma once

#include <string>
#include <utility>

#include "Logging/Logger.h"

#if defined(__has_include)
#  if __has_include(<spdlog/spdlog.h>)
#    include <spdlog/spdlog.h>
#  else
namespace spdlog {
namespace level {
enum class level_enum : int {
    trace    = 0,
    debug    = 1,
    info     = 2,
    warn     = 3,
    err      = 4,
    critical = 5,
    off      = 6,
};
} // namespace level
} // namespace spdlog
#  endif
#else
namespace spdlog {
namespace level {
enum class level_enum : int {
    trace    = 0,
    debug    = 1,
    info     = 2,
    warn     = 3,
    err      = 4,
    critical = 5,
    off      = 6,
};
} // namespace level
} // namespace spdlog
#endif

namespace CC {

/// @brief Static facade over wolif::logging (console + daily file sink).
class Log {
public:
    /// @brief Initialise the default logger: console sink + file sink under
    ///        @p dir. Call once before the first log call.
    static void InitLog(const std::string& name, const std::string& dir);

    /// @brief Set the default logger's severity threshold.
    static void SetLevel(spdlog::level::level_enum level);
    static spdlog::level::level_enum GetLevel();

    /// @brief Flush all sinks (call at shutdown to make sure logs hit disk).
    static void Flush();

    template <typename... Args>
    static void Trace(const char* fmt, Args&&... args) {
        defaultLogger().trace(fmt, std::forward<Args>(args)...);
    }
    template <typename... Args>
    static void Debug(const char* fmt, Args&&... args) {
        defaultLogger().debug(fmt, std::forward<Args>(args)...);
    }
    template <typename... Args>
    static void Info(const char* fmt, Args&&... args) {
        defaultLogger().info(fmt, std::forward<Args>(args)...);
    }
    template <typename... Args>
    static void Warn(const char* fmt, Args&&... args) {
        defaultLogger().warn(fmt, std::forward<Args>(args)...);
    }
    template <typename... Args>
    static void Error(const char* fmt, Args&&... args) {
        defaultLogger().error(fmt, std::forward<Args>(args)...);
    }
    /// @brief Fatal == Critical (spdlog naming).
    template <typename... Args>
    static void Fatal(const char* fmt, Args&&... args) {
        defaultLogger().critical(fmt, std::forward<Args>(args)...);
    }
    template <typename... Args>
    static void Critical(const char* fmt, Args&&... args) {
        defaultLogger().critical(fmt, std::forward<Args>(args)...);
    }

private:
    /// @brief The named logger managed by LogManager ("CenterControl").
    static wolif::logging::Logger& defaultLogger();
};

} // namespace CC
