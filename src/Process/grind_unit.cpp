/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

#include "process_unit_factory.h"
#include "Method/method_register.h"
#include "Method/meta.h"
#include "grind_unit.h"
#include "Scheduler/device_loader.h"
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
        if(d.plc_set_error_) d.plc_set_error_(4);
        return 0; 
    }
    void reset() override       {}
private:
    int execute() override{
        const auto& d = unit_->deps();
        if(d.plc_open_) 
            open_ret_ = d.plc_open_(d.ip_, d.port_);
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
        if(d.plc_set_motor_pwm_cmd_) d.plc_set_motor_pwm_cmd_(d.auto_motor_pwm_);
        if(d.plc_set_program_num_) d.plc_set_program_num_(d.program_data_);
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
        if(d.plc_set_flexiv_trig_)
            d.plc_set_flexiv_trig_(0);
        if(d.plc_read_flexiv_state_ && !d.plc_read_flexiv_state_(4, d.timeout_ms_)) return -1;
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
        if(!d.plc_read_work_state_) return 0;
        if(d.plc_read_work_state_()){
            if(d.plc_set_flexiv_trig_) d.plc_set_flexiv_trig_(0);
            if(d.sleep_) d.sleep_(500);
            if(d.plc_set_flexiv_trig_) d.plc_set_flexiv_trig_(sig_ret_);
        }else {
            if(d.plc_set_flexiv_trig_) d.plc_set_flexiv_trig_(0);
            if(d.sleep_) d.sleep_(500);
            if(d.plc_set_flexiv_trig_) d.plc_set_flexiv_trig_(sig_ret_);
        }
        return 0;
    }
    void reset() override{}
private:
    int execute() override{
        const auto& d = unit_->deps_;
        if(d.flexiv_get_grind_term_) 
            sig_ret_ = d.flexiv_get_grind_term_();
        if(d.plc_close_)d.plc_close_();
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
        if(d.plc_read_flexiv_state_ && !d.plc_read_flexiv_state_(0, d.timeout_ms_)) return -1;
        if(d.plc_set_program_num_)d.plc_set_program_num_(0);
        if(d.plc_set_function_) d.plc_set_function_(0);
        if(d.plc_read_function_state_ && !d.plc_read_function_state_(0, d.timeout_ms_))return -1;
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
}

void GrindUnit::bindDepsFromRegistry() {

    // === PLC write methods (set_xxx -> plc.write.xxx) ===
    deps_.plc_set_function_ = scheduler::DeviceLoader::bindSetPlc<int>("function");
    deps_.plc_set_motor_pwm_cmd_ = scheduler::DeviceLoader::bindSetPlc<int>("motor_pwm_cmd");
    deps_.plc_set_program_num_ = scheduler::DeviceLoader::bindSetPlc<uint32_t>("program_num");
    deps_.plc_set_error_ = scheduler::DeviceLoader::bindSetPlc<int>("error");
    deps_.plc_set_flexiv_trig_ = scheduler::DeviceLoader::bindSetPlc<int>("flexiv_trig");
    deps_.plc_set_flexiv_trig_ = scheduler::DeviceLoader::bindSetPlc<int>("flexiv_trig");

    // === PLC wait methods (wait_xxx -> plc.read.xxx, poll until target) ===
    deps_.plc_read_function_state_ = scheduler::DeviceLoader::bindWaitPlc<uint8_t>("function_state", 1);
    deps_.plc_read_flexiv_state_ = scheduler::DeviceLoader::bindWaitPlc<uint8_t>("flexiv_state", 1);

    // === Special methods (not standard read/write) ===
    auto& reg = meta::MethodRegistry::instance();

    // open/close
    auto f_open = reg.look_up<bool(const std::string&, int)>(meta::kPlcOpen);
    deps_.plc_open_ = f_open ? f_open : [](const std::string&, int) { return true; };
    auto f_close = reg.look_up<void()>(meta::kPlcClose);
    deps_.plc_close_ = f_close ? f_close : []() {};

    // get_termination (flexiv device)
    auto f_getterm = reg.look_up<uint8_t()>(meta::kFlexivGetGrindTerm);
    deps_.flexiv_get_grind_term_ = f_getterm ? f_getterm : []() { return 1; };

    // is_run (read work_state)
    deps_.plc_read_work_state_ = scheduler::DeviceLoader::bindReadPlc<bool>("work_state");

    // sleep (local delay, no device)
    deps_.sleep_ = [](int ms) {
        std::this_thread::sleep_for(std::chrono::milliseconds(ms));
    };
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
