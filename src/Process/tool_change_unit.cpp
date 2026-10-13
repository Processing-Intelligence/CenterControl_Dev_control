/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

#include "tool_change_unit.h"
#include "Method/method_register.h"
#include "Method/meta.h"
#include "process_unit_factory.h"
#include "process_node.h"
#include <cmath>
#include <unistd.h>

namespace wolif {
namespace process {
class ToolChangePrepareNode: public ProcessNode{
public:
    explicit ToolChangePrepareNode(ToolChangeUnit* unit)
        : ProcessNode("tool change prepare", "tool change prepare")
        , unit_(unit){}

    int pre_execute() override{
        if(unit_ == nullptr || unit_->deps().data_ == -1) return -1;
        return 0;
    }

    int post_execute() override {return 0;}
    void reset() override {}
private:
    int execute() override{
        const auto& d = unit_->deps();
        if(d.set_func_) d.set_func_(6);
        if(d.wait_func_state_ && !d.wait_func_state_(6, d.timeout_ms_)) return -1;
        if(d.set_prog_num_) d.set_prog_num_(d.data_);
        return 0;
    }
    ToolChangeUnit* unit_;
};

class ToolChangeGetPosNode: public ProcessNode{
public:
    explicit ToolChangeGetPosNode(ToolChangeUnit* unit)
        : ProcessNode("tool change", "tool change")
        , unit_(unit){}
    
    int pre_execute() override {
        const auto& d = unit_->deps();
        if(unit_ == nullptr || d.data_ == -1) return -1;
        return 0;
    }
    int post_execute() override {
        const auto& d = unit_->deps();
        if(d.pos_ == 0) return -1;
        return 0;
    }
    void reset() override {}
private:
    int execute() override {
        auto& d = unit_->deps();
        if(d.get_tool_pos_) d.pos_ = d.get_tool_pos_(d.data_);
        return 0;
    }
    ToolChangeUnit* unit_;
   
};

class ToolChangeNode: public ProcessNode {
public:
    explicit ToolChangeNode(ToolChangeUnit* unit)
        : ProcessNode("tool change", "tool change")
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
        if(d.set_prog_pos_) d.set_prog_pos_(d.pos_);
        if(d.set_flexiv_trig_) d.set_flexiv_trig_(0);
        usleep(d.settle_ms_ * 1000);
        if(d.set_flexiv_trig_) d.set_flexiv_trig_(6);
        usleep(d.settle_ms_ * 1000);
        if(d.wait_tool_pos_state2_ && !d.wait_tool_pos_state2_(1, 2, d.timeout_ms_)) return -1;
        return 0;
    }
    ToolChangeUnit* unit_;
};

class ToolChangeIsRunNode: public ConditionNode{
public:
    explicit ToolChangeIsRunNode(ToolChangeUnit* unit)
        : ConditionNode("tool change is run", "tool change is run")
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
        if(d.is_run_func_ && !d.is_run_func_() ) return -1;
        return 0;
    }
    ToolChangeUnit* unit_;
};
class ToolChangeCheckPosNode: public ConditionNode{
public:
    explicit ToolChangeCheckPosNode(ToolChangeUnit* unit)
        : ConditionNode("tool change check pos", "tool change check pos")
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
        if(d.wait_tool_pos_state1_ && d.wait_tool_pos_state1_(1))return -1;
        return 0;
    }
    ToolChangeUnit* unit_;
};

class ToolChangeActionNode: public SpinNode{
public:
    explicit ToolChangeActionNode(ToolChangeUnit* unit)
        : SpinNode("tool change action", "tool change action")
        , unit_(unit){
            add_condition_node(std::make_shared<ToolChangeIsRunNode>(unit));
            add_condition_node(std::make_shared<ToolChangeCheckPosNode>(unit));
            add_execute_node(std::make_shared<ToolChangeGetPosNode>(unit));
            add_execute_node(std::make_shared<ToolChangeNode>(unit));
        }
    
    int pre_execute() override {
        if(unit_ == nullptr) return -1;
        return 0;
    }
    int post_execute() override {return 0;}
    void reset() override {}
private:
    ToolChangeUnit* unit_;
};

class ToolChangePostNode: public ProcessNode{
public:
    explicit ToolChangePostNode(ToolChangeUnit* unit)
        : ProcessNode("tool change post", "tool change post")
        , unit_(unit){
    }

