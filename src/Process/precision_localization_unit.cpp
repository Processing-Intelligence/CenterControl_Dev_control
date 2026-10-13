/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

#include "process_unit_factory.h"
#include "precision_localization_unit.h"
#include "Method/method_register.h"
#include "Method/meta.h"
#include "process_node.h"
#include <cmath>
#include <unistd.h>

namespace wolif {
namespace process{

class BeforePrecisionLocalizationNode: public ProcessNode{
public:
    explicit BeforePrecisionLocalizationNode(PrecisionLocalizationUnit* u)
        : ProcessNode("before_precision_Localization", "进入精定位模式"), unit_(u) {}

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
    PrecisionLocalizationUnit* unit_;
};

class PrecisionLocalizationNode: public ProcessNode{
public:
    explicit PrecisionLocalizationNode(PrecisionLocalizationUnit* u)
        : ProcessNode("precision_Localization", "精定位对齐"), unit_(u) {}
    int pre_execute() override  {
        if(unit_ == nullptr) return -1;
        return 0;
    }
    int post_execute() override { return 0; }
    void reset() override       { iter_ = 0;}
private:
    int execute() override {
        const auto& d = unit_->deps();
        bool validate_res = false;
        for(; iter_ < d.max_iter; ++iter_){
            if(d.is_run_function && !d.is_run_function())break;
            if(d.set_rotary_trig)d.set_rotary_trig(0);
            usleep(d.settle_ms * 1000);
            if(d.get_link_function)d.get_link_function();
            if(d.save_data_function)d.save_data_function();
            if(d.error_function && !d.error_function()) continue;
            if(d.validate_function && (validate_res = d.validate_function()))break;
            if(d.set_rotary_tpos)d.set_rotary_tpos(d.pos);
            if(d.set_rotary_trig)d.set_rotary_trig(1);
            if(d.wait_rotary_state && !d.wait_rotary_state(1,d.timeout_ms))
                return -1;
            if(d.set_rotary_tpos) d.set_rotary_tpos(0);
        }
        if(validate_res){
            if(d.resistence_function) d.resistence_function();
            return 0;
        }
        return -2;
    }
    PrecisionLocalizationUnit* unit_;
    int iter_ = 0;
};

class AfterPrecisionLocalizationNode:public ProcessNode{
public:
    explicit AfterPrecisionLocalizationNode(PrecisionLocalizationUnit* u)
        : ProcessNode("precision_Localization", "退出精定位对齐"), unit_(u) {}
    int pre_execute() override  {
        if(unit_ == nullptr) return -1;
        return 0;
    }
    int post_execute() override { return 0; }
    void reset() override       {}
private:
    int execute() override {
        const auto& d = unit_->deps();
        if(d.set_aubo_tpos) d.set_aubo_tpos(1);
        if(d.wait_aubo_state && !d.wait_aubo_state(1,d.timeout_ms)) return -1;
        if(d.set_function )d.set_function(0);
        if(d.wait_function_state && !d.wait_function_state(0,d.timeout_ms)) return -1;
        return 0;
    }
    PrecisionLocalizationUnit* unit_;
};

PrecisionLocalizationUnit::PrecisionLocalizationUnit()
    : ProcessUnit(StaticId(), StaticName()){
    AddNode(std::make_shared<BeforePrecisionLocalizationNode>(this));
    AddNode(std::make_shared<PrecisionLocalizationNode>(this));
    AddNode(std::make_shared<AfterPrecisionLocalizationNode>(this));

    // Bind methods from MethodRegistry (online = real driver, offline = stub)
    bindDepsFromRegistry();
}

void PrecisionLocalizationUnit::bindDepsFromRegistry() {
    auto& reg = wolif::meta::MethodRegistry::instance();

    auto f_isrun = reg.look_up<bool()>(wolif::meta::kPrecisionIsRun);
    deps_.is_run_function = f_isrun ? f_isrun : []() { return true; };

    auto f_setfunc = reg.look_up<void(int)>(wolif::meta::kPrecisionSetFunction);
    deps_.set_function = f_setfunc ? f_setfunc : [](int) {};

    auto f_waitfunc = reg.look_up<bool(int, int)>(wolif::meta::kPrecisionWaitFunctionState);
    deps_.wait_function_state = f_waitfunc ? f_waitfunc : [](int, int) { return true; };

    auto f_setaubo = reg.look_up<void(int)>(wolif::meta::kPrecisionSetAuboTpos);
    deps_.set_aubo_tpos = f_setaubo ? f_setaubo : [](int) {};

    auto f_waitaubo = reg.look_up<bool(int, int)>(wolif::meta::kPrecisionWaitAuboState);
    deps_.wait_aubo_state = f_waitaubo ? f_waitaubo : [](int, int) { return true; };

    auto f_getlink = reg.look_up<void()>(wolif::meta::kPrecisionGetLink);
    deps_.get_link_function = f_getlink ? f_getlink : []() {};

    auto f_savedata = reg.look_up<void()>(wolif::meta::kPrecisionSaveData);
    deps_.save_data_function = f_savedata ? f_savedata : []() {};

    auto f_error = reg.look_up<bool()>(wolif::meta::kPrecisionErrorCheck);
    deps_.error_function = f_error ? f_error : []() { return true; };

    auto f_validate = reg.look_up<bool()>(wolif::meta::kPrecisionValidate);
    deps_.validate_function = f_validate ? f_validate : []() { return true; };

    auto f_setrottrig = reg.look_up<void(int)>(wolif::meta::kPrecisionSetRotaryTrig);
    deps_.set_rotary_trig = f_setrottrig ? f_setrottrig : [](int) {};

    auto f_setrottpos = reg.look_up<void(int)>(wolif::meta::kPrecisionSetRotaryTpos);
    deps_.set_rotary_tpos = f_setrottpos ? f_setrottpos : [](int) {};

    auto f_waitrot = reg.look_up<bool(int, int)>(wolif::meta::kPrecisionWaitRotaryState);
    deps_.wait_rotary_state = f_waitrot ? f_waitrot : [](int, int) { return true; };

    auto f_resist = reg.look_up<void()>(wolif::meta::kPrecisionResistence);
    deps_.resistence_function = f_resist ? f_resist : []() {};
}
PrecisionLocalizationUnit::PrecisionLocalizationUnit(PrecisionLocalizationDeps deps)
    : ProcessUnit(StaticId(), StaticName())
    , deps_(std::move(deps)){
    AddNode(std::make_shared<BeforePrecisionLocalizationNode>(this));
    AddNode(std::make_shared<PrecisionLocalizationNode>(this));
    AddNode(std::make_shared<AfterPrecisionLocalizationNode>(this));
}
WOLIF_REGISTER_PROCESS_UNIT(PrecisionLocalizationUnit);
}
}