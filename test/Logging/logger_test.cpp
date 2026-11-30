/**
 * @file logger_test.cpp
 * @brief Unit tests for the logging subsystem: Format / Formatter / Sink /
 *        Logger / LogManager and the CC::Log facade.
 */
#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <unistd.h>
#include <vector>

#include "Logging/Logger.h"
#include "Logging/LogManager.h"
#include "cc_log.h"

using namespace wolif::logging;

namespace {

std::string makeTempDir() {
    const std::string d =
        (std::filesystem::temp_directory_path() /
         ("cc_log_test_" + std::to_string(::getpid()))).string();
    std::filesystem::create_directories(d);
    return d;
}

std::string readFile(const std::string& path) {
    std::ifstream in(path);
    return std::string((std::istreambuf_iterator<char>(in)),
                       std::istreambuf_iterator<char>());
}

std::vector<std::string> filesIn(const std::string& dir, const std::string& prefix) {
    std::vector<std::string> out;
    for (const auto& e : std::filesystem::directory_iterator(dir)) {
        if (e.is_regular_file() &&
            e.path().filename().string().rfind(prefix, 0) == 0) {
            out.push_back(e.path().string());
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

LogRecord makeRecord(LogLevel lv, const std::string& msg,
                     const std::string& logger = "test") {
    LogRecord r;
    r.level = lv;
    r.logger = logger;
    r.message = msg;
    return r;
}

} // namespace

TEST(FormatTest, Placeholders) {
    EXPECT_EQ(format("a {} b {}", 1, std::string("x")), "a 1 b x");
    EXPECT_EQ(format("{} + {} = {}", 1, 2, 3), "1 + 2 = 3");
    EXPECT_EQ(format("pi = {}", 1.5), "pi = 1.5");
    EXPECT_EQ(format("pi = {}", 3.14), "pi = 3.14");
    EXPECT_EQ(format("neg = {}", -0.25), "neg = -0.25");
    EXPECT_EQ(format("flag = {}", true), "flag = true");
    EXPECT_EQ(format("msg: \"{}\"", "hello"), "msg: \"hello\"");
    EXPECT_EQ(format("{{literal}} {} {", 7), "{literal} 7 {");
    EXPECT_EQ(format("no args"), "no args");
    EXPECT_EQ(format("too few {}", 1, 2), "too few 1");     // extra args ignored
    EXPECT_EQ(format("too many {} {}", 1), "too many 1 {}"); // missing stays
}

TEST(FormatterTest, Pattern) {
    PatternFormatter f;
    const std::string line = f.format(makeRecord(LogLevel::Info, "hello logger", "ut"));
    EXPECT_EQ(line.front(), '[');  // timestamp prefix
    EXPECT_NE(line.find("[info]"), std::string::npos);
    EXPECT_NE(line.find("[ut]"), std::string::npos);
    EXPECT_NE(line.find("hello logger"), std::string::npos);
}

TEST(FormatterTest, Json) {
    JsonFormatter jf;
    const std::string line = jf.format(makeRecord(LogLevel::Warn, "say \"hi\"", "ut"));
    EXPECT_NE(line.find("\"level\":\"warn\""), std::string::npos);
    EXPECT_NE(line.find("say \\\"hi\\\""), std::string::npos);
}

TEST(FileSinkTest, WritesToDisk) {
    const std::string dir = makeTempDir();
    auto sink = std::make_shared<FileSink>(dir, "unit");
    sink->emit(makeRecord(LogLevel::Info, "disk line one"));
    sink->emit(makeRecord(LogLevel::Error, "disk line two"));
    sink->flush();
    const auto files = filesIn(dir, "unit_");
    ASSERT_EQ(files.size(), 1u);
    const std::string content = readFile(files[0]);
    EXPECT_NE(content.find("disk line one"), std::string::npos);
    EXPECT_NE(content.find("disk line two"), std::string::npos);
    EXPECT_NE(content.find("error"), std::string::npos);
}

TEST(FileSinkTest, AppendsAcrossInstances) {
    const std::string dir = makeTempDir();
    {
        auto sink = std::make_shared<FileSink>(dir, "app");
        sink->emit(makeRecord(LogLevel::Info, "first session"));
    }
    {
        auto sink = std::make_shared<FileSink>(dir, "app");
        sink->emit(makeRecord(LogLevel::Info, "second session"));
        sink->flush();
    }
    const auto files = filesIn(dir, "app_");
    ASSERT_EQ(files.size(), 1u);
    const std::string content = readFile(files[0]);
    EXPECT_NE(content.find("first session"), std::string::npos);
    EXPECT_NE(content.find("second session"), std::string::npos);
}

TEST(LoggerTest, LevelFilter) {
    const std::string dir = makeTempDir();
    auto logger = std::make_shared<Logger>("lvl", LogLevel::Warn);
    logger->addSink(std::make_shared<FileSink>(dir, "lvl"));
    logger->info("should be filtered {}", 1);
    logger->warn("kept warning");
    logger->error("kept error");
    logger->flush();
    const auto files = filesIn(dir, "lvl_");
    ASSERT_EQ(files.size(), 1u);
    const std::string content = readFile(files[0]);
    EXPECT_EQ(content.find("should be filtered"), std::string::npos);
    EXPECT_NE(content.find("kept warning"), std::string::npos);
    EXPECT_NE(content.find("kept error"), std::string::npos);
}

TEST(LoggerTest, ThreadSafety) {
    const std::string dir = makeTempDir();
    auto logger = std::make_shared<Logger>("thread", LogLevel::Debug);
    logger->addSink(std::make_shared<FileSink>(dir, "thread"));
    constexpr int kThreads = 8;
    constexpr int kLines = 200;
    std::vector<std::thread> pool;
    for (int t = 0; t < kThreads; ++t) {
        pool.emplace_back([logger, t] {
            for (int i = 0; i < kLines; ++i) {
                logger->debug("t{} i{}", t, i);
            }
        });
    }
    for (auto& th : pool) th.join();
    logger->flush();
    const auto files = filesIn(dir, "thread_");
    ASSERT_EQ(files.size(), 1u);
    const std::string content = readFile(files[0]);
    int lines = 0;
    for (char c : content) {
        if (c == '\n') ++lines;
    }
    EXPECT_EQ(lines, kThreads * kLines);
}

TEST(FileSinkTest, SizeRotation) {
    const std::string dir = makeTempDir();
    FileSink::Options opts;
    opts.max_size_bytes = 1024;
    opts.max_backups = 3;
    auto logger = std::make_shared<Logger>("rot", LogLevel::Info);
    logger->addSink(std::make_shared<FileSink>(dir, "rot", opts));
    for (int i = 0; i < 300; ++i) {
        logger->info("rotation line number {} padding padding padding padding", i);
    }
    logger->flush();
    const auto files = filesIn(dir, "rot_");
    EXPECT_GE(files.size(), 2u);  // base + at least one backup
    EXPECT_LE(files.size(), 4u);  // base + max_backups
}

TEST(FileSinkTest, JsonFile) {
    const std::string dir = makeTempDir();
    auto sink = std::make_shared<FileSink>(dir, "json");
    sink->setFormatter(std::make_shared<JsonFormatter>());
    sink->emit(makeRecord(LogLevel::Info, "json line"));
    sink->flush();
    const auto files = filesIn(dir, "json_");
    ASSERT_EQ(files.size(), 1u);
    const std::string content = readFile(files[0]);
    EXPECT_EQ(content.front(), '{');
    EXPECT_NE(content.find("\"msg\":\"json line\""), std::string::npos);
}

TEST(FacadeTest, CCLogWritesFile) {
    const std::string dir = makeTempDir();
    CC::Log::InitLog("facade", dir);
    CC::Log::SetLevel(spdlog::level::level_enum::info);
    CC::Log::Info("facade info {}", 42);
    CC::Log::Warn("facade warning");
    CC::Log::Error("facade error");
    CC::Log::Flush();
    const auto files = filesIn(dir, "facade_");
    ASSERT_EQ(files.size(), 1u);
    const std::string content = readFile(files[0]);
    EXPECT_NE(content.find("facade info 42"), std::string::npos);
    EXPECT_NE(content.find("facade warning"), std::string::npos);
    EXPECT_NE(content.find("facade error"), std::string::npos);
    LogManager::instance().shutdown();
}

TEST(FacadeTest, LevelFilterViaFacade) {
    const std::string dir = makeTempDir();
    CC::Log::InitLog("facade2", dir);
    CC::Log::SetLevel(spdlog::level::level_enum::warn);
    CC::Log::Debug("hidden debug");
    CC::Log::Info("hidden info");
    CC::Log::Warn("visible warn");
    CC::Log::Flush();
    const auto files = filesIn(dir, "facade2_");
    ASSERT_EQ(files.size(), 1u);
    const std::string content = readFile(files[0]);
    EXPECT_EQ(content.find("hidden debug"), std::string::npos);
    EXPECT_EQ(content.find("hidden info"), std::string::npos);
    EXPECT_NE(content.find("visible warn"), std::string::npos);
    LogManager::instance().shutdown();
}
