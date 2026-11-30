/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

/**
 * @file
 * @brief Implementation of the logging core: formatters, sinks, logger,
 *        manager. Composition: Logger holds Sinks (输出流), each Sink owns a
 *        Formatter (格式器) and renders LogRecords (内容).
 */

#include "Logging/Logger.h"
#include "Logging/LogManager.h"

#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <thread>
#include <utility>

namespace wolif {
namespace logging {

namespace {

struct TimeParts {
    std::tm tm{};
    int millis = 0;
    int micros = 0;
};

TimeParts splitTime(const std::chrono::system_clock::time_point& tp) {
    TimeParts p;
    const auto us =
        std::chrono::duration_cast<std::chrono::microseconds>(tp.time_since_epoch()).count();
    const std::time_t secs = static_cast<std::time_t>(us / 1000000);
    localtime_r(&secs, &p.tm);
    p.millis = static_cast<int>((us % 1000000) / 1000);
    p.micros = static_cast<int>(us % 1000000);
    return p;
}

std::string timeToken(const TimeParts& p, char spec) {
    char buf[64] = {0};
    switch (spec) {
        case 'Y': std::strftime(buf, sizeof(buf), "%Y", &p.tm); break;
        case 'm': std::strftime(buf, sizeof(buf), "%m", &p.tm); break;
        case 'd': std::strftime(buf, sizeof(buf), "%d", &p.tm); break;
        case 'H': std::strftime(buf, sizeof(buf), "%H", &p.tm); break;
        case 'M': std::strftime(buf, sizeof(buf), "%M", &p.tm); break;
        case 'S': std::strftime(buf, sizeof(buf), "%S", &p.tm); break;
        case 'e': std::snprintf(buf, sizeof(buf), "%03d", p.millis); break;
        case 'f': std::snprintf(buf, sizeof(buf), "%06d", p.micros); break;
        default:  return {};
    }
    return std::string(buf);
}

std::string dateStamp(const std::chrono::system_clock::time_point& tp) {
    const TimeParts p = splitTime(tp);
    return timeToken(p, 'Y') + timeToken(p, 'm') + timeToken(p, 'd');
}

std::string timeText(const std::chrono::system_clock::time_point& tp) {
    const TimeParts p = splitTime(tp);
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%s-%s-%s %s:%s:%s.%03d",
                  timeToken(p, 'Y').c_str(), timeToken(p, 'm').c_str(),
                  timeToken(p, 'd').c_str(), timeToken(p, 'H').c_str(),
                  timeToken(p, 'M').c_str(), timeToken(p, 'S').c_str(), p.millis);
    return std::string(buf);
}

const char* ansiColor(LogLevel level) {
    switch (level) {
        case LogLevel::Trace:    return "90";
        case LogLevel::Debug:    return "36";
        case LogLevel::Info:     return "32";
        case LogLevel::Warn:     return "33";
        case LogLevel::Error:    return "31";
        case LogLevel::Critical: return "31;1";
        default:                 return "0";
    }
}

std::string jsonEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x",
                                  static_cast<unsigned>(static_cast<unsigned char>(c)));
                    out += buf;
                } else {
                    out += c;
                }
        }
    }
    return out;
}

} // namespace

// ---------------------------------------------------------------------------
// Formatters
// ---------------------------------------------------------------------------

PatternFormatter::PatternFormatter(std::string pattern) : pattern_(std::move(pattern)) {}

std::string PatternFormatter::format(const LogRecord& record) const {
    std::string out;
    out.reserve(pattern_.size() + 64);
    const TimeParts p = splitTime(record.timestamp);
    for (std::size_t i = 0; i < pattern_.size(); ++i) {
        const char c = pattern_[i];
        if (c != '%' || i + 1 >= pattern_.size()) {
            out += c;
            continue;
        }
        const char spec = pattern_[++i];
        switch (spec) {
            case '%': out += '%'; break;
            case 'l': out += levelToString(record.level); break;
            case 'n': out += record.logger; break;
            case 'v': out += record.message; break;
            case 't': {
                std::ostringstream oss;
                oss << std::this_thread::get_id();
                out += oss.str();
                break;
            }
            default:
                out += timeToken(p, spec);
                break;
        }
    }
    return out;
}

