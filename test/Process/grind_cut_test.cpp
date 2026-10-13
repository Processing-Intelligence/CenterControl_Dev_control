/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

#include <gtest/gtest.h>
#include "grind_unit.h"
#include "process_node.h"
#include "cut_unit.h"

#include <vector>
#include <string>


#include <gtest/gtest.h>
#include "grind_unit.h"
#include "process_node.h"
#include "cut_unit.h"

#include <vector>
#include <string>

using namespace wolif::process;

namespace {

struct CallLog {
    std::vector<std::string> calls;
    void add(const std::string& s) { calls.push_back(s); }
};

GrindDeps MakeGrindDepsOk(CallLog& log, int pwm = 50, int32_t prog = 4) {
    GrindDeps d;
    d.ip_ = "192.168.2.100";
    d.port_ = 502;
    d.settle_ms_ = 0;
    d.timeout_ms_ = 100;
    d.auto_motor_pwm_ = pwm;
    d.program_data_ = prog;

    d.open_func_ = [&](const std::string& ip, const int& port) {
        log.add("open:" + ip + ":" + std::to_string(port)); return true; };
    d.set_func_ = [&](const int& v) { log.add("set_func:" + std::to_string(v)); };
    d.set_pwm_ = [&](const int& v) { log.add("set_pwm:" + std::to_string(v)); };
    d.set_prog_func_ = [&](uint32_t v) { log.add("set_prog:" + std::to_string(v)); };
    d.set_error_func_ = [&](const int& v) { log.add("set_error:" + std::to_string(v)); };
    d.wait_func_state_ = [&](int s, int t) {
        log.add("wait_func_state:" + std::to_string(s)); return true; };
    d.set_flexiv_trig_ = [&](int v) { log.add("set_trig:" + std::to_string(v)); };
    d.force_set_flexiv_trig_ = [&](int v) { log.add("force_trig:" + std::to_string(v)); };
    d.wait_flexiv_state_ = [&](int s, int t) {
        log.add("wait_flexiv_state:" + std::to_string(s)); return true; };
    d.get_termination_signal_ = [&]() { log.add("get_term_sig"); return uint8_t{2}; };
    d.close_func_ = [&]() { log.add("close"); };
    d.is_run_func_ = [&]() { log.add("is_run"); return true; };
    d.sleep_func_ = [&](int ms) { log.add("sleep:" + std::to_string(ms)); };
    return d;
}

// ==================== GrindUnit ====================
TEST(GrindUnitTest, DefaultConstructedUnitFailsOnOpenDueToEmptyIp) {
    GrindUnit unit;   
    NodeResult r = unit.Run();
    EXPECT_FALSE(r.success);
    EXPECT_EQ(unit.GetState(), UnitState::FAILED);
    EXPECT_EQ(r.error_code, -1);
}

TEST(GrindUnitTest, RunSuccessSequence) {
    CallLog log;
    GrindUnit unit(MakeGrindDepsOk(log));
    NodeResult r = unit.Run();
    EXPECT_TRUE(r.success) << "error_code=" << r.error_code;
    EXPECT_EQ(unit.GetState(), UnitState::SUCCESS);
    std::vector<std::string> expected = {
        "open:192.168.2.100:502",
        "set_error:4",            // OpenConnection::post_execute 固定发 4
        "set_pwm:50",
        "set_prog:4",
        "set_trig:0",             // ActionNode: 先清 0
        "wait_flexiv_state:4",    // 等机器人进入磨削态
        "get_term_sig",           // 读终止信号
        "close",                  // 关闭连接
        "is_run",                 // 运行态判断
        "set_trig:0",             // post: 回写前清 0
        "sleep:500",
        "set_trig:2",             // sig_ret_=2 回写
        "wait_flexiv_state:0",    // Termination: 等状态回 0
        "set_prog:0",
        "set_func:0",
        "wait_func_state:0",
    };
    ASSERT_EQ(log.calls.size(), expected.size());
    for (size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(log.calls[i], expected[i]) << "at index " << i;
    }
}

TEST(GrindUnitTest, RunNotRunStateUsesForceTrig) {
    CallLog log;
    auto deps = MakeGrindDepsOk(log);
    deps.is_run_func_ = [&]() { log.add("is_run"); return false; };  // 非运行态
    GrindUnit unit(deps);
    NodeResult r = unit.Run();
    EXPECT_TRUE(r.success);

    // 非运行态 → 走 force_set_flexiv_trig_ 分支
    bool has_force = false;
    for (const auto& c : log.calls) if (c == "force_trig:0") has_force = true;
    EXPECT_TRUE(has_force);
}

TEST(GrindUnitTest, OpenFailureFailsUnit) {
    CallLog log;
    auto deps = MakeGrindDepsOk(log);
    deps.open_func_ = [&](const std::string&, const int&) {
        log.add("open"); return false; };
    GrindUnit unit(deps);
    NodeResult r = unit.Run();
    EXPECT_FALSE(r.success);
    EXPECT_EQ(r.error_code, -1);
    // open 失败后，后续配置节点不应执行
    bool saw_pwm = false;
    for (const auto& c : log.calls) if (c.rfind("set_pwm", 0) == 0) saw_pwm = true;
    EXPECT_FALSE(saw_pwm);
}

TEST(GrindUnitTest, ConfigMissingArgsFailsOnPre) {
    CallLog log;
    auto deps = MakeGrindDepsOk(log, /*pwm=*/50, /*prog=*/-1);  // program_data_=-1
    GrindUnit unit(deps);
    NodeResult r = unit.Run();
    EXPECT_FALSE(r.success);
    EXPECT_EQ(r.error_code, -1);
}

TEST(GrindUnitTest, FlexivWaitFailureFailsActionNode) {
    CallLog log;
    auto deps = MakeGrindDepsOk(log);
    deps.wait_flexiv_state_ = [&](int s, int t) {
        log.add("wait_flexiv_state:" + std::to_string(s)); return false; };
    GrindUnit unit(deps);
    NodeResult r = unit.Run();
    EXPECT_FALSE(r.success);
    // 失败发生在 ActionNode（等 4 态），终止信号节点不应执行
    bool saw_term = false;
    for (const auto& c : log.calls) if (c == "get_term_sig") saw_term = true;
    EXPECT_FALSE(saw_term);
}

// ==================== CutUnit ====================
CutDeps MakeCutDepsOk(CallLog& log, int32_t data = 0) {
    CutDeps d;
    d.ip_ = "192.168.2.100";
    d.port_ = 502;
    d.settle_ms_ = 0;
    d.timeout_ms_ = 100;
    d.data_ = data;

    d.open_conn_ = [&](const std::string& ip, const int& port) {
        log.add("open:" + ip + ":" + std::to_string(port)); return true; };
    d.set_func_ = [&](const int& v) { log.add("set_func:" + std::to_string(v)); };
    d.wait_func_state_ = [&](const int& s, const int& t) {
        log.add("wait_func_state:" + std::to_string(s)); return true; };
    d.set_prog_num_ = [&](int32_t v) { log.add("set_prog:" + std::to_string(v)); };
    d.set_flexiv_trig_ = [&](const int& v) { log.add("set_trig:" + std::to_string(v)); };
    d.wait_flexiv_state_ = [&](const int& s, const int& t) {
        log.add("wait_flexiv_state:" + std::to_string(s)); return true; };
    d.get_termination_signal_ = [&]() { log.add("get_term_sig"); return uint8_t{2}; };
    d.close_func_ = [&]() { log.add("close"); };
    d.is_run_func_ = [&]() { log.add("is_run"); return true; };
    d.force_set_flexiv_trig_ = [&](const int& v) { log.add("force_trig:" + std::to_string(v)); };
    return d;
}

TEST(CutUnitTest, RunSuccessSequenceWithDataZero) {
    CallLog log;
    CutUnit unit(MakeCutDepsOk(log, /*data=*/0));
    NodeResult r = unit.Run();
    EXPECT_TRUE(r.success) << "error_code=" << r.error_code;
    EXPECT_EQ(unit.GetState(), UnitState::SUCCESS);

    std::vector<std::string> expected = {
        "open:192.168.2.100:502",
        "set_func:5",
        "wait_func_state:5",
        "set_prog:0",
        "set_trig:0",
        "set_trig:5",
        "wait_flexiv_state:5",
        "get_term_sig",
        "close",
        "is_run",
        "set_trig:0",
        "set_trig:2",
        "wait_flexiv_state:0",
        "set_prog:0",
        "set_func:0",
        "wait_func_state:0",
    };
    ASSERT_EQ(log.calls.size(), expected.size());
    for (size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(log.calls[i], expected[i]) << "at index " << i;
    }
}

TEST(CutUnitTest, DISABLED_ProgramDataFiveShouldSucceed) {
    CallLog log;
    CutUnit unit(MakeCutDepsOk(log, /*data=*/5));
    NodeResult r = unit.Run();
    EXPECT_TRUE(r.success);
}

TEST(CutUnitTest, OpenFailureFailsUnit) {
    CallLog log;
    auto deps = MakeCutDepsOk(log);
    deps.open_conn_ = [&](const std::string&, const int&) {
        log.add("open"); return false; };
    CutUnit unit(deps);
    NodeResult r = unit.Run();
    EXPECT_FALSE(r.success);
}

TEST(CutUnitTest, FlexivStateWaitFailureFails) {
    CallLog log;
    auto deps = MakeCutDepsOk(log);
    deps.wait_flexiv_state_ = [&](const int& s, const int&) {
        log.add("wait_flexiv_state:" + std::to_string(s)); return false; };
    CutUnit unit(deps);
    NodeResult r = unit.Run();
    EXPECT_FALSE(r.success);
}

}  // namespace
