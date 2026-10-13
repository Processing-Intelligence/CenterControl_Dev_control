/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

#include "process_unit_factory.h"
#include "Method/method_register.h"
#include "Method/meta.h"
#include "grind_unit.h"
#include "process_node.h"
#include <cmath>
#include <unistd.h>

namespace wolif{
namespace process{
class GrindOpenConnectionNode: public ProcessNode{
public:
    explicit GrindOpenConnectionNode(GrindUnit* unit)
        :ProcessNode("Grind Open Connection", "Grind Open Connection")
        ,unit_(unit){}
    int pre_execute() override  {
        if(unit_ == nullptr) return -1;
        //to do: add ip validation
        const auto& d = unit_->deps_;
        if(d.ip_ == "" || d.port_ == -1) return -1;
        return 0; 
    }
    int post_execute() override {
        const auto& d = unit_->deps_;
        if(d.set_error_func_) d.set_error_func_(4);
        return 0; 
    }
    void reset() override       {}
private:
    int execute() override{
        const auto& d = unit_->deps();
        if(d.open_func_) 
            open_ret_ = d.open_func_(d.ip_, d.port_);
        return open_ret_ ? 0 : -1;
    }
    GrindUnit* unit_;
    bool open_ret_ = false;
};

class GrindConfigurationArgsNode:public ProcessNode{
public:
    explicit GrindConfigurationArgsNode(GrindUnit* unit)
        :ProcessNode("Gind Configuration Args", "Gind Configuration Args")
        ,unit_(unit){}
    int pre_execute() override{
        if(unit_ == nullptr) return -1;
        const auto& d = unit_->deps_;
        if(d.auto_motor_pwm_ == -1 || d.program_data_ == -1) return -1;
        return 0;
    }
    int post_execute() override {return 0;}
    void reset() override{}
private:
    int execute() override{
        const auto& d = unit_->deps_;
        if(d.set_pwm_) d.set_pwm_(d.auto_motor_pwm_);
        if(d.set_prog_func_) d.set_prog_func_(d.program_data_);
        return 0;
    }
    GrindUnit* unit_;
};

class GrindActionNode:public ProcessNode{
public:
    explicit GrindActionNode(GrindUnit* unit)
        :ProcessNode("Grind","Grind")
        ,unit_(unit){}
    int pre_execute() override{
        if(unit_ == nullptr) return -1;
        return 0;
    }
    int post_execute() override {
        return 0;
    }
    void reset() override{}
private:
    int execute() override{
        const auto& d = unit_->deps_;
        if(d.set_flexiv_trig_)
            d.set_flexiv_trig_(0);
        if(d.wait_flexiv_state_ && !d.wait_flexiv_state_(4, d.timeout_ms_)) return -1;
        return 0;
    }
    GrindUnit* unit_;
};
class GrindGetGrindTerminationSignalNode: public ProcessNode{
public:
    explicit GrindGetGrindTerminationSignalNode(GrindUnit* unit)
        :ProcessNode("Get Grind Termination Signal","Get Grind Termination Signal")
        ,unit_(unit){}

