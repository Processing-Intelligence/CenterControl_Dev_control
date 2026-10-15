/**
 * @file process_units_test.cpp
 * @brief Unit tests for the concrete process units (Grind / Cut / Rotate /
 *        ToolChange / ToolInspection / CoarseLocalization / PrecisionLocalization).
 *
 * Each unit is exercised with injected dependency lambdas that record writes
 * and emulate hardware reads, so the tests are deterministic and offline.
 */
#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "Process/process_unit.h"
#include "Process/process_node.h"
#include "Process/grind_unit.h"
#include "Process/cut_unit.h"
#include "Process/rotate_unit.h"
#include "Process/tool_change_unit.h"
#include "Process/tool_inspection_unit.h"
#include "Process/coarse_localization_unit.h"
#include "Process/precision_localization_unit.h"
#include "Process/flip_workpiece_unit.h"
#include "Process/finish_workpiece_unit.h"
#include "Event/event_bus.h"
#include "Event/events.h"

using namespace wolif::process;
using namespace wolif::event;

namespace {

// ================= Grind =================

GrindDeps makeGrindDeps(std::vector<int>& funcs, std::vector<int>& pwms,
                        std::vector<uint32_t>& progs, std::vector<int>& trigs,
                        std::vector<int>& errors, std::vector<int>& flexiv_reads,
                        bool open_ok = true) {
    GrindDeps d;
    d.ip_ = "127.0.0.1";
    d.port_ = 8080;
    d.auto_motor_pwm_ = 100;
    d.program_data_ = 1;
    d.settle_ms = 0;
    d.plc_set_function_ = [&funcs](const int& v) { funcs.push_back(v); };
    d.plc_set_motor_pwm_cmd_ = [&pwms](const int& v) { pwms.push_back(v); };
    d.plc_set_program_num_ = [&progs](uint32_t v) { progs.push_back(v); };
    d.plc_set_error_ = [&errors](const int& v) { errors.push_back(v); };
    d.plc_set_flexiv_trig_ = [&trigs](const int& v) { trigs.push_back(v); };
    d.plc_read_function_state_ = [](int, int) { return true; };
    d.plc_read_flexiv_state_ = [&flexiv_reads](int, int) {
        flexiv_reads.push_back(1);
        return true;
    };
    d.plc_read_work_state_ = []() { return true; };
    d.flexiv_get_grind_term_ = []() { return uint8_t(1); };
    d.plc_open_ = [open_ok](const std::string&, const int&) { return open_ok; };
    d.plc_close_ = []() {};
    d.sleep_ = [](int) {};
    return d;
}

TEST(ProcessUnitsTest, GrindUnitSucceedsWithInjectedDeps) {
    std::vector<int> funcs, pwms, trigs, errors, flexiv_reads;
    std::vector<uint32_t> progs;
    GrindUnit unit(makeGrindDeps(funcs, pwms, progs, trigs, errors, flexiv_reads));
    auto result = unit.Run();
    EXPECT_TRUE(result.success);
    EXPECT_EQ(unit.GetState(), UnitState::SUCCESS);
    ASSERT_FALSE(errors.empty());
    EXPECT_EQ(errors[0], 4);                  // open node error write
    ASSERT_FALSE(pwms.empty());
    EXPECT_EQ(pwms[0], 100);                  // config node PWM
    ASSERT_FALSE(progs.empty());
    EXPECT_EQ(progs[0], 1u);                  // config node program num
    ASSERT_FALSE(funcs.empty());
    EXPECT_EQ(funcs.back(), 0);               // termination zeroes the function
}

TEST(ProcessUnitsTest, GrindUnitFailsWhenOpenFails) {
    std::vector<int> funcs, pwms, trigs, errors, flexiv_reads;
    std::vector<uint32_t> progs;
    GrindUnit unit(makeGrindDeps(funcs, pwms, progs, trigs, errors, flexiv_reads, false));
    auto result = unit.Run();
    EXPECT_FALSE(result.success);
    EXPECT_EQ(unit.GetState(), UnitState::FAILED);
}

// ================= Cut =================

CutDeps makeCutDeps(std::vector<int>& funcs, std::vector<int32_t>& progs,
                    std::vector<int>& trigs, std::vector<int>& flexiv_reads,
                    bool open_ok = true) {
    CutDeps d;
    d.ip_ = "127.0.0.1";
    d.port_ = 8080;
    d.data_ = 5;
    d.settle_ms_ = 0;
    d.plc_set_function_ = [&funcs](const int& v) { funcs.push_back(v); };
    d.plc_set_program_num_ = [&progs](int32_t v) { progs.push_back(v); };
    d.plc_set_flexiv_trig_ = [&trigs](const int& v) { trigs.push_back(v); };
    d.plc_read_function_state_ = [](const int&, const int&) { return true; };
    d.plc_read_flexiv_state_ = [&flexiv_reads](const int&, const int&) {
        flexiv_reads.push_back(1);
        return true;
    };
    d.plc_read_work_state_ = []() { return true; };
    d.flexiv_get_cut_term_ = []() { return uint8_t(2); };
    d.plc_open_ = [open_ok](const std::string&, const int&) { return open_ok; };
    d.plc_close_ = []() {};
    return d;
}

TEST(ProcessUnitsTest, CutUnitSucceeds) {
    std::vector<int> funcs, trigs, flexiv_reads;
    std::vector<int32_t> progs;
    CutUnit unit(makeCutDeps(funcs, progs, trigs, flexiv_reads));
    auto result = unit.Run();
    EXPECT_TRUE(result.success);
    EXPECT_EQ(unit.GetState(), UnitState::SUCCESS);
    ASSERT_GE(funcs.size(), 2u);
    EXPECT_EQ(funcs[0], 5);                   // action function
    EXPECT_EQ(funcs.back(), 0);               // termination zeroing
    ASSERT_GE(progs.size(), 2u);
    EXPECT_EQ(progs[0], 5);
    EXPECT_EQ(progs.back(), 0);
}

TEST(ProcessUnitsTest, CutUnitFailsWhenOpenFails) {
    std::vector<int> funcs, trigs, flexiv_reads;
    std::vector<int32_t> progs;
    CutUnit unit(makeCutDeps(funcs, progs, trigs, flexiv_reads, false));
    EXPECT_FALSE(unit.Run().success);
    EXPECT_EQ(unit.GetState(), UnitState::FAILED);
}

// ================= Rotate =================

RotateUnitDeps makeRotateDeps(std::vector<int>& trigs, std::vector<int>& tpos) {
    RotateUnitDeps d;
    d.data_ = 5;
    d.settle_ms_ = 0;
    d.plc_set_rotary_trig_ = [&trigs](int v) { trigs.push_back(v); };
    d.plc_set_rotary_tpos_ = [&tpos](int v) { tpos.push_back(v); };
    d.plc_read_rotary_state_ = [](int, int) { return true; };
    return d;
}

TEST(ProcessUnitsTest, RotateUnitSucceeds) {
    std::vector<int> trigs, tpos;
    RotateUnit unit(makeRotateDeps(trigs, tpos));
    auto result = unit.Run();
    EXPECT_TRUE(result.success);
    EXPECT_EQ(unit.GetState(), UnitState::SUCCESS);
    ASSERT_GE(tpos.size(), 2u);
    EXPECT_EQ(tpos[0], 5);                    // set target position
    EXPECT_EQ(tpos.back(), 0);                // clear position afterwards
    ASSERT_GE(trigs.size(), 3u);
    EXPECT_EQ(trigs[0], 3);                   // trig on, wait, write target...
}

TEST(ProcessUnitsTest, RotateUnitFailsWhenWaitFails) {
    RotateUnitDeps d;
    d.data_ = 5;
    d.settle_ms_ = 0;
    d.plc_set_rotary_trig_ = [](int) {};
    d.plc_set_rotary_tpos_ = [](int) {};
    d.plc_read_rotary_state_ = [](int, int) { return false; };
    RotateUnit unit(d);
    EXPECT_FALSE(unit.Run().success);
    EXPECT_EQ(unit.GetState(), UnitState::FAILED);
}

// ================= ToolChange =================

ToolChangeDeps makeToolChangeDeps(std::vector<int32_t>& progs,
                                  std::vector<uint8_t>& progs_pos,
                                  std::vector<int>& trigs,
                                  std::vector<int>& funcs,
                                  uint8_t tool_pos_read) {
    ToolChangeDeps d;
    d.data_ = 3;
    d.pos_ = 0;
    d.settle_ms_ = 0;
    d.plc_set_program_num_ = [&progs](int32_t v) { progs.push_back(v); };
    d.plc_set_program_pos_ = [&progs_pos](uint8_t v) { progs_pos.push_back(v); };
    d.plc_set_flexiv_trig_ = [&trigs](const int& v) { trigs.push_back(v); };
    d.plc_set_function_ = [&funcs](int32_t v) { funcs.push_back(v); };
    d.plc_read_function_state_ = []() { return uint8_t(6); };
    d.plc_read_tool_pos_state_ = [tool_pos_read]() { return tool_pos_read; };
    d.plc_read_work_state_ = []() { return uint8_t(1); };
    d.plc_read_flexiv_state_ = []() { return uint8_t(6); };
    return d;
}

TEST(ProcessUnitsTest, ToolChangeUnitSucceedsAndPublishesEvent) {
    std::atomic<int> events{0};
    int tool_pos = -1;
    auto h = EventBus::instance().subscribe<ToolChangeEvent>(
        topic::kToolChange,
        [&](const ToolChangeEvent& ev) {
            ++events;
            tool_pos = ev.tool_pos;
        });
    std::vector<int32_t> progs;
    std::vector<uint8_t> progs_pos;
    std::vector<int> trigs, funcs;
    ToolChangeUnit unit(makeToolChangeDeps(progs, progs_pos, trigs, funcs, /*read=*/1));
    auto result = unit.Run();
    EXPECT_TRUE(result.success);
    EXPECT_EQ(unit.GetState(), UnitState::SUCCESS);
    EXPECT_EQ(unit.deps().pos_, 1);           // position picked from the read
    ASSERT_FALSE(progs_pos.empty());
    EXPECT_EQ(progs_pos[0], 1);               // wrote the picked position
    EXPECT_EQ(events.load(), 1);
    EXPECT_EQ(tool_pos, 1);
    h.disconnect();
}

TEST(ProcessUnitsTest, ToolChangeUnitFailsWhenNoToolPresent) {
    std::vector<int32_t> progs;
    std::vector<uint8_t> progs_pos;
    std::vector<int> trigs, funcs;
    ToolChangeUnit unit(makeToolChangeDeps(progs, progs_pos, trigs, funcs, /*read=*/0));
    EXPECT_FALSE(unit.Run().success);
    EXPECT_EQ(unit.GetState(), UnitState::FAILED);
}

// ================= ToolInspection =================

ToolInspectionDeps makeToolInspectionDeps(std::vector<int>& funcs,
                                          std::vector<uint32_t>& progs,
                                          std::vector<int>& trigs) {
    ToolInspectionDeps d;
    d.data_ = 5;
    d.settle_ms_ = 0;
    d.plc_set_function_ = [&funcs](const int& v) { funcs.push_back(v); };
    d.plc_set_program_num_ = [&progs](uint32_t v) { progs.push_back(v); };
    d.plc_set_flexiv_trig_ = [&trigs](int v) { trigs.push_back(v); };
    d.plc_read_function_state_ = []() { return uint8_t(7); };
    d.plc_read_flexiv_state_ = []() { return uint8_t(7); };
    d.plc_read_tool_pos_state_ = []() { return uint8_t(1); };
    return d;
}

TEST(ProcessUnitsTest, ToolInspectionUnitSucceeds) {
    std::vector<int> funcs, trigs;
    std::vector<uint32_t> progs;
    ToolInspectionUnit unit(makeToolInspectionDeps(funcs, progs, trigs));
    auto result = unit.Run();
    EXPECT_TRUE(result.success);
    EXPECT_EQ(unit.GetState(), UnitState::SUCCESS);
    ASSERT_GE(funcs.size(), 2u);
    EXPECT_EQ(funcs[0], 7);                   // enter inspection function
    EXPECT_EQ(funcs.back(), 0);               // exit zeroing
    ASSERT_GE(progs.size(), 2u);
    EXPECT_EQ(progs[0], 5u);
    EXPECT_EQ(progs.back(), 0u);
    ASSERT_GE(trigs.size(), 2u);
    EXPECT_EQ(trigs[0], 0);
    EXPECT_EQ(trigs[1], 7);
}

// ================= CoarseLocalization =================

CoarseLocalizationDeps makeCoarseDeps(std::vector<int>& funcs,
                                      std::vector<int>& aubo,
                                      std::vector<int>& rtrig,
                                      std::vector<int>& rtpos,
                                      bool converge) {
    CoarseLocalizationDeps d;
    d.settle_ms_ = 0;
    d.plc_set_function_ = [&funcs](int v) { funcs.push_back(v); };
    d.plc_set_aubo_tpos_ = [&aubo](int v) { aubo.push_back(v); };
    d.plc_set_rotary_trig_ = [&rtrig](int v) { rtrig.push_back(v); };
    d.plc_set_rotary_tpos_ = [&rtpos](int v) { rtpos.push_back(v); };
    d.plc_read_function_state_ = [](int, int) { return true; };
    d.plc_read_aubo_state_ = [](int, int) { return true; };
    d.plc_read_rotary_state_ = [](int, int) { return true; };
    d.srlink_capture_offset_ = [converge](double& off) {
        off = converge ? 0.001 : 10.0;
        return true;
    };
    return d;
}

TEST(ProcessUnitsTest, CoarseLocalizationUnitConverges) {
    std::vector<int> funcs, aubo, rtrig, rtpos;
    CoarseLocalizationUnit unit(makeCoarseDeps(funcs, aubo, rtrig, rtpos, true));
    auto result = unit.Run();
    EXPECT_TRUE(result.success);
    EXPECT_EQ(unit.GetState(), UnitState::SUCCESS);
    ASSERT_GE(funcs.size(), 2u);
    EXPECT_EQ(funcs[0], 1);                   // enter alignment function
    EXPECT_EQ(funcs.back(), 0);
    ASSERT_GE(aubo.size(), 2u);
    EXPECT_EQ(aubo[0], 2);                    // enter position
    EXPECT_EQ(aubo.back(), 1);                // exit position
}

TEST(ProcessUnitsTest, CoarseLocalizationUnitFailsOnNoConvergence) {
    std::vector<int> funcs, aubo, rtrig, rtpos;
    CoarseLocalizationUnit unit(makeCoarseDeps(funcs, aubo, rtrig, rtpos, false));
    auto result = unit.Run();
    EXPECT_FALSE(result.success);
    EXPECT_EQ(result.error_code, -2);         // max iterations reached
    EXPECT_EQ(unit.GetState(), UnitState::FAILED);
}

// ================= PrecisionLocalization =================

PrecisionLocalizationDeps makePrecisionDeps(std::vector<int>& funcs,
                                            std::vector<int>& aubo,
                                            bool validate,
                                            int& validate_calls) {
    PrecisionLocalizationDeps d;
    d.settle_ms_ = 0;
    d.max_iter = 50;
    d.plc_set_function_ = [&funcs](int v) { funcs.push_back(v); };
    d.plc_set_aubo_tpos_ = [&aubo](int v) { aubo.push_back(v); };
    d.plc_set_rotary_trig_ = [](int) {};
    d.plc_set_rotary_tpos_ = [](int) {};
    d.plc_read_work_state_ = []() { return true; };
    d.plc_read_function_state_ = [](int, int) { return true; };
    d.plc_read_aubo_state_ = [](int, int) { return true; };
    d.plc_read_rotary_state_ = [](int, int) { return true; };
    d.plc_read_error_state_ = []() { return true; };
    d.srlink_get_link_ = []() {};
    d.save_data_ = []() {};
    d.validate_ = [validate, &validate_calls]() {
        ++validate_calls;
        return validate;
    };
    d.resistence_ = []() {};
    return d;
}

TEST(ProcessUnitsTest, PrecisionLocalizationUnitSucceeds) {
    std::vector<int> funcs, aubo;
    int validate_calls = 0;
    PrecisionLocalizationUnit unit(makePrecisionDeps(funcs, aubo, true, validate_calls));
    auto result = unit.Run();
    EXPECT_TRUE(result.success);
    EXPECT_EQ(unit.GetState(), UnitState::SUCCESS);
    EXPECT_GE(validate_calls, 1);
    ASSERT_GE(funcs.size(), 2u);
    EXPECT_EQ(funcs[0], 1);
    EXPECT_EQ(funcs.back(), 0);
    ASSERT_GE(aubo.size(), 2u);
    EXPECT_EQ(aubo[0], 2);
    EXPECT_EQ(aubo.back(), 1);
}

TEST(ProcessUnitsTest, PrecisionLocalizationUnitFailsWithoutValidation) {
    std::vector<int> funcs, aubo;
    int validate_calls = 0;
    PrecisionLocalizationUnit unit(makePrecisionDeps(funcs, aubo, false, validate_calls));
    auto result = unit.Run();
    EXPECT_FALSE(result.success);
    EXPECT_EQ(result.error_code, -2);         // max iterations reached
    EXPECT_EQ(unit.GetState(), UnitState::FAILED);
}

// ================= FlipWorkpiece =================

FlipWorkpieceUnitDeps makeFlipDeps(std::vector<int>& funcs,
                                   std::vector<int>& trigs,
                                   bool wait_ok = true) {
    FlipWorkpieceUnitDeps d;
    d.settle_ms_ = 0;
    d.function_code_ = 8;
    d.plc_set_function_ = [&funcs](int v) { funcs.push_back(v); };
    d.plc_set_work_trig_ = [&trigs](int v) { trigs.push_back(v); };
    d.plc_read_function_state_ = [wait_ok](int, int) { return wait_ok; };
    d.plc_read_work_state_ = [wait_ok](int, int) { return wait_ok; };
    return d;
}

TEST(ProcessUnitsTest, FlipWorkpieceUnitSucceeds) {
    std::vector<int> funcs, trigs;
    FlipWorkpieceUnit unit(makeFlipDeps(funcs, trigs));
    auto result = unit.Run();
    EXPECT_TRUE(result.success);
    EXPECT_EQ(unit.GetState(), UnitState::SUCCESS);
    ASSERT_GE(funcs.size(), 2u);
    EXPECT_EQ(funcs[0], 8);                   // enter flip function
    EXPECT_EQ(funcs.back(), 0);               // exit zeroing
    ASSERT_FALSE(trigs.empty());
    EXPECT_EQ(trigs[0], 8);                   // work trigger with flip code
}

TEST(ProcessUnitsTest, FlipWorkpieceUnitFailsWhenWaitFails) {
    FlipWorkpieceUnitDeps d;
    d.settle_ms_ = 0;
    d.function_code_ = 8;
    d.plc_set_function_ = [](int) {};
    d.plc_set_work_trig_ = [](int) {};
    d.plc_read_function_state_ = [](int, int) { return false; };
    d.plc_read_work_state_ = [](int, int) { return false; };
    FlipWorkpieceUnit unit(d);
    EXPECT_FALSE(unit.Run().success);
    EXPECT_EQ(unit.GetState(), UnitState::FAILED);
}

// ================= FinishWorkpiece =================

FinishWorkpieceUnitDeps makeFinishDeps(std::vector<int>& funcs,
                                       std::vector<int>& trigs,
                                       bool wait_ok = true) {
    FinishWorkpieceUnitDeps d;
    d.settle_ms_ = 0;
    d.function_code_ = 9;
    d.plc_set_function_ = [&funcs](int v) { funcs.push_back(v); };
    d.plc_set_work_trig_ = [&trigs](int v) { trigs.push_back(v); };
    d.plc_read_function_state_ = [wait_ok](int, int) { return wait_ok; };
    d.plc_read_work_state_ = [wait_ok](int, int) { return wait_ok; };
    return d;
}

TEST(ProcessUnitsTest, FinishWorkpieceUnitSucceeds) {
    std::vector<int> funcs, trigs;
    FinishWorkpieceUnit unit(makeFinishDeps(funcs, trigs));
    auto result = unit.Run();
    EXPECT_TRUE(result.success);
    EXPECT_EQ(unit.GetState(), UnitState::SUCCESS);
    ASSERT_GE(funcs.size(), 2u);
    EXPECT_EQ(funcs[0], 9);                   // enter finish function
    EXPECT_EQ(funcs.back(), 0);               // exit zeroing
    ASSERT_FALSE(trigs.empty());
    EXPECT_EQ(trigs[0], 9);                   // work trigger with finish code
}

TEST(ProcessUnitsTest, FinishWorkpieceUnitFailsWhenWaitFails) {
    FinishWorkpieceUnitDeps d;
    d.settle_ms_ = 0;
    d.function_code_ = 9;
    d.plc_set_function_ = [](int) {};
    d.plc_set_work_trig_ = [](int) {};
    d.plc_read_function_state_ = [](int, int) { return true; };
    d.plc_read_work_state_ = [](int, int) { return false; };
    FinishWorkpieceUnit unit(d);
    EXPECT_FALSE(unit.Run().success);
    EXPECT_EQ(unit.GetState(), UnitState::FAILED);
}

}  // namespace
