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
    std::function<uint8_t(int32_t) > get_tool_pos_;
    std::function<void(const int&) > set_func_;
    std::function<bool(const int&, const int&) > wait_func_state_;
    std::function<void(int32_t) > set_prog_num_;
    std::function<void(uint8_t) > set_prog_pos_;
    std::function<void(const int& ) > set_flexiv_trig_;
    std::function<bool(const int&) > wait_tool_pos_state1_;
    std::function<bool()> is_run_func_;
    std::function<bool(const int&, const int&, const int&) > wait_tool_pos_state2_;
    std::function<bool(const int& , int) > wait_flexiv_state_;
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
            "tool_change.get_tool_pos", "tool_change.set_func",
            "tool_change.wait_func_state", "tool_change.set_prog_num",
            "tool_change.set_prog_pos", "tool_change.set_flexiv_trig",
            "tool_change.wait_tool_pos_state1", "tool_change.is_run",
            "tool_change.wait_tool_pos_state2", "tool_change.wait_flexiv_state"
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