/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

/**
 * @file
 * @brief Positioner rotation unit (id=3): rotary pos set/wait.
 */
#ifndef __WOLIF_CENTER_CONTROL_PROCESS_ROTATE_UNIT_H__
#define __WOLIF_CENTER_CONTROL_PROCESS_ROTATE_UNIT_H__

#include "process_unit.h"
#include <memory>
#include <string>
#include <functional>

namespace wolif{
namespace process{
struct RotateUnitDeps{
    // === PLC write methods: rotate.plc.set.<signal> ===
    std::function<void(int)> plc_set_rotary_trig_;
    std::function<void(int)> plc_set_rotary_tpos_;

    // === PLC wait methods: rotate.plc.wait.<signal> ===
    std::function<bool(int, int)> plc_read_rotary_state_;

    // === Config ===
    int timeout_ms_ = 360;
    int settle_ms_ = 500;
    int32_t data_ = 0;
};

class RotateNode;

class RotateUnit: public ProcessUnit{
public:
    static const char* StaticId() {return "3";}
    static const char* StaticName() {return "rotate";}

    RotateUnit();

    /// @brief Device methods this unit depends on.
    std::vector<std::string> getDeps() const override {
        return {
            "rotate.plc.set.function", "rotate.plc.wait.function_state",
            "rotate.plc.set.rotary_pos", "rotate.plc.set.rotary_trig",
            "rotate.plc.wait.rotary_state"
        };
    }
    explicit RotateUnit(RotateUnitDeps);
    virtual ~RotateUnit() override = default;
    const RotateUnitDeps& deps() const {return deps_;}
    RotateUnitDeps& deps() {return deps_;}

    /// @brief Bind all deps from MethodRegistry, fallback to default stubs if not found.
    void bindDepsFromRegistry();

private:
    RotateUnitDeps deps_;
    friend class RotateNode;
};
}
}
#endif