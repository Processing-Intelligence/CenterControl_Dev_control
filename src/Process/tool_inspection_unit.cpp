/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

#include "tool_inspection_unit.h"
#include "Method/method_register.h"
#include "Method/meta.h"
#include "process_unit_factory.h"
#include "process_node.h"
#include <cmath>
#include <unistd.h>

namespace wolif{
namespace process{
class ToolInspectionNode : public ProcessNode {
public:
    explicit ToolInspectionNode(ToolInspectionUnit* unit)
        : ProcessNode("tool inspection", "tool inspection")
        , unit_(unit){}
    int pre_execute() override {
        if(unit_ == nullptr) return -1;
        return 0;
    }
    int post_execute() override {return 0;}
    void reset() override {}
private:
    int execute() override {
        const auto& d = unit_->deps();
        if(d.set_func_) d.set_func_(7);
        if(d.wait_func_state_ && !d.wait_func_state_(7, d.timeout_ms)) return -1;
        if(d.set_prog_num_) d.set_prog_num_(d.data_);
        if(d.set_flexiv_trig_) d.set_flexiv_trig_(0);
        usleep(d.settle_ms * 1000);
        if(d.set_flexiv_trig_) d.set_flexiv_trig_(7);
        if(d.wait_flexiv_state_ && !d.wait_flexiv_state_(7, d.timeout_ms)) return -1;
        if(d.wait_flexiv_state_2_ && !d.wait_flexiv_state_2_(0, 1, d.timeout_ms)) return -1;
        if(d.is_flexiv_state_ && d.change_tool_state_) d.change_tool_state_(!d.is_flexiv_state_(0));
        if(d.set_prog_num_) d.set_prog_num_(0);
        if(d.set_func_) d.set_func_(0);
        if(d.wait_func_state_ && !d.wait_func_state_(0, d.timeout_ms)) return -1;
        return 0;
    }
    ToolInspectionUnit* unit_;
};

ToolInspectionUnit::ToolInspectionUnit()
    :ProcessUnit(StaticId(), StaticName())
{
    AddNode(std::make_shared<ToolInspectionNode>(this));
    bindDepsFromRegistry();
}

void ToolInspectionUnit::bindDepsFromRegistry() {
    auto& reg = wolif::meta::MethodRegistry::instance();
    auto f_setfunc = reg.look_up<void(const int&)>(wolif::meta::kToolInspectionSetFunc);
    deps_.set_func_ = f_setfunc ? f_setfunc : [](const int&) {};
    auto f_waitfunc = reg.look_up<bool(const int&, int)>(wolif::meta::kToolInspectionWaitFuncState);
    deps_.wait_func_state_ = f_waitfunc ? f_waitfunc : [](const int&, int) { return true; };
    auto f_setprog = reg.look_up<void(const int32_t&)>(wolif::meta::kToolInspectionSetProg);
    deps_.set_prog_num_ = f_setprog ? f_setprog : [](const int32_t&) {};
    auto f_settrig = reg.look_up<void(const int&)>(wolif::meta::kToolInspectionSetFlexivTrig);
    deps_.set_flexiv_trig_ = f_settrig ? f_settrig : [](const int&) {};
    auto f_waitflex = reg.look_up<bool(const int&, int)>(wolif::meta::kToolInspectionWaitFlexivState);
    deps_.wait_flexiv_state_ = f_waitflex ? f_waitflex : [](const int&, int) { return true; };
    auto f_waitflex2 = reg.look_up<bool(const int&, const int&, int)>(wolif::meta::kToolInspectionWaitFlexivState2);
    deps_.wait_flexiv_state_2_ = f_waitflex2 ? f_waitflex2 : [](const int&, const int&, int) { return true; };
    auto f_isflex = reg.look_up<bool(const int&)>(wolif::meta::kToolInspectionIsFlexivState);
    deps_.is_flexiv_state_ = f_isflex ? f_isflex : [](const int&) { return true; };
    auto f_changetool = reg.look_up<void(bool)>(wolif::meta::kToolInspectionChangeToolState);
    deps_.change_tool_state_ = f_changetool ? f_changetool : [](bool) {};
}

ToolInspectionUnit::ToolInspectionUnit(ToolInspectionDeps deps)
    :ProcessUnit(StaticId(), StaticName()) ,deps_(deps)
{
    AddNode(std::make_shared<ToolInspectionNode>(this));
}
WOLIF_REGISTER_PROCESS_UNIT(ToolInspectionUnit)
}
}
