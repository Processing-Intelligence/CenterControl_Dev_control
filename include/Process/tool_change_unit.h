/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

#ifndef __WOLIF_CENTER_CONTROL_PROCESS_TOOL_CHANGE_UNIT_H__
#define __WOLIF_CENTER_CONTROL_PROCESS_TOOL_CHANGE_UNIT_H__

#include "process_unit.h"
#include <memory>
#include <string>
#include <functional>

namespace wolif {
namespace process {
struct ToolChangeDeps {
    // === PLC write methods: tool_change.plc.set.<signal> ===
    std::function<void(int32_t)> plc_set_function_;
    std::function<void(int32_t)> plc_set_program_num_;
    std::function<void(uint8_t)> plc_set_program_pos_;
    std::function<void(const int&)> plc_set_flexiv_trig_;

    // === PLC read methods: bound from tool_change.plc.wait.<signal>
    // DeviceLoader maps "wait" -> "read" automatically.
    // Unit implements polling loop internally. ===
    std::function<uint8_t()> plc_read_function_state_;
    std::function<uint8_t()> plc_read_tool_pos_state_;
    std::function<uint8_t()> plc_read_work_state_;
    std::function<uint8_t()> plc_read_flexiv_state_;

    // === Config ===
    int timeout_ms_ = 360;
    int settle_ms_ = 500;
    int32_t data_ = 0;
    uint8_t pos_ = 0;
};

class ToolChangePrepareNode;
class ToolChangeGetPosNode;
class ToolChangeNode;
class ToolChangeIsRunNode;
class ToolChangeCheckPosNode;
class ToolChangeActionNode;
class ToolChangePostNode;

class ToolChangeUnit: public ProcessUnit {
public:
    static const char* StaticId() {return "6";}
    static const char* StaticName() {return "tool change";}
    ToolChangeUnit();

    /// @brief Device methods this unit depends on.
    std::vector<std::string> getDeps() const override {
        return {
            "tool_change.plc.get.tool_pos", "tool_change.plc.set.function",
            "tool_change.plc.wait.function_state", "tool_change.plc.set.program_num",
            "tool_change.plc.set.program_pos", "tool_change.plc.set.flexiv_trig",
            "tool_change.plc.wait.tool_pos_state1",             "tool_change.plc.wait.tool_pos_state2", "tool_change.flexiv.wait.state"
        };
    }
    explicit ToolChangeUnit(ToolChangeDeps deps);
    virtual ~ToolChangeUnit() override = default;
    const ToolChangeDeps& deps() const {return deps_;}
    ToolChangeDeps& deps() {return deps_;}

    /// @brief Bind all deps from MethodRegistry, fallback to default stubs if not found.
    void bindDepsFromRegistry();

private:
    ToolChangeDeps deps_;
    friend class ToolChangePrepareNode;
    friend class ToolChangeGetPosNode;
    friend class ToolChangeNode;
    friend class ToolChangeIsRunNode;
    friend class ToolChangeCheckPosNode;
    friend class ToolChangeActionNode;
    friend class ToolChangePostNode;
};
}
}
#endif