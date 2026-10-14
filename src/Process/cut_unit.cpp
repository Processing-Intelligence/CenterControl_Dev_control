/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

#include "cut_unit.h"
#include "Method/method_register.h"
#include "Method/meta.h"
#include "process_unit_factory.h"
#include "process_node.h"
#include <cmath>
#include <unistd.h>

namespace wolif{
namespace process{
class CutOpenConnectionNode: public ProcessNode{
public:
    explicit CutOpenConnectionNode(CutUnit* u)
        :ProcessNode("cut open connecion", "cut open connection"), unit_(u){}
    
    int pre_execute() override {
        if(unit_ == nullptr) return -1;
        return 0;
    }

    int post_execute() override {return 0;}
    void reset() override {}
private:
    int execute() override {
        const auto& d = unit_->deps();
        if(d.plc_open_ && !d.plc_open_( d.ip_, d.port_))return -1;
        return 0;
    }
    CutUnit* unit_;
};
class CutActionNode: public ProcessNode{
public:
    explicit CutActionNode(CutUnit* u)
        :ProcessNode("cut action", "cut action"), unit_(u){}
    int pre_execute() override {
        if(unit_ == nullptr || unit_->deps_.data_ == -1) return -1;
        return 0;
    }
    int post_execute() override {return 0;}
    void reset() override {}
private:
    int execute() override {
        const auto& d = unit_->deps();
        if(d.plc_set_function_) d.plc_set_function_(5);
        if(d.plc_read_function_state_ && !d.plc_read_function_state_(5, d.timeout_ms_)) return -1;
        if(d.plc_set_program_num_ )d.plc_set_program_num_(d.data_);
        if(d.plc_set_flexiv_trig_)d.plc_set_flexiv_trig_(0);
        usleep(d.settle_ms_ * 1000);
        if(d.plc_set_flexiv_trig_) d.plc_set_flexiv_trig_(5);
        if(d.plc_read_flexiv_state_ && !d.plc_read_flexiv_state_(5, d.timeout_ms_)) return -1;
        return 0; 
    }
    CutUnit* unit_;
};
class CutGetTerminationSignalNode : public ProcessNode {
public:
    explicit CutGetTerminationSignalNode(CutUnit* unit)
        :ProcessNode("cut get termination signal", "cut get termination signal")
        ,unit_(unit){}
    
    int pre_execute() override {
        if(unit_ == nullptr || unit_->deps_.data_ == -1) return -1;
        return 0;
    }

    int post_execute() override {
        const auto& d= unit_->deps_;
        if(!d.plc_read_work_state_) return 0;
        if(d.plc_read_work_state_()) {
            if(d.plc_set_flexiv_trig_) d.plc_set_flexiv_trig_(0);
            usleep(d.settle_ms_ * 1000);
            if(d.plc_set_flexiv_trig_) d.plc_set_flexiv_trig_(sig_ret_);
        }else {
            if(d.plc_set_flexiv_trig_) d.plc_set_flexiv_trig_(0);
            usleep(d.settle_ms_ * 1000);
            if(d.plc_set_flexiv_trig_) d.plc_set_flexiv_trig_(sig_ret_);
        }
        return 0;
    }

    void reset() override {}
private:
    int execute() override {
        const auto& d = unit_->deps_;
        if(d.flexiv_get_cut_term_) sig_ret_ = d.flexiv_get_cut_term_();
        if(d.plc_close_) d.plc_close_();
        return 0;
    }
    CutUnit* unit_;
    uint8_t sig_ret_;
};
class CutTerminationNode: public ProcessNode {
public:
    explicit CutTerminationNode(CutUnit* unit)
        : ProcessNode("cut termination", "cut termination")
        , unit_(unit) {}

    int pre_execute() override {
        if(unit_ == nullptr) return -1;
        return 0;
    }

    int post_execute() override {
        return 0;
    }

    void reset() override {}
private:
    int execute() override {
        const auto& d = unit_->deps_;
        if(d.plc_read_flexiv_state_ && !d.plc_read_flexiv_state_(0, d.timeout_ms_)) return -1;
        if(d.plc_set_program_num_)d.plc_set_program_num_(0);
        if(d.plc_set_function_) d.plc_set_function_(0);
        if(d.plc_read_function_state_ && !d.plc_read_function_state_(0, d.timeout_ms_))return -1;
        return 0;
    }
    CutUnit* unit_;
};

CutUnit::CutUnit()
    : ProcessUnit(StaticId(), StaticName()) {
    AddNode(std::make_shared<CutOpenConnectionNode>(this));
    AddNode(std::make_shared<CutActionNode>(this));
    AddNode(std::make_shared<CutGetTerminationSignalNode>(this));
    AddNode(std::make_shared<CutTerminationNode>(this));

    // Default params
    deps_.ip_ = "127.0.0.1";
    deps_.port_ = 8080;
    deps_.data_ = 1;

    // Bind methods from MethodRegistry (online = real driver, offline = stub)
}

void CutUnit::bindDepsFromRegistry() {
    auto& reg = wolif::meta::MethodRegistry::instance();

    auto f_open = reg.look_up<bool(const std::string&, const int&)>(wolif::meta::kCutOpen);
    deps_.plc_open_ = f_open ? f_open : [](const std::string&, const int&) { return true; };

    auto f_setfunc = reg.look_up<void(const int&)>(wolif::meta::kCutSetFunc);
    deps_.plc_set_function_ = f_setfunc ? f_setfunc : [](const int&) {};

    auto f_waitfunc = reg.look_up<bool(const int&, const int&)>(wolif::meta::kCutWaitFuncState);
    deps_.plc_read_function_state_ = f_waitfunc ? f_waitfunc : [](const int&, const int&) { return true; };

    auto f_setprog = reg.look_up<void(int32_t)>(wolif::meta::kCutSetProg);
    deps_.plc_set_program_num_ = f_setprog ? f_setprog : [](int32_t) {};

    auto f_settrig = reg.look_up<void(const int&)>(wolif::meta::kCutSetFlexivTrig);
    deps_.plc_set_flexiv_trig_ = f_settrig ? f_settrig : [](const int&) {};

    auto f_waitflex = reg.look_up<bool(const int&, const int&)>(wolif::meta::kCutWaitFlexivState);
    deps_.plc_read_flexiv_state_ = f_waitflex ? f_waitflex : [](const int&, const int&) { return true; };

    auto f_getterm = reg.look_up<uint8_t()>(wolif::meta::kCutGetTermination);
    deps_.flexiv_get_cut_term_ = f_getterm ? f_getterm : []() -> uint8_t { return 1; };

    auto f_close = reg.look_up<void()>(wolif::meta::kCutClose);
    deps_.plc_close_ = f_close ? f_close : []() {};

    auto f_isrun = reg.look_up<bool()>(wolif::meta::kCutIsRun);
    deps_.plc_read_work_state_ = f_isrun ? f_isrun : []() { return true; };

    auto f_forcetrig = reg.look_up<void(const int&)>(wolif::meta::kCutForceSetFlexivTrig);
    deps_.plc_set_flexiv_trig_ = f_forcetrig ? f_forcetrig : [](const int&) {};
}

CutUnit::CutUnit(CutDeps deps)
    : ProcessUnit(StaticId(), StaticName()), deps_(deps) {
    AddNode(std::make_shared<CutOpenConnectionNode>(this));
    AddNode(std::make_shared<CutActionNode>(this));
    AddNode(std::make_shared<CutGetTerminationSignalNode>(this));
    AddNode(std::make_shared<CutTerminationNode>(this));
}

WOLIF_REGISTER_PROCESS_UNIT(CutUnit);
}
}
