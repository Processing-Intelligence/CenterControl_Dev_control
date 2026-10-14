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
        if (d.plc_set_function_) d.plc_set_function_(1);
        if (d.plc_read_function_state_ && !d.plc_read_function_state_(1, d.timeout_ms_)) return -1;

        if (d.plc_set_aubo_tpos_) d.plc_set_aubo_tpos_(2);
        if (d.plc_read_aubo_state_ && !d.plc_read_aubo_state_(2, d.timeout_ms_)) return -1;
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
            if(d.plc_read_work_state_ && !d.plc_read_work_state_())break;
            if(d.plc_set_rotary_trig_)d.plc_set_rotary_trig_(0);
            usleep(d.settle_ms_ * 1000);
            if(d.srlink_get_link_)d.srlink_get_link_();
            if(d.save_data_)d.save_data_();
            if(d.plc_read_error_state_ && !d.plc_read_error_state_()) continue;
            if(d.validate_ && (validate_res = d.validate_()))break;
            if(d.plc_set_rotary_tpos_)d.plc_set_rotary_tpos_(d.pos);
            if(d.plc_set_rotary_trig_)d.plc_set_rotary_trig_(1);
            if(d.plc_read_rotary_state_ && !d.plc_read_rotary_state_(1,d.timeout_ms_))
                return -1;
            if(d.plc_set_rotary_tpos_) d.plc_set_rotary_tpos_(0);
        }
        if(validate_res){
            if(d.resistence_) d.resistence_();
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
        if(d.plc_set_aubo_tpos_) d.plc_set_aubo_tpos_(1);
        if(d.plc_read_aubo_state_ && !d.plc_read_aubo_state_(1,d.timeout_ms_)) return -1;
        if(d.plc_set_function_ )d.plc_set_function_(0);
        if(d.plc_read_function_state_ && !d.plc_read_function_state_(0,d.timeout_ms_)) return -1;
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
}

void PrecisionLocalizationUnit::bindDepsFromRegistry() {
    auto& reg = wolif::meta::MethodRegistry::instance();

    auto f_isrun = reg.look_up<bool()>(wolif::meta::kPrecisionIsRun);
    deps_.plc_read_work_state_ = f_isrun ? f_isrun : []() { return true; };

    auto f_setfunc = reg.look_up<void(int)>(wolif::meta::kPrecisionSetFunction);
    deps_.plc_set_function_ = f_setfunc ? f_setfunc : [](int) {};

    auto f_waitfunc = reg.look_up<bool(int, int)>(wolif::meta::kPrecisionWaitFunctionState);
    deps_.plc_read_function_state_ = f_waitfunc ? f_waitfunc : [](int, int) { return true; };

    auto f_setaubo = reg.look_up<void(int)>(wolif::meta::kPrecisionSetAuboTpos);
    deps_.plc_set_aubo_tpos_ = f_setaubo ? f_setaubo : [](int) {};

    auto f_waitaubo = reg.look_up<bool(int, int)>(wolif::meta::kPrecisionWaitAuboState);
    deps_.plc_read_aubo_state_ = f_waitaubo ? f_waitaubo : [](int, int) { return true; };

    auto f_getlink = reg.look_up<void()>(wolif::meta::kPrecisionGetLink);
    deps_.srlink_get_link_ = f_getlink ? f_getlink : []() {};

    auto f_savedata = reg.look_up<void()>(wolif::meta::kPrecisionSaveData);
    deps_.save_data_ = f_savedata ? f_savedata : []() {};

    auto f_error = reg.look_up<bool()>(wolif::meta::kPrecisionErrorCheck);
    deps_.plc_read_error_state_ = f_error ? f_error : []() { return true; };

    auto f_validate = reg.look_up<bool()>(wolif::meta::kPrecisionValidate);
    deps_.validate_ = f_validate ? f_validate : []() { return true; };

    auto f_setrottrig = reg.look_up<void(int)>(wolif::meta::kPrecisionSetRotaryTrig);
    deps_.plc_set_rotary_trig_ = f_setrottrig ? f_setrottrig : [](int) {};

    auto f_setrottpos = reg.look_up<void(int)>(wolif::meta::kPrecisionSetRotaryTpos);
    deps_.plc_set_rotary_tpos_ = f_setrottpos ? f_setrottpos : [](int) {};

    auto f_waitrot = reg.look_up<bool(int, int)>(wolif::meta::kPrecisionWaitRotaryState);
    deps_.plc_read_rotary_state_ = f_waitrot ? f_waitrot : [](int, int) { return true; };

    auto f_resist = reg.look_up<void()>(wolif::meta::kPrecisionResistence);
    deps_.resistence_ = f_resist ? f_resist : []() {};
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