    int pre_execute() override{
        if(unit_ == nullptr) return -1;
        return 0;
    }
    int post_execute() override{
        const auto& d = unit_->deps_;
        if(!d.is_run_func_) return 0;
        if(d.is_run_func_()){
            if(d.set_flexiv_trig_) d.set_flexiv_trig_(0);
            if(d.sleep_func_) d.sleep_func_(500);
            if(d.set_flexiv_trig_) d.set_flexiv_trig_(sig_ret_);
        }else {
            if(d.force_set_flexiv_trig_) d.force_set_flexiv_trig_(0);
            if(d.sleep_func_) d.sleep_func_(500);
            if(d.force_set_flexiv_trig_) d.force_set_flexiv_trig_(sig_ret_);
        }
        return 0;
    }
    void reset() override{}
private:
    int execute() override{
        const auto& d = unit_->deps_;
        if(d.get_termination_signal_) 
            sig_ret_ = d.get_termination_signal_();
        if(d.close_func_)d.close_func_();
        return 0;
    }
    GrindUnit* unit_;
    uint8_t sig_ret_;
};
class GrindTerminationNode: public ProcessNode{
public:
    explicit GrindTerminationNode(GrindUnit* unit)
        :ProcessNode("Grind Termination","Grind Termination")
        ,unit_(unit){}
    int pre_execute() override{
        if(unit_ == nullptr) return -1;
        return 0;
    }
    int post_execute() override {
        return 0;
    }
    void reset() override{}
private:
    int execute() override{
        const auto& d = unit_->deps_;
        if(d.wait_flexiv_state_ && !d.wait_flexiv_state_(0, d.timeout_ms_)) return -1;
        if(d.set_prog_func_)d.set_prog_func_(0);
        if(d.set_func_) d.set_func_(0);
        if(d.wait_func_state_ && !d.wait_func_state_(0, d.timeout_ms_))return -1;
        return 0;
    }
    GrindUnit* unit_;
};
GrindUnit::GrindUnit()
    :ProcessUnit(StaticId(),StaticName()){
    AddNode(std::make_shared<GrindOpenConnectionNode>(this));
    AddNode(std::make_shared<GrindConfigurationArgsNode>(this));
    AddNode(std::make_shared<GrindActionNode>(this));
    AddNode(std::make_shared<GrindGetGrindTerminationSignalNode>(this));
    AddNode(std::make_shared<GrindTerminationNode>(this));

    // Default params
    deps_.ip_ = "127.0.0.1";
    deps_.port_ = 8080;
    deps_.auto_motor_pwm_ = 100;
    deps_.program_data_ = 1;

    // Bind methods from MethodRegistry (online = real driver, offline = stub)
    bindDepsFromRegistry();
}

void GrindUnit::bindDepsFromRegistry() {
    auto& reg = meta::MethodRegistry::instance();

    auto f_open = reg.look_up<bool(const std::string&, int)>(meta::kGrindOpen);
    deps_.open_func_ = f_open ? f_open : [](const std::string&, int) { return true; };

    auto f_setfunc = reg.look_up<void(const int&)>(meta::kGrindSetFunc);
    deps_.set_func_ = f_setfunc ? f_setfunc : [](const int&) {};

    auto f_setpwm = reg.look_up<void(const int&)>(meta::kGrindSetPwm);
    deps_.set_pwm_ = f_setpwm ? f_setpwm : [](const int&) {};

    auto f_setprog = reg.look_up<void(uint32_t)>(meta::kGrindSetProg);
    deps_.set_prog_func_ = f_setprog ? f_setprog : [](uint32_t) {};

    auto f_seterr = reg.look_up<void(const int&)>(meta::kGrindSetError);
    deps_.set_error_func_ = f_seterr ? f_seterr : [](const int&) {};

    auto f_waitfunc = reg.look_up<bool(int, int)>(meta::kGrindWaitFuncState);
    deps_.wait_func_state_ = f_waitfunc ? f_waitfunc : [](int, int) { return true; };

    auto f_settrig = reg.look_up<void(int)>(meta::kGrindSetFlexivTrig);
    deps_.set_flexiv_trig_ = f_settrig ? f_settrig : [](int) {};

    auto f_forcetrig = reg.look_up<void(int)>(meta::kGrindForceSetFlexivTrig);
    deps_.force_set_flexiv_trig_ = f_forcetrig ? f_forcetrig : [](int) {};

    auto f_waitflex = reg.look_up<bool(int, int)>(meta::kGrindWaitFlexivState);
    deps_.wait_flexiv_state_ = f_waitflex ? f_waitflex : [](int, int) { return true; };

    auto f_getterm = reg.look_up<uint8_t()>(meta::kGrindGetTermination);
    deps_.get_termination_signal_ = f_getterm ? f_getterm : []() { return 1; };

    auto f_close = reg.look_up<void()>(meta::kGrindClose);
    deps_.close_func_ = f_close ? f_close : []() {};

    auto f_isrun = reg.look_up<bool()>(meta::kGrindIsRun);
    deps_.is_run_func_ = f_isrun ? f_isrun : []() { return true; };

    auto f_sleep = reg.look_up<void(int)>(meta::kGrindSleep);
    deps_.sleep_func_ = f_sleep ? f_sleep : [](int) {};
}
GrindUnit::GrindUnit(GrindDeps deps)
    :ProcessUnit(StaticId(), StaticName()),
    deps_(std::move(deps))
{
    AddNode(std::make_shared<GrindOpenConnectionNode>(this));
    AddNode(std::make_shared<GrindConfigurationArgsNode>(this));
    AddNode(std::make_shared<GrindActionNode>(this));
    AddNode(std::make_shared<GrindGetGrindTerminationSignalNode>(this));
    AddNode(std::make_shared<GrindTerminationNode>(this));
}
WOLIF_REGISTER_PROCESS_UNIT(GrindUnit);
}
}
