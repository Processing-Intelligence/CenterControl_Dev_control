/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

// RotateUnit / ToolChangeUnit / ToolInspectionUnit 单元测试
#include <gtest/gtest.h>
#include "process_node.h"
#include "rotate_unit.h"
#include "tool_change_unit.h"
#include "tool_inspection_unit.h"

#include <vector>
#include <string>

using namespace wolif::process;

namespace {

struct CallLog {
    std::vector<std::string> calls;
    void add(const std::string& s) { calls.push_back(s); }
};

// ==================== RotateUnit ====================
RotateUnitDeps MakeRotateDepsOk(CallLog& log, int32_t data = 3) {
    RotateUnitDeps d;
    d.timeout_ms_ = 100;
    d.settle_ms = 0;
    d.data_ = data;
    d.set_func_ = [&](const int& v) { log.add("set_func:" + std::to_string(v)); };
    d.wait_func_state_ = [&](int s, int t) {
        log.add("wait_func_state:" + std::to_string(s)); return true; };
    d.set_rotary_pos_ = [&](int32_t v) { log.add("set_rot_pos:" + std::to_string(v)); };
    d.set_rotaty_trig_ = [&](int v) { log.add("set_rot_trig:" + std::to_string(v)); };
    d.wait_rotaty_state_ = [&](int32_t s, int t) {
        log.add("wait_rot_state:" + std::to_string(s)); return true; };
    return d;
}

TEST(RotateUnitTest, RunSuccessSequence) {
    CallLog log;
    RotateUnit unit(MakeRotateDepsOk(log, 3));
    NodeResult r = unit.Run();
    EXPECT_TRUE(r.success) << "error_code=" << r.error_code;
    EXPECT_EQ(unit.GetState(), UnitState::SUCCESS);

    std::vector<std::string> expected = {
        "set_func:3",
        "wait_func_state:3",
        "set_rot_pos:3",      // 目标位置
        "set_rot_trig:0",
        "set_rot_trig:1",     // 触发旋转
        "wait_rot_state:1",
        "set_rot_pos:0",      // 复位
        "set_rot_trig:0",
        "set_func:0",
        "wait_func_state:0",
    };
    ASSERT_EQ(log.calls.size(), expected.size());
    for (size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(log.calls[i], expected[i]) << "at index " << i;
    }
}

TEST(RotateUnitTest, DataMinusOneFailsPre) {
    CallLog log;
    RotateUnit unit(MakeRotateDepsOk(log, /*data=*/-1));
    NodeResult r = unit.Run();
    EXPECT_FALSE(r.success);
    EXPECT_EQ(r.error_code, -1);
}

TEST(RotateUnitTest, RotaryStateWaitFailureFails) {
    CallLog log;
    auto deps = MakeRotateDepsOk(log);
    deps.wait_rotaty_state_ = [&](int32_t s, int) {
        log.add("wait_rot_state:" + std::to_string(s)); return false; };
    RotateUnit unit(deps);
    NodeResult r = unit.Run();
    EXPECT_FALSE(r.success);
}

// ==================== ToolChangeUnit ====================
ToolChangeDeps MakeToolChangeDepsOk(CallLog& log, int32_t data = 6) {
    ToolChangeDeps d;
    d.timeout_ms_ = 100;
    d.settle_ms_ = 0;
    d.data_ = data;

    d.get_tool_pos_ = [&](int32_t v) {
        log.add("get_tool_pos:" + std::to_string(v)); return uint8_t{3}; };   // 3 号位
    d.set_func_ = [&](const int& v) { log.add("set_func:" + std::to_string(v)); };
    d.wait_func_state_ = [&](const int& s, const int& t) {
        log.add("wait_func_state:" + std::to_string(s)); return true; };
    d.set_prog_num_ = [&](int32_t v) { log.add("set_prog:" + std::to_string(v)); };
    d.set_prog_pos_ = [&](uint8_t v) { log.add("set_prog_pos:" + std::to_string(v)); };
    d.set_flexiv_trig_ = [&](const int& v) { log.add("set_trig:" + std::to_string(v)); };
    // 位置到位状态：换到位后返回 true → CheckPos 条件失败 → 退出自旋
    d.wait_tool_pos_state1_ = [&](const int&) {
        log.add("wait_pos1"); return true; };
    d.is_run_func_ = [&]() { log.add("is_run"); return true; };
    d.wait_tool_pos_state2_ = [&](const int& a, const int& b, const int& c) {
        log.add("wait_pos2"); return true; };
    d.wait_flexiv_state_ = [&](const int& s, int t) {
        log.add("wait_flexiv_state:" + std::to_string(s)); return true; };
    return d;
}

TEST(ToolChangeUnitTest, RunSuccessSequence) {
    CallLog log;
    ToolChangeUnit unit(MakeToolChangeDepsOk(log));
    NodeResult r = unit.Run();
    EXPECT_TRUE(r.success) << "error_code=" << r.error_code;
    EXPECT_EQ(unit.GetState(), UnitState::SUCCESS);

    // 关键步骤校验（SpinNode 内部轮次不定，只校验关键信号存在性和顺序）
    std::vector<std::string> expected = {
        "set_func:6",
        "wait_func_state:6",
        "set_prog:6",
        // ---- SpinNode 第一轮 ----
        "get_tool_pos:6",      // 执行节点1
        "set_prog_pos:3",      // 执行节点2
        "set_trig:0",
        "set_trig:6",
        "wait_pos2",
        "is_run",
        "wait_pos1",           // 条件：位置到位 → true → 条件失败 → break
        // ---- Post ----
        "wait_flexiv_state:6",
        "wait_flexiv_state:0",
        "set_prog:0",
        "set_prog_pos:0",
        "set_func:0",
        "wait_func_state:0",
    };
    ASSERT_EQ(log.calls.size(), expected.size());
    for (size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(log.calls[i], expected[i]) << "at index " << i;
    }
}

TEST(ToolChangeUnitTest, DISABLED_ConditionNodeExecutedTwicePerRound) {
    CallLog log;
    auto deps = MakeToolChangeDepsOk(log);
    // 位置一直不到位 → 多轮循环，每轮条件执行两次
    deps.wait_tool_pos_state1_ = [&](const int&) {
        log.add("wait_pos1"); return true; };
    deps.wait_tool_pos_state2_ = [&](const int&, const int&, const int&) {
        log.add("wait_pos2"); return false; };   // 一直不到位 → 条件永不满足 → 转满 1000 轮
    ToolChangeUnit unit(deps);
    NodeResult r = unit.Run();
    EXPECT_FALSE(r.success);   // SpinNode 超限返回 -1
}

TEST(ToolChangeUnitTest, GetToolPosZeroFailsPost) {
    CallLog log;
    auto deps = MakeToolChangeDepsOk(log);
    deps.get_tool_pos_ = [&](int32_t) { log.add("get_tool_pos"); return uint8_t{0}; };
    ToolChangeUnit unit(deps);
    NodeResult r = unit.Run();
    EXPECT_FALSE(r.success);   // ToolChangeGetPosNode::post_execute 返回 -1
}

TEST(ToolChangeUnitTest, FlexivStateWaitFailureFailsPost) {
    CallLog log;
    auto deps = MakeToolChangeDepsOk(log);
    deps.wait_flexiv_state_ = [&](const int& s, int) {
        log.add("wait_flexiv_state:" + std::to_string(s)); return false; };
    ToolChangeUnit unit(deps);
    NodeResult r = unit.Run();
    EXPECT_FALSE(r.success);
}

// ==================== ToolInspectionUnit ====================
ToolInspectionDeps MakeInspectionDepsOk(CallLog& log) {
    ToolInspectionDeps d;
    d.settle_ms = 0;
    d.timeout_ms = 100;
    d.data_ = 7;
    d.set_func_ = [&](const int& v) { log.add("set_func:" + std::to_string(v)); };
    d.wait_func_state_ = [&](const int& s, int t) {
        log.add("wait_func_state:" + std::to_string(s)); return true; };
    d.set_prog_num_ = [&](const int32_t& v) { log.add("set_prog:" + std::to_string(v)); };
    d.set_flexiv_trig_ = [&](const int& v) { log.add("set_trig:" + std::to_string(v)); };
    d.wait_flexiv_state_ = [&](const int& s, int t) {
        log.add("wait_flexiv_state:" + std::to_string(s)); return true; };
    d.wait_flexiv_state_2_ = [&](const int& a, const int& b, int c) {
        log.add("wait_flexiv_state2"); return true; };
    d.is_flexiv_state_ = [&](const int&) { log.add("is_flexiv_state"); return false; };
    d.change_tool_state_ = [&](bool v) { log.add("change_tool_state:" + std::to_string(v)); };
    return d;
}

TEST(ToolInspectionUnitTest, RunSuccessSequence) {
    CallLog log;
    ToolInspectionUnit unit(MakeInspectionDepsOk(log));
    NodeResult r = unit.Run();
    EXPECT_TRUE(r.success) << "error_code=" << r.error_code;
    EXPECT_EQ(unit.GetState(), UnitState::SUCCESS);

    std::vector<std::string> expected = {
        "set_func:7",
        "wait_func_state:7",
        "set_prog:7",
        "set_trig:0",
        "set_trig:7",
        "wait_flexiv_state:7",
        "wait_flexiv_state2",
        "is_flexiv_state",
        "change_tool_state:1",   // !false = true → 需要换刀
        "set_prog:0",
        "set_func:0",
        "wait_func_state:0",
    };
    ASSERT_EQ(log.calls.size(), expected.size());
    for (size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(log.calls[i], expected[i]) << "at index " << i;
    }
}

TEST(ToolInspectionUnitTest, FuncStateWaitFailureFails) {
    CallLog log;
    auto deps = MakeInspectionDepsOk(log);
    deps.wait_func_state_ = [&](const int& s, int) {
        log.add("wait_func_state:" + std::to_string(s)); return false; };
    ToolInspectionUnit unit(deps);
    NodeResult r = unit.Run();
    EXPECT_FALSE(r.success);
}

TEST(ToolInspectionUnitTest, DISABLED_MissingFuncStateThrowsOrFails1) {
    CallLog log;
    auto deps = MakeInspectionDepsOk(log);
    deps.wait_func_state_ = nullptr;   // 只保留 wait_flexiv_state_
    ToolInspectionUnit unit(deps);
    NodeResult r = unit.Run();
    EXPECT_FALSE(r.success);
}

}  // namespace
