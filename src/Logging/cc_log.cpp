/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

/**
 * @file
 * @brief CC::Log facade implementation: delegates to LogManager's
 *        "CenterControl" logger.
 */

#include "cc_log.h"

#include "Logging/LogManager.h"

namespace CC {

namespace {

// Name of the facade's default logger; "CenterControl" until InitLog
// overrides it. InitLog(name, dir) makes @p name the default.
std::string& defaultLoggerName() {
    static std::string name = "CenterControl";
    return name;
}

} // namespace

wolif::logging::Logger& Log::defaultLogger() {
    return *wolif::logging::LogManager::instance().get(defaultLoggerName());
}

void Log::InitLog(const std::string& name, const std::string& dir) {
    defaultLoggerName() = name;
    wolif::logging::LogManager::instance().configure(name, dir);
}

void Log::SetLevel(spdlog::level::level_enum level) {
    defaultLogger().setLevel(static_cast<wolif::logging::LogLevel>(level));
}

spdlog::level::level_enum Log::GetLevel() {
    return static_cast<spdlog::level::level_enum>(defaultLogger().level());
}

void Log::Flush() {
    defaultLogger().flush();
}

} // namespace CC
