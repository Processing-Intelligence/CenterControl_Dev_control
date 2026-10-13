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
    std::function<bool(const std::string&, const int&)> open_func_;
    std::function<void(const int&) > set_func_;
    std::function<void(const int&) > set_pwm_;
    std::function<void(uint32_t) > set_prog_func_;
    std::function<void(const int&) > set_error_func_;
    std::function<bool(int , int) > wait_func_state_;
    std::function<void(int) > set_flexiv_trig_;
    std::function<void(int) > force_set_flexiv_trig_;
    std::function<bool(int, int) > wait_flexiv_state_;
    std::function<uint8_t() > get_termination_signal_;
    std::function<void()> close_func_;
    std::function<bool() > is_run_func_;
    std::function<void(int) > sleep_func_;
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
            "grind.open", "grind.set_func", "grind.set_pwm", "grind.set_prog",
            "grind.set_error", "grind.wait_func_state", "grind.set_flexiv_trig",
            "grind.force_set_flexiv_trig", "grind.wait_flexiv_state",
            "grind.get_termination", "grind.close", "grind.is_run", "grind.sleep"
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