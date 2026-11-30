/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

/**
 * @file
 * @brief Sink: where formatted log lines go (the "output stream" of the
 *        logger pipeline). Each sink owns a Formatter and an optional
 *        level filter.
 *
 * Concrete implementations:
 *   - ConsoleSink: stdout, ANSI-colored per level
 *   - FileSink:    RAII-managed ofstream, daily + optional size rotation
 */

#pragma once

#include <fstream>
#include <memory>
#include <mutex>
#include <string>

#include "Formatter.h"
#include "LogLevel.h"
#include "LogRecord.h"

namespace wolif {
namespace logging {

/// @brief Abstract output destination for log lines.
class Sink {
public:
    explicit Sink(LogLevel level = LogLevel::Trace);
    virtual ~Sink() = default;

    Sink(const Sink&) = delete;
    Sink& operator=(const Sink&) = delete;

    void setFormatter(std::shared_ptr<Formatter> formatter);
    std::shared_ptr<Formatter> formatter() const { return formatter_; }

    void setLevel(LogLevel level) { level_ = level; }
    LogLevel level() const { return level_; }

    /// @brief Level-filter, format and write a record. Thread-safe.
    void emit(const LogRecord& record);

    /// @brief Flush any buffered output to the underlying destination.
    virtual void flush() = 0;

protected:
    /// @brief Write one already-formatted line (no trailing newline).
    virtual void write(const std::string& line, LogLevel level) = 0;

    mutable std::mutex mtx_;  ///< serializes emit()/flush() per sink

private:
    LogLevel level_;
    std::shared_ptr<Formatter> formatter_;
};

/// @brief Writes to stdout, ANSI-colored per severity (disable via ctor flag).
class ConsoleSink : public Sink {
public:
    explicit ConsoleSink(bool color = true, LogLevel level = LogLevel::Trace);

    void flush() override;

protected:
    void write(const std::string& line, LogLevel level) override;

private:
    bool color_;
};

/// @brief File output with daily rotation and optional size-based rotation.
///
/// File layout (daily): <dir>/<basename>_YYYYMMDD.log
/// Size rotation renames the current file to .1, .2, ... up to max_backups
/// and starts a fresh file. The ofstream is opened once and kept open
/// (RAII) - no per-line open/close.
class FileSink : public Sink {
public:
    enum class FlushPolicy {
        OnError,  ///< flush on Error/Critical, plus every flush_interval lines
        Always,   ///< flush every line
    };

    struct Options {
        // NOTE: default member initializers inside a nested struct cannot be
        // used as a default argument before the enclosing class is complete,
        // so defaults live in an explicit default constructor instead.
        Options()
            : max_size_bytes(0),
              max_backups(5),
              flush(FlushPolicy::OnError),
              flush_interval(128) {}

        std::size_t max_size_bytes;  ///< 0 = no size rotation (daily only)
        unsigned max_backups;        ///< rotated files kept per day (>= 1)
        FlushPolicy flush;
        unsigned flush_interval;     ///< lines between flushes (OnError)
    };

    FileSink(std::string dir, std::string basename, Options options = {});
    ~FileSink() override;

    FileSink(const FileSink&) = delete;
    FileSink& operator=(const FileSink&) = delete;

    void flush() override;

    /// @brief Current on-disk file path (informational).
    std::string currentPath() const;

protected:
    void write(const std::string& line, LogLevel level) override;

private:
    std::string fileNameFor(const std::string& date) const;
    void openFile();      ///< create dirs (if needed) and open today's file
    void rotateBySize();  ///< shift backups and reopen a fresh file
    bool dateChanged() const;

    std::string dir_;
    std::string basename_;
    Options options_;
    std::ofstream stream_;
    std::string current_date_;       ///< YYYYMMDD of the open file
    std::size_t lines_since_flush_ = 0;
    bool failed_ = false;
    bool warned_ = false;
};

} // namespace logging
} // namespace wolif
