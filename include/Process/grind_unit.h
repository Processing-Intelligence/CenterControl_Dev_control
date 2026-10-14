/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

/**
 * @file
 * @brief Grinding process unit (id=4): PWM, flexiv trigger, termination wait.
 */
#ifndef __WOLIF_CENTER_CONTROL_PROCESS_GRIND_UNIT_H__
#define __WOLIF_CENTER_CONTROL_PROCESS_GRIND_UNIT_H__

#include "process_unit.h"
#include <memory>
#include <string>
#include <functional>

namespace wolif{
namespace process{
struct GrindDeps{
    // === PLC write methods: grind.plc.set.<signal> ===
    std::function<void(const int&)> plc_set_function_;
    std::function<void(const int&)> plc_set_motor_pwm_cmd_;
    std::function<void(uint32_t)> plc_set_program_num_;
    std::function<void(const int&)> plc_set_error_;
    std::function<void(int)> plc_set_flexiv_trig_;

    // === PLC wait methods: grind.plc.wait.<signal> ===
    std::function<bool(int, int)> plc_read_function_state_;
    std::function<bool(int, int)> plc_read_flexiv_state_;
    std::function<bool()> plc_read_work_state_;

    // === Flexiv methods: grind.flexiv.<method> ===
    std::function<uint8_t()> flexiv_get_grind_term_;

    // === PLC open/close ===
    std::function<bool(const std::string&, const int&)> plc_open_;
    std::function<void()> plc_close_;

    // === Local helpers ===
    std::function<void(int)> sleep_;

    // === Config (not device methods) ===
    std::string ip_ = "";
    int port_ = -1;
    int settle_ms = 0;
    int timeout_ms_ = 100;
    int auto_motor_pwm_ = -1;
    int32_t program_data_ = -1;
};

class GrindOpenConnectionNode;
class GrindConfigurationArgsNode;
class GrindActinNode;
class GrindGetGrindTerminationSignalNode;
class GrindTerminationNode;

class GrindUnit: public ProcessUnit{
public:
    static const char* StaticId() {return "4";}
    static const char* StaticName() {return "grind";}

    GrindUnit();

    /// @brief Device methods this unit depends on.
    std::vector<std::string> getDeps() const override {
        return {
            "grind.plc.set.function",
            "grind.plc.set.motor_pwm_cmd",
            "grind.plc.set.program_num",
            "grind.plc.set.error",
            "grind.plc.set.flexiv_trig",
            "grind.plc.wait.function_state",
            "grind.plc.wait.flexiv_state",
            "grind.plc.wait.work_state",
            "grind.flexiv.get_grind_term",
            "grind.plc.open",
            "grind.plc.close",
        };
    }
    explicit GrindUnit(GrindDeps deps);
    virtual ~GrindUnit() override = default;
    const GrindDeps& deps() const {return deps_;}
    GrindDeps& deps() {return deps_;}

    /// @brief Bind all deps from MethodRegistry, fallback to default stubs if not found.
    void bindDepsFromRegistry();

private:
    GrindDeps deps_;
    friend class GrindOpenConnectionNode;
    friend class GrindConfigurationArgsNode;
    friend class GrindActionNode;
    friend class GrindGetGrindTerminationSignalNode;
    friend class GrindTerminationNode;
};
}
}
#endif