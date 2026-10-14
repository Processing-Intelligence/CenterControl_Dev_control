/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

#include "process_unit_factory.h"
#include "rotate_unit.h"
#include "Method/method_register.h"
#include "Method/meta.h"
#include "process_node.h"
#include <cmath>
#include <unistd.h>

namespace wolif {
namespace process{

class RotateNode : public ProcessNode{
public:
    explicit RotateNode(RotateUnit* u)
        : ProcessNode("rotate", "rotate "), unit_(u) {}

    int pre_execute() override  {
        if(unit_ == nullptr || unit_->deps_.data_ == -1) return -1;
        return 0;
    }
    int post_execute() override { return 0; }
    void reset() override       {}

private:
    int execute() override {
        const auto& d = unit_->deps_;
        if(d.plc_set_rotary_trig_)d.plc_set_rotary_trig_(3);
        if(d.plc_read_rotary_state_ && !d.plc_read_rotary_state_(3, d.timeout_ms_)) return -1;
        if(d.plc_set_rotary_tpos_)d.plc_set_rotary_tpos_(d.data_);
        if(d.plc_set_rotary_trig_)d.plc_set_rotary_trig_(0);
        usleep(d.settle_ms_ * 1000);
        if(d.plc_set_rotary_trig_)d.plc_set_rotary_trig_(1);
        if(d.plc_read_rotary_state_ && !d.plc_read_rotary_state_(1,d.timeout_ms_)) return -1;
        if(d.plc_set_rotary_tpos_)d.plc_set_rotary_tpos_(0);
        if(d.plc_set_rotary_trig_)d.plc_set_rotary_trig_(0);
        if(d.plc_set_rotary_trig_)d.plc_set_rotary_trig_(0);
        if(d.plc_read_rotary_state_ && !d.plc_read_rotary_state_(0, d.timeout_ms_)) return -1;
        return 0;
    }
    RotateUnit* unit_;
};

RotateUnit::RotateUnit(): ProcessUnit(StaticId(), StaticName()){
    AddNode(std::make_shared<RotateNode>(this));
}

void RotateUnit::bindDepsFromRegistry() {
    auto& reg = wolif::meta::MethodRegistry::instance();
    auto f_setfunc = reg.look_up<void(const int&)>(wolif::meta::kRotateSetFunc);
    deps_.plc_set_rotary_trig_ = f_setfunc ? f_setfunc : [](const int&) {};
    auto f_waitfunc = reg.look_up<bool(int, int)>(wolif::meta::kRotateWaitFuncState);
    deps_.plc_read_rotary_state_ = f_waitfunc ? f_waitfunc : [](int, int) { return true; };
    auto f_setpos = reg.look_up<void(int32_t)>(wolif::meta::kRotateSetRotaryPos);
    deps_.plc_set_rotary_tpos_ = f_setpos ? f_setpos : [](int32_t) {};
    auto f_settrig = reg.look_up<void(int)>(wolif::meta::kRotateSetRotaryTrig);
    deps_.plc_set_rotary_trig_ = f_settrig ? f_settrig : [](int) {};
    auto f_waitrotary = reg.look_up<bool(int32_t, int)>(wolif::meta::kRotateWaitRotaryState);
    deps_.plc_read_rotary_state_ = f_waitrotary ? f_waitrotary : [](int32_t, int) { return true; };
}
RotateUnit::RotateUnit(RotateUnitDeps deps): ProcessUnit(StaticId(), StaticName()) ,deps_(std::move(deps)){
    AddNode(std::make_shared<RotateNode>(this));
}
WOLIF_REGISTER_PROCESS_UNIT(RotateUnit)
}
}

