/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

/**
 * @file
 * @brief Cutting process unit (id=5): program number, flexiv trigger, termination.
 */
#ifndef __WOLIF_CENTER_CONTROL_PROCESS_CUT_UNIT_H__
#define __WOLIF_CENTER_CONTROL_PROCESS_CUT_UNIT_H__

#include "process_unit.h"
#include <memory>
#include <string>
#include <functional>

namespace wolif{
namespace process{
struct CutDeps{
    // === PLC write methods: cut.plc.set.<signal> ===
    std::function<void(const int&)> plc_set_function_;
    std::function<void(int32_t)> plc_set_program_num_;
    std::function<void(const int&)> plc_set_flexiv_trig_;

    // === PLC wait methods: cut.plc.wait.<signal> ===
    std::function<bool(const int&, const int&)> plc_read_function_state_;
    std::function<bool(const int&, const int&)> plc_read_flexiv_state_;
    std::function<bool()> plc_read_work_state_;

    // === Flexiv methods: cut.flexiv.<method> ===
    std::function<uint8_t()> flexiv_get_cut_term_;

    // === PLC open/close ===
    std::function<bool(const std::string&, const int&)> plc_open_;
    std::function<void()> plc_close_;

    // === Config ===
    std::string ip_;
    int port_;
    int timeout_ms_ = 360;
    int settle_ms_ = 500;
    int32_t data_ = 0;
};

class CutOpenConnectionNode;
class CutActionNode;
class CutGetTerminationSignalNode;
class CutTerminationNode;

class CutUnit: public ProcessUnit{
public:
    static const char* StaticId() {return "5";}
    static const char* StaticName() {return "cut";}

    CutUnit();

    /// @brief Device methods this unit depends on.
    std::vector<std::string> getDeps() const override {
        return {
            "cut.plc.set.function",
            "cut.plc.set.program_num",
            "cut.plc.set.flexiv_trig",
            "cut.plc.wait.function_state",
            "cut.plc.wait.flexiv_state",
            "cut.plc.wait.work_state",
            "cut.flexiv.get_cut_term",
            "cut.plc.open",
            "cut.plc.close",
        };
    }

    explicit CutUnit(CutDeps deps);
    virtual ~CutUnit() override = default;
    const CutDeps& deps() const {return deps_;}
    CutDeps& deps() {return deps_;}

    /// @brief Bind all deps from MethodRegistry, fallback to default stubs if not found.
    void bindDepsFromRegistry();

private:
    CutDeps deps_;
    friend class CutOpenConnectionNode;
    friend class CutActionNode;
    friend class CutGetTerminationSignalNode;
    friend class CutTerminationNode;
};
}
}
#endif