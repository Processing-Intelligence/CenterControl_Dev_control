/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

/**
 * @file
 * @brief Workpiece finish unit (id=9): PLC function 9 finishes the workpiece.
 *
 * Sequence (kept identical to the legacy CenterControlInterface::FinishWorkpieceUnit):
 *   Function=9 -> wait FunctionState=9 -> WorkTrig=9 -> wait WorkState=0
 *   -> Function=0 -> wait FunctionState=0
 */
#ifndef __WOLIF_CENTER_CONTROL_PROCESS_FINISH_WORKPIECE_UNIT_H__
#define __WOLIF_CENTER_CONTROL_PROCESS_FINISH_WORKPIECE_UNIT_H__

#include "process_unit.h"
#include <memory>
#include <string>
#include <functional>

namespace wolif{
namespace process{

struct FinishWorkpieceUnitDeps{
    // === PLC write methods: finish_workpiece.plc.set.<signal> ===
    std::function<void(int)> plc_set_function_;   ///< Write PLC "function" (9 = finish).
    std::function<void(int)> plc_set_work_trig_;  ///< Write PLC "work_trig" (9 = finish trigger).

    // === PLC wait methods: finish_workpiece.plc.wait.<signal> ===
    std::function<bool(int, int)> plc_read_function_state_;  ///< Wait FunctionState == target.
    std::function<bool(int, int)> plc_read_work_state_;      ///< Wait WorkState == target.

    // === Config ===
    int timeout_ms_ = 360;      ///< Per-wait timeout in milliseconds.
    int settle_ms_  = 500;      ///< Settle delay after triggering.
    int function_code_ = 9;     ///< PLC function code used for Function / WorkTrig.
};

class FinishWorkpieceNode;

class FinishWorkpieceUnit : public ProcessUnit{
public:
    static const char* StaticId()   { return "9"; }
    static const char* StaticName() { return "finish_workpiece"; }

    FinishWorkpieceUnit();

    /// @brief Device methods this unit depends on.
    std::vector<std::string> getDeps() const override {
        return {
            "finish_workpiece.plc.set.function",
            "finish_workpiece.plc.wait.function_state",
            "finish_workpiece.plc.set.work_trig",
            "finish_workpiece.plc.wait.work_state"
        };
    }

    explicit FinishWorkpieceUnit(FinishWorkpieceUnitDeps);
    virtual ~FinishWorkpieceUnit() override = default;
    const FinishWorkpieceUnitDeps& deps() const { return deps_; }
    FinishWorkpieceUnitDeps& deps() { return deps_; }

    /// @brief Bind all deps from MethodRegistry, fallback to default stubs if not found.
    void bindDepsFromRegistry();

private:
    FinishWorkpieceUnitDeps deps_;
    friend class FinishWorkpieceNode;
};

} // namespace process
} // namespace wolif
#endif // __WOLIF_CENTER_CONTROL_PROCESS_FINISH_WORKPIECE_UNIT_H__
