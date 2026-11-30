/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

/**
 * @file
 * @brief LogRecord: the "content" that flows through the logger pipeline
 *        (logger -> sinks -> formatters).
 */

#pragma once

#include <chrono>
#include <string>

#include "LogLevel.h"

namespace wolif {
namespace logging {

/// @brief One log entry: everything a formatter needs to render a line.
struct LogRecord {
    std::chrono::system_clock::time_point timestamp = std::chrono::system_clock::now();
    LogLevel level = LogLevel::Info;   ///< severity
    std::string logger;                ///< name of the producing logger
    std::string message;               ///< already-formatted message text
};

} // namespace logging
} // namespace wolif
