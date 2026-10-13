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
    std::function<void(const int&) > set_func_;
    std::function<bool(int, int) > wait_func_state_;
    std::function<void(int32_t) > set_rotary_pos_;
    std::function<void(int) > set_rotaty_trig_;
    std::function<bool(int32_t, int) > wait_rotaty_state_;
    int timeout_ms_ = 360;
    int settle_ms = 500;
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
            "rotate.set_func", "rotate.wait_func_state",
            "rotate.set_rotary_pos", "rotate.set_rotary_trig",
            "rotate.wait_rotary_state"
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