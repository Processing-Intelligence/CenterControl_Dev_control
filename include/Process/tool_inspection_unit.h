/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

/**
 * @file
 * @brief Tool inspection unit (id=7): tool-wear / break detection.
 */
#ifndef __WOLIF_CENTER_CONTROL_PROCESS_TOOL_INTSPECTION_UNIT_H__
#define __WOLIF_CENTER_CONTROL_PROCESS_TOOL_INSPECTION_UNIT_H__
#include "process_unit.h"
#include <memory>
#include <string>
#include <functional> 

namespace wolif {
namespace process {
class ToolInspectionNode;
struct ToolInspectionDeps{
    // === PLC write methods: tool_inspection.plc.set.<signal> ===
    std::function<void(const int&)> plc_set_function_;
    std::function<void(uint32_t)> plc_set_program_num_;
    std::function<void(int)> plc_set_flexiv_trig_;

    // === PLC wait methods: tool_inspection.plc.wait.<signal> ===
    // Read methods: bound from wait meta-names, unit implements polling
    std::function<uint8_t()> plc_read_function_state_;
    std::function<uint8_t()> plc_read_flexiv_state_;
    std::function<uint8_t()> plc_read_tool_pos_state_;

    // === Config ===
    int timeout_ms_ = 360;
    int settle_ms_ = 500;
    int32_t data_ = 0;
};

class ToolInspectionUnit: public ProcessUnit {
public:
    static const char* StaticId() {return "7";}
    static const char* StaticName() {return "tool_inspection";}

    ToolInspectionUnit();

    /// @brief Device methods this unit depends on.
    std::vector<std::string> getDeps() const override {
        return {
            "tool_inspection.plc.set.function", "tool_inspection.plc.wait.function_state",
            "tool_inspection.plc.set.program_num", "tool_inspection.plc.set.flexiv_trig",
            "tool_inspection.flexiv.wait.state",
            "tool_inspection.flexiv.wait.state2",
            "tool_inspection.flexiv.wait.is_state",
            "tool_inspection.plc.wait.change_tool_state"
        };
    }
    explicit ToolInspectionUnit(ToolInspectionDeps);

    virtual ~ToolInspectionUnit() override = default;

    const ToolInspectionDeps& deps() const {return deps_;}
    ToolInspectionDeps& deps() {return deps_;}

    /// @brief Bind all deps from MethodRegistry, fallback to default stubs if not found.
    void bindDepsFromRegistry();

private:
    ToolInspectionDeps deps_;
    friend class ToolInspectionNode;
};
}
}
#endif