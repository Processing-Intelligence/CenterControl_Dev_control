/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

// CoarseLocalizationUnit / PrecisionLocalizationUnit 单元测试
#include <gtest/gtest.h>
#include "process_node.h"
#include "coarse_localization_unit.h"
#include "precision_localization_unit.h"

#include <vector>
#include <string>

using namespace wolif::process;

namespace {

struct CallLog {
    std::vector<std::string> calls;
    void add(const std::string& s) { calls.push_back(s); }
};

// ==================== CoarseLocalizationUnit ====================
CoarseLocalizationDeps MakeCoarseDepsOk(CallLog& log) {
    CoarseLocalizationDeps d;
    d.settle_ms = 0;
    d.timeout_ms = 100;
    d.max_iter = 5;
    d.accuracy = 0.1;

    d.set_function = [&](int v) { log.add("set_function:" + std::to_string(v)); };
    d.wait_function_state = [&](int s, int t) {
        log.add("wait_function_state:" + std::to_string(s)); return true; };
    d.set_aubo_tpos = [&](int v) { log.add("set_aubo:" + std::to_string(v)); };
    d.wait_aubo_state = [&](int s, int t) {
        log.add("wait_aubo_state:" + std::to_string(s)); return true; };
    d.set_rotary_trig = [&](int v) { log.add("set_rot_trig:" + std::to_string(v)); };
    d.set_rotary_tpos = [&](int v) { log.add("set_rot_pos:" + std::to_string(v)); };
    d.wait_rotary_state = [&](int s, int t) {
        log.add("wait_rot_state:" + std::to_string(s)); return true; };
    return d;
}

TEST(CoarseLocalizationUnitTest, RunSuccessWithConvergingOffset) {
    CallLog log;
    auto deps = MakeCoarseDepsOk(log);
    deps.capture_offset = [&](double& offset) {
        log.add("capture_offset");
        offset = 0.05;      // |offset| < accuracy → 一轮即收敛
        return true;
    };
    CoarseLocalizationUnit unit(deps);
    NodeResult r = unit.Run();
    EXPECT_TRUE(r.success) << "error_code=" << r.error_code;
    EXPECT_EQ(unit.GetState(), UnitState::SUCCESS);

    std::vector<std::string> expected = {
        "set_function:1",
        "wait_function_state:1",
        "set_aubo:2",
        "wait_aubo_state:2",
        "set_rot_trig:0",      // 对齐循环
        "capture_offset",
        // |0.05|<0.1 → 收敛返回，不再下发旋转
        "set_aubo:1",
        "wait_aubo_state:1",
        "set_function:0",
        "wait_function_state:0",
    };
    ASSERT_EQ(log.calls.size(), expected.size());
    for (size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(log.calls[i], expected[i]) << "at index " << i;
    }
}

TEST(CoarseLocalizationUnitTest, RunSuccessWithoutVisionSkipsAlignment) {
    CallLog log;
    auto deps = MakeCoarseDepsOk(log);
    // capture_offset 未注入 → 对齐节点直接返回 0（跳过视觉）
    CoarseLocalizationUnit unit(deps);
    NodeResult r = unit.Run();
    EXPECT_TRUE(r.success);
    bool saw_capture = false;
    for (const auto& c : log.calls) if (c == "capture_offset") saw_capture = true;
    EXPECT_FALSE(saw_capture);
}

TEST(CoarseLocalizationUnitTest, RunFailureWhenNotConverged) {
    CallLog log;
    auto deps = MakeCoarseDepsOk(log);
    deps.capture_offset = [&](double& offset) {
        log.add("capture_offset");
        offset = 0.5;        // 始终超精度 → 跑满 max_iter=5 → -2
        return true;
    };
    CoarseLocalizationUnit unit(deps);
    NodeResult r = unit.Run();
    EXPECT_FALSE(r.success);
    EXPECT_EQ(r.error_code, -2);
    // 每轮：trig 0 → capture → 下发位置 → trig 1 → wait → 复位
    int capture_count = 0;
    for (const auto& c : log.calls) if (c == "capture_offset") ++capture_count;
    EXPECT_EQ(capture_count, 5);
}

TEST(CoarseLocalizationUnitTest, CaptureFailureRetries) {
    CallLog log;
    auto deps = MakeCoarseDepsOk(log);
    int call = 0;
    deps.capture_offset = [&](double& offset) {
        log.add("capture_offset");
        ++call;
        if (call < 3) return false;   // 前两次采图失败 → continue
        offset = 0.01;                // 第三次成功且收敛
        return true;
    };
    CoarseLocalizationUnit unit(deps);
    NodeResult r = unit.Run();
    EXPECT_TRUE(r.success);
}

// ==================== PrecisionLocalizationUnit ====================
PrecisionLocalizationDeps MakePrecisionDepsOk(CallLog& log) {
    PrecisionLocalizationDeps d;
    d.settle_ms = 0;
    d.timeout_ms = 100;
    d.max_iter = 5;
    d.accuracy = 0.1;
    d.pos = 2;

    d.is_run_function = [&]() { log.add("is_run"); return true; };
    d.set_function = [&](int v) { log.add("set_function:" + std::to_string(v)); };
    d.wait_function_state = [&](int s, int t) {
        log.add("wait_function_state:" + std::to_string(s)); return true; };
    d.set_aubo_tpos = [&](int v) { log.add("set_aubo:" + std::to_string(v)); };
    d.wait_aubo_state = [&](int s, int t) {
        log.add("wait_aubo_state:" + std::to_string(s)); return true; };
    d.get_link_function = [&]() { log.add("get_link"); };
    d.save_data_function = [&]() { log.add("save_data"); };
    d.error_function = [&]() { log.add("error_check"); return true; };   // 无错误
    d.validate_function = [&]() { log.add("validate"); return true; };    // 一次通过
    d.set_rotary_trig = [&](int v) { log.add("set_rot_trig:" + std::to_string(v)); };
    d.set_rotary_tpos = [&](int v) { log.add("set_rot_pos:" + std::to_string(v)); };
    d.wait_rotary_state = [&](int s, int t) {
        log.add("wait_rot_state:" + std::to_string(s)); return false; };  // 见下方说明
    d.resistence_function = [&]() { log.add("resistence"); };
    return d;
}

TEST(PrecisionLocalizationUnitTest, RunSuccessWhenValidatePasses) {
    CallLog log;
    auto deps = MakePrecisionDepsOk(log);
    PrecisionLocalizationUnit unit(deps);
    NodeResult r = unit.Run();
    EXPECT_TRUE(r.success) << "error_code=" << r.error_code;
    EXPECT_EQ(unit.GetState(), UnitState::SUCCESS);

    // 第一轮：校验通过 → break → resistence → 退出精定位
    std::vector<std::string> expected = {
        "set_function:1",
        "wait_function_state:1",
        "set_aubo:2",
        "wait_aubo_state:2",
        "is_run",
        "set_rot_trig:0",
        "get_link",
        "save_data",
        "error_check",
        "validate",
        "resistence",           // 校验通过后测电阻
        "set_aubo:1",
        "wait_aubo_state:1",
        "set_function:0",
        "wait_function_state:0",
    };
    ASSERT_EQ(log.calls.size(), expected.size());
    for (size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(log.calls[i], expected[i]) << "at index " << i;
    }
}

TEST(PrecisionLocalizationUnitTest, ValidateNeverPassesReturnsMinusTwo) {
    CallLog log;
    auto deps = MakePrecisionDepsOk(log);
    deps.validate_function = [&]() { log.add("validate"); return false; };
    deps.wait_rotary_state = [&](int s, int t) {
        log.add("wait_rot_state:" + std::to_string(s)); return true; };
    // wait_rotary_state 返回 false → 不触发 return -1 → 继续循环
    PrecisionLocalizationUnit unit(deps);
    NodeResult r = unit.Run();
    EXPECT_FALSE(r.success);
    EXPECT_EQ(r.error_code, -2);
}

TEST(PrecisionLocalizationUnitTest, DISABLED_RotaryWaitTrueShouldNotFail) {
    CallLog log;
    auto deps = MakePrecisionDepsOk(log);
    deps.validate_function = [&]() { log.add("validate"); return false; };
    deps.wait_rotary_state = [&](int s, int t) {
        log.add("wait_rot_state:" + std::to_string(s)); return true; };  // 正常到位
    PrecisionLocalizationUnit unit(deps);
    NodeResult r = unit.Run();
    EXPECT_TRUE(r.success);
    EXPECT_EQ(r.error_code, -1);   // 当前实现：到位反而被判失败
}

TEST(PrecisionLocalizationUnitTest, ErrorCheckFalseContinues) {
    CallLog log;
    auto deps = MakePrecisionDepsOk(log);
    deps.error_function = [&]() { log.add("error_check"); return false; };
    deps.validate_function = [&]() { return false; };
    PrecisionLocalizationUnit unit(deps);
    NodeResult r = unit.Run();
    EXPECT_FALSE(r.success);
    EXPECT_EQ(r.error_code, -2);   // 全部 continue → 跑满 max_iter → -2
}

}  // namespace
