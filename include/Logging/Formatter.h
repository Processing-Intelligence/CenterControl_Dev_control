/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

/**
 * @file
 * @brief Formatter: renders a LogRecord into text (the "formatter" of the
 *        logger pipeline). Concrete implementations:
 *          - PatternFormatter (spdlog-style pattern tokens)
 *          - JsonFormatter    (one JSON object per line)
 */

#pragma once

#include <string>

#include "LogRecord.h"

namespace wolif {
namespace logging {

/// @brief Abstract base: LogRecord -> text line.
class Formatter {
public:
    Formatter() = default;
    virtual ~Formatter() = default;

    Formatter(const Formatter&) = delete;
    Formatter& operator=(const Formatter&) = delete;

    virtual std::string format(const LogRecord& record) const = 0;
};

/// @brief spdlog-style pattern formatter.
///
/// Tokens:
///   %Y %m %d        year / month / day
///   %H %M %S        hour / minute / second
///   %e              milliseconds (3 digits)
///   %f              microseconds (6 digits)
///   %l              level name (lower-case)
///   %n              logger name
///   %t              thread id
///   %v              message
///   %%              literal '%'
///
/// Default pattern: "[%Y-%m-%d %H:%M:%S.%e] [%l] [%n] %v"
class PatternFormatter : public Formatter {
public:
    explicit PatternFormatter(std::string pattern = "[%Y-%m-%d %H:%M:%S.%e] [%l] [%n] %v");

    std::string format(const LogRecord& record) const override;

private:
    std::string pattern_;
};

/// @brief JSON-lines formatter: one self-contained JSON object per log line.
class JsonFormatter : public Formatter {
public:
    explicit JsonFormatter(bool pretty = false);

    std::string format(const LogRecord& record) const override;

private:
    bool pretty_;
};

} // namespace logging
} // namespace wolif