JsonFormatter::JsonFormatter(bool pretty) : pretty_(pretty) {}

std::string JsonFormatter::format(const LogRecord& record) const {
    std::ostringstream oss;
    if (pretty_) {
        oss << "{\n"
            << "  \"time\": \"" << timeText(record.timestamp) << "\",\n"
            << "  \"level\": \"" << levelToString(record.level) << "\",\n"
            << "  \"logger\": \"" << jsonEscape(record.logger) << "\",\n"
            << "  \"msg\": \"" << jsonEscape(record.message) << "\"\n"
            << "}";
    } else {
        oss << "{\"time\":\"" << timeText(record.timestamp)
            << "\",\"level\":\"" << levelToString(record.level)
            << "\",\"logger\":\"" << jsonEscape(record.logger)
            << "\",\"msg\":\"" << jsonEscape(record.message) << "\"}";
    }
    return oss.str();
}

// ---------------------------------------------------------------------------
// Sinks
// ---------------------------------------------------------------------------

Sink::Sink(LogLevel level)
    : level_(level), formatter_(std::make_shared<PatternFormatter>()) {}

void Sink::setFormatter(std::shared_ptr<Formatter> formatter) {
    formatter_ = formatter ? std::move(formatter) : std::make_shared<PatternFormatter>();
}

void Sink::emit(const LogRecord& record) {
    if (!shouldLog(level_, record.level)) return;
    std::lock_guard<std::mutex> lock(mtx_);
    const std::string line = formatter_ ? formatter_->format(record) : record.message;
    write(line, record.level);
}

ConsoleSink::ConsoleSink(bool color, LogLevel level) : Sink(level), color_(color) {}

void ConsoleSink::write(const std::string& line, LogLevel level) {
    if (color_) {
        std::cout << "\033[" << ansiColor(level) << "m" << line << "\033[0m\n";
    } else {
        std::cout << line << '\n';
    }
    std::cout.flush();
}

void ConsoleSink::flush() {
    std::lock_guard<std::mutex> lock(mtx_);
    std::cout.flush();
}

FileSink::FileSink(std::string dir, std::string basename, Options options)
    : Sink(LogLevel::Trace),
      dir_(std::move(dir)),
      basename_(std::move(basename)),
      options_(options) {
    if (options_.max_backups == 0) options_.max_backups = 1;
    if (dir_.empty()) dir_ = ".";
    openFile();
}

FileSink::~FileSink() {
    std::lock_guard<std::mutex> lock(mtx_);
    if (stream_.is_open()) {
        stream_.flush();
        stream_.close();
    }
}

std::string FileSink::fileNameFor(const std::string& date) const {
    return basename_ + "_" + date + ".log";
}

void FileSink::openFile() {
    const std::string date = dateStamp(std::chrono::system_clock::now());
    current_date_ = date;
    const std::filesystem::path file = std::filesystem::path(dir_) / fileNameFor(date);
    std::error_code ec;
    std::filesystem::create_directories(dir_, ec);
    if (ec) {
        failed_ = true;
        if (!warned_) {
            warned_ = true;
            std::cerr << "[logging] FileSink: cannot create directory: " << dir_
                      << " (" << ec.message() << ")" << std::endl;
        }
        return;
    }
    stream_.open(file, std::ios::app);
    if (!stream_.is_open()) {
        failed_ = true;
        if (!warned_) {
            warned_ = true;
            std::cerr << "[logging] FileSink: cannot open log file: " << file.string()
                      << std::endl;
        }
    }
}

bool FileSink::dateChanged() const {
    return dateStamp(std::chrono::system_clock::now()) != current_date_;
}

void FileSink::rotateBySize() {
    if (!stream_.is_open()) return;
    stream_.close();
    const std::string base =
        (std::filesystem::path(dir_) / fileNameFor(current_date_)).string();
    std::error_code ec;
    for (unsigned i = options_.max_backups; i >= 2; --i) {
        const std::string from = base + "." + std::to_string(i - 1);
        if (std::filesystem::exists(from, ec)) {
            std::filesystem::rename(from, base + "." + std::to_string(i), ec);
        }
    }
    if (std::filesystem::exists(base + ".1", ec)) {
        std::filesystem::remove(base + ".1", ec);
    }
    std::filesystem::rename(base, base + ".1", ec);
    failed_ = false;
    openFile();
}

