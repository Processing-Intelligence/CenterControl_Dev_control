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
    std::function<void(const int&) > set_func_;
    std::function<bool(const int&, int) > wait_func_state_;
    std::function<void(const int32_t&) > set_prog_num_;
    std::function<void(const int&) > set_flexiv_trig_;
    std::function<bool(const int&, int) > wait_flexiv_state_;
    std::function<bool(const int&, const int&, int) > wait_flexiv_state_2_;
    std::function<bool(const int&) > is_flexiv_state_;
    std::function<void(bool) >  change_tool_state_;
    int settle_ms = 500;    
    int timeout_ms = 360;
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
            "tool_inspection.set_func", "tool_inspection.wait_func_state",
            "tool_inspection.set_prog", "tool_inspection.set_flexiv_trig",
            "tool_inspection.wait_flexiv_state",
            "tool_inspection.wait_flexiv_state2",
            "tool_inspection.is_flexiv_state",
            "tool_inspection.change_tool_state"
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