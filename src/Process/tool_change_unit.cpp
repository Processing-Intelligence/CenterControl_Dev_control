/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

#include "tool_change_unit.h"
#include "Scheduler/device_loader.h"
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
        if(d.plc_set_program_num_) d.plc_set_program_num_(6);
        if(d.plc_read_function_state_ && !unit_->waitFor(d.plc_read_function_state_, 6, d.timeout_ms_)) return -1;
        if(d.plc_set_program_num_) d.plc_set_program_num_(d.data_);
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
        std::cout << "[DEBUG] GetPosNode::pre_execute: data_=" << (int)d.data_ << std::endl;
        if(unit_ == nullptr || d.data_ == -1) {
            std::cout << "[DEBUG] GetPosNode::pre_execute: FAILED" << std::endl;
            return -1;
        }
        return 0;
    }
    int post_execute() override {
        const auto& d = unit_->deps();
        std::cout << "[DEBUG] GetPosNode::post_execute: pos_=" << (int)d.pos_ << std::endl;
        if(d.pos_ == 0) {
            std::cout << "[DEBUG] GetPosNode::post_execute: FAILED (pos_==0)" << std::endl;
            return -1;
        }
        return 0;
    }
    void reset() override {}
private:
    int execute() override {
        auto& d = unit_->deps();
        std::cout << "[DEBUG] GetPosNode::execute: plc_read_tool_pos_state_ is "
                  << (d.plc_read_tool_pos_state_ ? "bound" : "empty") << std::endl;
        if(d.plc_read_tool_pos_state_) {
            d.pos_ = d.plc_read_tool_pos_state_();
            std::cout << "[DEBUG] GetPosNode::execute: read pos_=" << (int)d.pos_ << std::endl;
        }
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
        if(d.plc_set_program_pos_) d.plc_set_program_pos_(d.pos_);
        if(d.plc_set_flexiv_trig_) d.plc_set_flexiv_trig_(0);
        usleep(d.settle_ms_ * 1000);
        if(d.plc_set_flexiv_trig_) d.plc_set_flexiv_trig_(6);
        usleep(d.settle_ms_ * 1000);
        std::cout << "[DEBUG] ToolChangeNode: waiting for tool_pos_state == 1" << std::endl;
        if(d.plc_read_tool_pos_state_) {
            uint8_t val = d.plc_read_tool_pos_state_();
            std::cout << "[DEBUG] ToolChangeNode: read tool_pos_state = " << (int)val << std::endl;
        }
        if(d.plc_read_tool_pos_state_ && !unit_->waitFor(d.plc_read_tool_pos_state_, 1, d.timeout_ms_)) {
            std::cout << "[DEBUG] ToolChangeNode: waitFor FAILED" << std::endl;
            return -1;
        }
        return 0;
    }
    ToolChangeUnit* unit_;
};

class ToolChangeIsRunNode: public ConditionNode{
public:
    explicit ToolChangeIsRunNode(ToolChangeUnit* unit)
        : ConditionNode("tool change is run", "tool change is run")
        , unit_(unit)
        , is_aborted_(false) {
        // Subscribe to EstopEvent: if estop triggered, abort the loop
        estop_sub_ = wolif::event::EventBus::instance().subscribe<wolif::event::EstopEvent>(
            wolif::event::topic::kEstop,
            [this](const wolif::event::EstopEvent& ev) {
                if (ev.active) {
                    is_aborted_ = true;
                }
            });
    }
    
    int pre_execute() override {
        if(unit_ == nullptr) return -1;
        is_aborted_ = false;  // reset on new run
        return 0;
    }
    int post_execute() override {return 0;}
    void reset() override { is_aborted_ = false; }
private:
    int execute() override {
        // IsRun: not aborted = continue loop (return 0), aborted = exit (return non-zero)
        if (is_aborted_) return 1;  // estop triggered: exit loop
        return 0;  // still running: continue loop
    }
    ToolChangeUnit* unit_;
    bool is_aborted_;
    wolif::event::SubscriptionHandle estop_sub_;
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
        // CheckPos: not at target = continue loop (return 0), at target = exit (return non-zero)
        if(d.plc_read_tool_pos_state_) {
            uint8_t val = d.plc_read_tool_pos_state_();
            if (val == 1) return 1;  // reached target: exit loop
        }
        return 0;  // not yet: continue loop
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
        if(d.plc_read_flexiv_state_ && !unit_->waitFor(d.plc_read_flexiv_state_, 6, d.timeout_ms_)) return -1;
        if(d.plc_read_flexiv_state_ && !unit_->waitFor(d.plc_read_flexiv_state_, 6, d.timeout_ms_)) return -1;  // stub: return 6
        if(d.plc_set_program_num_) d.plc_set_program_num_(0);
        if(d.plc_set_program_pos_) d.plc_set_program_pos_(0);
        if(d.plc_set_function_) d.plc_set_function_(0);  // was duplicate program_num, should be function
        if(d.plc_read_function_state_ && !unit_->waitFor(d.plc_read_function_state_, 6, d.timeout_ms_)) return -1;  // stub: return 6

        // Publish event: tool change completed, let RecipeManager update tool magazine
        wolif::event::ToolChangeEvent ev;
        ev.tool_pos = unit_->deps().pos_;
        ev.success = true;
        ev.unit_name = "tool_change";
        wolif::event::EventBus::instance().publish(wolif::event::topic::kToolChange, ev);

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
}

void ToolChangeUnit::bindDepsFromRegistry() {
    using namespace wolif::scheduler;

    // Read methods (bound from "wait" meta-names, DeviceLoader maps wait->read)
    deps_.plc_read_function_state_ = DeviceLoader::bindRead<uint8_t>("plc", "function_state");
    deps_.plc_read_tool_pos_state_ = DeviceLoader::bindRead<uint8_t>("plc", "tool_pos_state");
    // work_state is not a PLC point - it's driven by EstopEvent bus
    // deps_.plc_read_work_state_ = DeviceLoader::bindRead<uint8_t>("plc", "work_state");
    deps_.plc_read_flexiv_state_ = DeviceLoader::bindRead<uint8_t>("plc", "flexiv_state");

    // Write methods
    deps_.plc_set_function_ = DeviceLoader::bindSet<int>("plc", "function");
    deps_.plc_set_program_num_ = DeviceLoader::bindSet<int>("plc", "program_num");
    deps_.plc_set_program_pos_ = DeviceLoader::bindSet<uint8_t>("plc", "program_pos");
    deps_.plc_set_flexiv_trig_ = DeviceLoader::bindSet<int>("plc", "flexiv_trig");
}

ToolChangeUnit::ToolChangeUnit(ToolChangeDeps deps): ProcessUnit(StaticId(), StaticName()), deps_(deps){
    AddNode(std::make_shared<ToolChangePrepareNode>(this));
    AddNode(std::make_shared<ToolChangeActionNode>(this));
    AddNode(std::make_shared<ToolChangePostNode>(this));
}
WOLIF_REGISTER_PROCESS_UNIT(ToolChangeUnit);
}
}