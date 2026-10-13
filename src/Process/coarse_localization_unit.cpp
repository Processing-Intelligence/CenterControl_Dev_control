/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

#include "process_unit_factory.h"
#include "coarse_localization_unit.h"
#include "Method/method_register.h"
#include "Method/meta.h"
#include "process_node.h"
#include <cmath>
#include <unistd.h>

namespace wolif {
namespace process {

class EnterCoarseModeNode : public ProcessNode {
public:
    explicit EnterCoarseModeNode(CoarseLocalizationUnit* u)
        : ProcessNode("coarse_enter", "进入粗定位模式"), unit_(u) {}

    int pre_execute() override  { 
        if(unit_ == nullptr) return -1;
        return 0; 
    }
    int post_execute() override { return 0; }
    void reset() override       {}

private:
    int execute() override {
        const auto& d = unit_->deps();
        if (d.set_function) d.set_function(1);
        if (d.wait_function_state && !d.wait_function_state(1, d.timeout_ms)) return -1;

        if (d.set_aubo_tpos) d.set_aubo_tpos(2);
        if (d.wait_aubo_state && !d.wait_aubo_state(2, d.timeout_ms)) return -1;
        return 0;
    }
    CoarseLocalizationUnit* unit_;
};

class CoarseAlignmentNode : public ProcessNode {
public:
    explicit CoarseAlignmentNode(CoarseLocalizationUnit* u)
        : ProcessNode("coarse_align", "视觉粗定位对齐"), unit_(u) {}

    int pre_execute() override { 
        if(unit_ == nullptr) return -1;
        return 0;
    }
    int post_execute() override { return 0; }
    void reset() override       { iter_ = 0; }

private:
    int execute() override {
        const auto& d = unit_->deps();
        if (!d.capture_offset) return 0;  // 未注入视觉，跳过对齐

        for (; iter_ < d.max_iter; ++iter_) {
            if (d.set_rotary_trig) d.set_rotary_trig(0);
            usleep(d.settle_ms * 1000);

            double offset = 0.0;
            if (!d.capture_offset(offset)) {
                continue;  // 采图失败，下一轮重试（对应原逻辑里 continue）
            }
            if (std::fabs(offset) < d.accuracy) {
                return 0;
            }

            if (d.set_rotary_tpos) d.set_rotary_tpos(static_cast<int>(offset));
            if (d.set_rotary_trig) d.set_rotary_trig(1);
            if (d.wait_rotary_state && !d.wait_rotary_state(1, d.timeout_ms)) return -1;
            if (d.set_rotary_tpos) d.set_rotary_tpos(0);
        }
        return -2;  // 收敛失败
    }
    CoarseLocalizationUnit* unit_;
    int iter_ = 0;
};

class ExitCoarseModeNode : public ProcessNode {
public:
    explicit ExitCoarseModeNode(CoarseLocalizationUnit* u)
        : ProcessNode("coarse_exit", "退出粗定位模式"), unit_(u) {}

    int pre_execute() override  {
        if(unit_ == nullptr) return -1;
        return 0;
    }
    int post_execute() override { return 0; }
    void reset() override       {}

private:
    int execute() override {
        const auto& d = unit_->deps();
        if (d.set_aubo_tpos) d.set_aubo_tpos(1);
        if (d.wait_aubo_state && !d.wait_aubo_state(1, d.timeout_ms)) return -1;

        if (d.set_function) d.set_function(0);
        if (d.wait_function_state && !d.wait_function_state(0, d.timeout_ms)) return -1;
        return 0;
    }
    CoarseLocalizationUnit* unit_;
};

CoarseLocalizationUnit::CoarseLocalizationUnit()
    : ProcessUnit(StaticId(), StaticName()) {
    AddNode(std::make_shared<EnterCoarseModeNode>(this));
    AddNode(std::make_shared<CoarseAlignmentNode>(this));
    AddNode(std::make_shared<ExitCoarseModeNode>(this));

    // Bind methods from MethodRegistry (online = real driver, offline = stub)
    bindDepsFromRegistry();
}

void CoarseLocalizationUnit::bindDepsFromRegistry() {
    auto& reg = wolif::meta::MethodRegistry::instance();

    auto f_setfunc = reg.look_up<void(int)>(wolif::meta::kCoarseSetFunction);
    deps_.set_function = f_setfunc ? f_setfunc : [](int) {};

    auto f_waitfunc = reg.look_up<bool(int, int)>(wolif::meta::kCoarseWaitFunctionState);
    deps_.wait_function_state = f_waitfunc ? f_waitfunc : [](int, int) { return true; };

    auto f_setaubo = reg.look_up<void(int)>(wolif::meta::kCoarseSetAuboTpos);
    deps_.set_aubo_tpos = f_setaubo ? f_setaubo : [](int) {};

    auto f_waitaubo = reg.look_up<bool(int, int)>(wolif::meta::kCoarseWaitAuboState);
    deps_.wait_aubo_state = f_waitaubo ? f_waitaubo : [](int, int) { return true; };

    auto f_setrottrig = reg.look_up<void(int)>(wolif::meta::kCoarseSetRotaryTrig);
    deps_.set_rotary_trig = f_setrottrig ? f_setrottrig : [](int) {};

    auto f_setrottpos = reg.look_up<void(int)>(wolif::meta::kCoarseSetRotaryTpos);
    deps_.set_rotary_tpos = f_setrottpos ? f_setrottpos : [](int) {};

    auto f_waitrot = reg.look_up<bool(int, int)>(wolif::meta::kCoarseWaitRotaryState);
    deps_.wait_rotary_state = f_waitrot ? f_waitrot : [](int, int) { return true; };

    auto f_capture = reg.look_up<bool(double&)>(wolif::meta::kCoarseCaptureOffset);
    deps_.capture_offset = f_capture ? f_capture : [](double&) { return true; };
}

CoarseLocalizationUnit::CoarseLocalizationUnit(CoarseLocalizationDeps deps)
    : ProcessUnit(StaticId(), StaticName())
    , deps_(std::move(deps)) {
    AddNode(std::make_shared<EnterCoarseModeNode>(this));
    AddNode(std::make_shared<CoarseAlignmentNode>(this));
    AddNode(std::make_shared<ExitCoarseModeNode>(this));
}


WOLIF_REGISTER_PROCESS_UNIT(CoarseLocalizationUnit);

}  // namespace process
}  // namespace wolif