void FileSink::write(const std::string& line, LogLevel level) {
    if (failed_) return;
    if (!stream_.is_open() || dateChanged()) {
        failed_ = false;  // allow retry (e.g. directory appeared / day rolled)
        openFile();
    }
    if (failed_) return;
    if (options_.max_size_bytes > 0 &&
        stream_.tellp() >= static_cast<std::streamoff>(options_.max_size_bytes)) {
        rotateBySize();
        if (failed_) return;
    }
    stream_ << line << '\n';
    ++lines_since_flush_;
    if (options_.flush == FlushPolicy::Always || level >= LogLevel::Error ||
        lines_since_flush_ >= options_.flush_interval) {
        stream_.flush();
        lines_since_flush_ = 0;
    }
}

void FileSink::flush() {
    std::lock_guard<std::mutex> lock(mtx_);
    if (stream_.is_open()) stream_.flush();
}

std::string FileSink::currentPath() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return (std::filesystem::path(dir_) / fileNameFor(current_date_)).string();
}

// ---------------------------------------------------------------------------
// Logger
// ---------------------------------------------------------------------------

Logger::Logger(std::string name, LogLevel level)
    : name_(std::move(name)), level_(level) {}

Logger::~Logger() = default;

LogLevel Logger::level() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return level_;
}

void Logger::setLevel(LogLevel level) {
    std::lock_guard<std::mutex> lock(mtx_);
    level_ = level;
}

void Logger::addSink(std::shared_ptr<Sink> sink) {
    if (!sink) return;
    std::lock_guard<std::mutex> lock(mtx_);
    sinks_.push_back(std::move(sink));
}

void Logger::clearSinks() {
    std::lock_guard<std::mutex> lock(mtx_);
    sinks_.clear();
}

std::size_t Logger::sinkCount() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return sinks_.size();
}

void Logger::log(LogLevel lv, const std::string& message) {
    logImpl(lv, message);
}

void Logger::logImpl(LogLevel lv, std::string message) {
    std::lock_guard<std::mutex> lock(mtx_);
    if (!shouldLog(level_, lv)) return;
    LogRecord record;
    record.timestamp = std::chrono::system_clock::now();
    record.level = lv;
    record.logger = name_;
    record.message = std::move(message);
    for (const auto& sink : sinks_) {
        sink->emit(record);
    }
}

void Logger::flush() {
    std::vector<std::shared_ptr<Sink>> snapshot;
    {
        std::lock_guard<std::mutex> lock(mtx_);
        snapshot = sinks_;
    }
    for (const auto& sink : snapshot) {
        sink->flush();
    }
}

// ---------------------------------------------------------------------------
// LogManager
// ---------------------------------------------------------------------------

LogManager& LogManager::instance() {
    static LogManager mgr;
    return mgr;
}

std::shared_ptr<Logger> LogManager::get(const std::string& name) {
    std::lock_guard<std::mutex> lock(mtx_);
    auto it = loggers_.find(name);
    if (it != loggers_.end()) return it->second;
    auto logger = std::make_shared<Logger>(name, LogLevel::Info);
    loggers_[name] = logger;
    return logger;
}

std::shared_ptr<Logger> LogManager::configure(const std::string& name,
                                              const std::string& dir,
                                              LogLevel level) {
    std::lock_guard<std::mutex> lock(mtx_);
    auto it = loggers_.find(name);
    std::shared_ptr<Logger> logger;
    if (it != loggers_.end()) {
        logger = it->second;
        logger->clearSinks();
    } else {
        logger = std::make_shared<Logger>(name, level);
        loggers_[name] = logger;
    }
    logger->setLevel(level);
    logger->addSink(std::make_shared<ConsoleSink>(true));
    logger->addSink(std::make_shared<FileSink>(dir, name));
    return logger;
}

void LogManager::shutdown() {
    std::map<std::string, std::shared_ptr<Logger>> snapshot;
    {
        std::lock_guard<std::mutex> lock(mtx_);
        snapshot.swap(loggers_);
    }
    for (const auto& kv : snapshot) {
        kv.second->flush();
    }
}

} // namespace logging
} // namespace wolif
