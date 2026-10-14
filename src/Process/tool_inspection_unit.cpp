/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

#include "tool_inspection_unit.h"
#include "Scheduler/device_loader.h"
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
        if(d.plc_set_function_) d.plc_set_function_(7);
        if(d.plc_read_function_state_ && !unit_->waitFor(d.plc_read_function_state_, 7, d.timeout_ms_)) return -1;
        if(d.plc_set_program_num_) d.plc_set_program_num_(d.data_);
        if(d.plc_set_flexiv_trig_) d.plc_set_flexiv_trig_(0);
        usleep(d.settle_ms_ * 1000);
        if(d.plc_set_flexiv_trig_) d.plc_set_flexiv_trig_(7);
        if(d.plc_read_flexiv_state_ && !unit_->waitFor(d.plc_read_flexiv_state_, 7, d.timeout_ms_)) return -1;
        if(d.plc_read_flexiv_state_ && !unit_->waitFor(d.plc_read_flexiv_state_, 1, d.timeout_ms_)) return -1;
        if(d.plc_read_flexiv_state_ && d.plc_read_tool_pos_state_) { unit_->waitFor(d.plc_read_flexiv_state_, 0, d.timeout_ms_); }
        if(d.plc_set_program_num_) d.plc_set_program_num_(0);
        if(d.plc_set_function_) d.plc_set_function_(0);
        if(d.plc_read_function_state_ && !unit_->waitFor(d.plc_read_function_state_, 0, d.timeout_ms_)) return -1;
        return 0;
    }
    ToolInspectionUnit* unit_;
};

ToolInspectionUnit::ToolInspectionUnit()
    :ProcessUnit(StaticId(), StaticName())
{
    AddNode(std::make_shared<ToolInspectionNode>(this));
}

void ToolInspectionUnit::bindDepsFromRegistry() {
    auto& reg = wolif::meta::MethodRegistry::instance();
    auto f_setfunc = reg.look_up<void(const int&)>(wolif::meta::kToolInspectionSetFunc);
    deps_.plc_set_function_ = f_setfunc ? f_setfunc : [](const int&) {};
    auto f_waitfunc = reg.look_up<bool(const int&, int)>(wolif::meta::kToolInspectionWaitFuncState);
    deps_.plc_read_function_state_ = wolif::scheduler::DeviceLoader::bindRead<uint8_t>("plc", "function_state");
    auto f_setprog = reg.look_up<void(const int32_t&)>(wolif::meta::kToolInspectionSetProg);
    deps_.plc_set_program_num_ = f_setprog ? f_setprog : [](const int32_t&) {};
    auto f_settrig = reg.look_up<void(const int&)>(wolif::meta::kToolInspectionSetFlexivTrig);
    deps_.plc_set_flexiv_trig_ = f_settrig ? f_settrig : [](const int&) {};
    // Wait functions: use DeviceLoader convention (target_value + timeout_ms)
    auto f_waitflex = reg.look_up<bool(const int&, int)>(wolif::meta::kToolInspectionWaitFlexivState);
    deps_.plc_read_flexiv_state_ = wolif::scheduler::DeviceLoader::bindRead<uint8_t>("plc", "flexiv_state");
    auto f_waittool = reg.look_up<bool(const int&, int)>(wolif::meta::kToolInspectionWaitFuncState);
    deps_.plc_read_tool_pos_state_ = wolif::scheduler::DeviceLoader::bindRead<uint8_t>("plc", "tool_pos_state");
}

ToolInspectionUnit::ToolInspectionUnit(ToolInspectionDeps deps)
    :ProcessUnit(StaticId(), StaticName()) ,deps_(deps)
{
    AddNode(std::make_shared<ToolInspectionNode>(this));
}
WOLIF_REGISTER_PROCESS_UNIT(ToolInspectionUnit)
}
}
