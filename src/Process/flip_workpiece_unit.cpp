/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

#include "flip_workpiece_unit.h"
#include "Method/method_register.h"
#include "Method/meta.h"
#include "process_unit_factory.h"
#include "process_node.h"
#include <unistd.h>

namespace wolif {
namespace process {

class FlipWorkpieceNode : public ProcessNode {
public:
    explicit FlipWorkpieceNode(FlipWorkpieceUnit* u)
        : ProcessNode("flip workpiece", "flip workpiece"), unit_(u) {}

    int pre_execute() override {
        if (unit_ == nullptr || unit_->deps_.function_code_ <= 0) return -1;
        return 0;
    }

    int post_execute() override { return 0; }

    void reset() override {}

private:
    int execute() override {
        const auto& d = unit_->deps_;
        const int code = d.function_code_;

        // Function=8 -> wait FunctionState=8
        if (d.plc_set_function_) d.plc_set_function_(code);
        if (d.plc_read_function_state_ && !d.plc_read_function_state_(code, d.timeout_ms_)) return -1;

        // WorkTrig=8 -> wait WorkState=0
        if (d.plc_set_work_trig_) d.plc_set_work_trig_(code);
        usleep(d.settle_ms_ * 1000);
        if (d.plc_read_work_state_ && !d.plc_read_work_state_(0, d.timeout_ms_)) return -1;

        // Function=0 -> wait FunctionState=0
        if (d.plc_set_function_) d.plc_set_function_(0);
        if (d.plc_read_function_state_ && !d.plc_read_function_state_(0, d.timeout_ms_)) return -1;

        // WorkState back to 1 (workpiece in place after flipping)
        if (d.plc_read_work_state_ && !d.plc_read_work_state_(1, d.timeout_ms_)) return -1;

        return 0;
    }

    FlipWorkpieceUnit* unit_;
};

FlipWorkpieceUnit::FlipWorkpieceUnit()
    : ProcessUnit(StaticId(), StaticName()) {
    AddNode(std::make_shared<FlipWorkpieceNode>(this));
    deps_.timeout_ms_ = 360;
    deps_.settle_ms_  = 500;
    deps_.function_code_ = 8;
}

void FlipWorkpieceUnit::bindDepsFromRegistry() {
    auto& reg = wolif::meta::MethodRegistry::instance();

    auto f_setfunc = reg.look_up<void(const int&)>(wolif::meta::kFlipSetFunc);
    deps_.plc_set_function_ = f_setfunc ? f_setfunc : [](const int&) {};

    auto f_waitfunc = reg.look_up<bool(int, int)>(wolif::meta::kFlipWaitFuncState);
    deps_.plc_read_function_state_ = f_waitfunc ? f_waitfunc : [](int, int) { return true; };

    auto f_settrig = reg.look_up<void(const int&)>(wolif::meta::kFlipSetWorkTrig);
    deps_.plc_set_work_trig_ = f_settrig ? f_settrig : [](const int&) {};

    auto f_waitwork = reg.look_up<bool(int, int)>(wolif::meta::kFlipWaitWorkState);
    deps_.plc_read_work_state_ = f_waitwork ? f_waitwork : [](int, int) { return true; };
}

FlipWorkpieceUnit::FlipWorkpieceUnit(FlipWorkpieceUnitDeps deps)
    : ProcessUnit(StaticId(), StaticName()), deps_(std::move(deps)) {
    AddNode(std::make_shared<FlipWorkpieceNode>(this));
}

WOLIF_REGISTER_PROCESS_UNIT(FlipWorkpieceUnit)

} // namespace process
} // namespace wolif
