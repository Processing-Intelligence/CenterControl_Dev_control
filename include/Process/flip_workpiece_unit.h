/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

/**
 * @file
 * @brief Workpiece flip unit (id=8): PLC function 8 flips the workpiece.
 *
 * Sequence (kept identical to the legacy CenterControlInterface::FlipWorkpieceUnit):
 *   Function=8 -> wait FunctionState=8 -> WorkTrig=8 -> wait WorkState=0
 *   -> Function=0 -> wait FunctionState=0 -> wait WorkState=1
 */
#ifndef __WOLIF_CENTER_CONTROL_PROCESS_FLIP_WORKPIECE_UNIT_H__
#define __WOLIF_CENTER_CONTROL_PROCESS_FLIP_WORKPIECE_UNIT_H__

#include "process_unit.h"
#include <memory>
#include <string>
#include <functional>

namespace wolif{
namespace process{

struct FlipWorkpieceUnitDeps{
    // === PLC write methods: flip_workpiece.plc.set.<signal> ===
    std::function<void(int)> plc_set_function_;   ///< Write PLC "function" (8 = flip).
    std::function<void(int)> plc_set_work_trig_;  ///< Write PLC "work_trig" (8 = flip trigger).

    // === PLC wait methods: flip_workpiece.plc.wait.<signal> ===
    std::function<bool(int, int)> plc_read_function_state_;  ///< Wait FunctionState == target.
    std::function<bool(int, int)> plc_read_work_state_;      ///< Wait WorkState == target.

    // === Config ===
    int timeout_ms_ = 360;      ///< Per-wait timeout in milliseconds.
    int settle_ms_  = 500;      ///< Settle delay after triggering.
    int function_code_ = 8;     ///< PLC function code used for Function / WorkTrig.
};

class FlipWorkpieceNode;

class FlipWorkpieceUnit : public ProcessUnit{
public:
    static const char* StaticId()   { return "8"; }
    static const char* StaticName() { return "flip_workpiece"; }

    FlipWorkpieceUnit();

    /// @brief Device methods this unit depends on.
    std::vector<std::string> getDeps() const override {
        return {
            "flip_workpiece.plc.set.function",
            "flip_workpiece.plc.wait.function_state",
            "flip_workpiece.plc.set.work_trig",
            "flip_workpiece.plc.wait.work_state"
        };
    }

    explicit FlipWorkpieceUnit(FlipWorkpieceUnitDeps);
    virtual ~FlipWorkpieceUnit() override = default;
    const FlipWorkpieceUnitDeps& deps() const { return deps_; }
    FlipWorkpieceUnitDeps& deps() { return deps_; }

    /// @brief Bind all deps from MethodRegistry, fallback to default stubs if not found.
    void bindDepsFromRegistry();

private:
    FlipWorkpieceUnitDeps deps_;
    friend class FlipWorkpieceNode;
};

} // namespace process
} // namespace wolif
#endif // __WOLIF_CENTER_CONTROL_PROCESS_FLIP_WORKPIECE_UNIT_H__
