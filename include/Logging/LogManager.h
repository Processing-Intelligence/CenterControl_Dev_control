/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

/**
 * @file
 * @brief LogManager: named-logger registry. The CC::Log facade is a thin
 *        wrapper over this singleton.
 */

#pragma once

#include <map>
#include <memory>
#include <mutex>
#include <string>

#include "Logger.h"

namespace wolif {
namespace logging {

class LogManager {
public:
    static LogManager& instance();

    /// @brief Get or lazily create a named logger (created without sinks).
    std::shared_ptr<Logger> get(const std::string& name);

    /// @brief Create (or reconfigure) a logger with a console sink and a
    ///        daily file sink under @p dir. Idempotent: calling it again
    ///        replaces the sinks.
    std::shared_ptr<Logger> configure(const std::string& name,
                                      const std::string& dir,
                                      LogLevel level = LogLevel::Info);

    /// @brief Flush all loggers and drop the registry (for shutdown / tests).
    void shutdown();

private:
    LogManager() = default;

    std::mutex mtx_;
    std::map<std::string, std::shared_ptr<Logger>> loggers_;
};

} // namespace logging
} // namespace wolif