    int pre_execute() override {
        if(unit_ == nullptr) return -1;
        return 0;
    }

    int post_execute() override {return 0;}
    void reset() override {}
private:
    int execute() override {
        const auto& d = unit_->deps();
        if(d.wait_flexiv_state_ && !d.wait_flexiv_state_(6, d.timeout_ms_)) return -1;
        if(d.wait_flexiv_state_ && !d.wait_flexiv_state_(0, d.timeout_ms_)) return -1;
        if(d.set_prog_num_) d.set_prog_num_(0);
        if(d.set_prog_pos_) d.set_prog_pos_(0);
        if(d.set_func_) d.set_func_(0);
        if(d.wait_func_state_ && !d.wait_func_state_(0, d.timeout_ms_)) return -1;
        return 0;
    }
    ToolChangeUnit* unit_;
};

ToolChangeUnit::ToolChangeUnit(): ProcessUnit(StaticId(), StaticName()){
    AddNode(std::make_shared<ToolChangePrepareNode>(this));
    AddNode(std::make_shared<ToolChangeActionNode>(this));
    AddNode(std::make_shared<ToolChangePostNode>(this));

    // Default params
    deps_.data_ = 0;
    deps_.pos_ = 1;

    // Bind methods from MethodRegistry (online = real driver, offline = stub)
    bindDepsFromRegistry();
}

void ToolChangeUnit::bindDepsFromRegistry() {
    auto& reg = wolif::meta::MethodRegistry::instance();

    auto f_getpos = reg.look_up<uint8_t(int32_t)>(wolif::meta::kToolChangeGetToolPos);
    deps_.get_tool_pos_ = f_getpos ? f_getpos : [](int32_t) -> uint8_t { return 1; };

    auto f_setfunc = reg.look_up<void(const int&)>(wolif::meta::kToolChangeSetFunc);
    deps_.set_func_ = f_setfunc ? f_setfunc : [](const int&) {};

    auto f_waitfunc = reg.look_up<bool(const int&, const int&)>(wolif::meta::kToolChangeWaitFuncState);
    deps_.wait_func_state_ = f_waitfunc ? f_waitfunc : [](const int&, const int&) { return true; };

    auto f_setprognum = reg.look_up<void(int32_t)>(wolif::meta::kToolChangeSetProgNum);
    deps_.set_prog_num_ = f_setprognum ? f_setprognum : [](int32_t) {};

    auto f_setprogpos = reg.look_up<void(uint8_t)>(wolif::meta::kToolChangeSetProgPos);
    deps_.set_prog_pos_ = f_setprogpos ? f_setprogpos : [](uint8_t) {};

    auto f_settrig = reg.look_up<void(const int&)>(wolif::meta::kToolChangeSetFlexivTrig);
    deps_.set_flexiv_trig_ = f_settrig ? f_settrig : [](const int&) {};

    auto f_waitpos1 = reg.look_up<bool(const int&)>(wolif::meta::kToolChangeWaitToolPos1);
    deps_.wait_tool_pos_state1_ = f_waitpos1 ? f_waitpos1 : [](const int&) { return true; };

    auto f_isrun = reg.look_up<bool()>(wolif::meta::kToolChangeIsRun);
    deps_.is_run_func_ = f_isrun ? f_isrun : []() { return true; };

    auto f_waitpos2 = reg.look_up<bool(const int&, const int&, const int&)>(wolif::meta::kToolChangeWaitToolPos2);
    deps_.wait_tool_pos_state2_ = f_waitpos2 ? f_waitpos2 : [](const int&, const int&, const int&) { return true; };

    auto f_waitflex = reg.look_up<bool(const int&, int)>(wolif::meta::kToolChangeWaitFlexivState);
    deps_.wait_flexiv_state_ = f_waitflex ? f_waitflex : [](const int&, int) { return true; };
}

ToolChangeUnit::ToolChangeUnit(ToolChangeDeps deps): ProcessUnit(StaticId(), StaticName()), deps_(deps){
    AddNode(std::make_shared<ToolChangePrepareNode>(this));
    AddNode(std::make_shared<ToolChangeActionNode>(this));
    AddNode(std::make_shared<ToolChangePostNode>(this));
}
WOLIF_REGISTER_PROCESS_UNIT(ToolChangeUnit);
}
}