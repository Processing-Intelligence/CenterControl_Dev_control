/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

#include "cut_unit.h"
#include "Method/method_register.h"
#include "Method/meta.h"
#include "process_unit_factory.h"
#include "process_node.h"
#include "cc_log.h"
#include "Event/event_bus.h"
#include "Event/events.h"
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
        // P0：统一发 FlexivTrig=2（停止/结束），不发 sig_ret_
        // 原因同 GrindUnit：异常返回值不能直接当触发信号发回 PLC
        if (sig_ret_ != 2) {
            CC::Log::Error("Cut abnormal termination sig={}, force FlexivTrig=2 (stop)", sig_ret_);
        }
        if(d.plc_read_work_state_()) {
            if(d.plc_set_flexiv_trig_) d.plc_set_flexiv_trig_(0);
            usleep(d.settle_ms_ * 1000);
            if(d.plc_set_flexiv_trig_) d.plc_set_flexiv_trig_(2);
        }else {
            if(d.plc_set_flexiv_trig_) d.plc_set_flexiv_trig_(0);
            usleep(d.settle_ms_ * 1000);
            if(d.plc_set_flexiv_trig_) d.plc_set_flexiv_trig_(2);
        }
        return 0;
    }

    void reset() override {}
private:
    int execute() override {
        const auto& d = unit_->deps_;
        // 每次 run 重置 stop_state（默认 0=运行中；estop 置 3 立即打断 Modbus 轮询）
        unit_->flexiv_stop_.store(0);
        auto estopHandle = wolif::event::EventBus::instance().subscribe<wolif::event::EstopEvent>(
            wolif::event::topic::kEstop, [this](const wolif::event::EstopEvent& ev){
                if (ev.active) unit_->flexiv_stop_.store(3);
            });

        // 非夕 Modbus 接入：打开连接（幂等）→ 读切割终止信号 → 关闭连接，
        // 对应旧 CenterControl::CutUnit 的 OpenModbus/GetCutTerminationSignal/CloseModbus。
        if (d.flexiv_open_) {
            if (d.flexiv_open_(d.flexiv_ip_, d.flexiv_port_) != 0) {
                CC::Log::Error("Cut: Flexiv Modbus open failed ({}:{}), termination failed",
                               d.flexiv_ip_, d.flexiv_port_);
                sig_ret_ = 3;
            } else if (d.flexiv_get_cut_term_) {
                sig_ret_ = d.flexiv_get_cut_term_(d.termination_force_, unit_->flexivStop());
            } else {
                sig_ret_ = 3;
            }
        } else {
            sig_ret_ = 3;
        }
        if (d.flexiv_close_) d.flexiv_close_();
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

    // flexiv Modbus open/close（签名与 FlexivDriver 注册的 flexiv.open.connection 一致）
    auto f_flexiv_open = reg.look_up<int(std::string, int)>(wolif::meta::kFlexivOpen);
    deps_.flexiv_open_ = f_flexiv_open ? f_flexiv_open : [](std::string, int) { return -1; };
    auto f_flexiv_close = reg.look_up<void()>(wolif::meta::kFlexivClose);
    deps_.flexiv_close_ = f_flexiv_close ? f_flexiv_close : []() {};

    // get_termination (flexiv device): 非夕 Modbus 读切割终止信号。
    // meta 名与签名都必须匹配 FlexivDriver 注册的 flexiv.get.cut_term /
    // uint8_t(double, std::atomic<int>&)（MethodRegistry 按 std::function 类型
    // 做 any_cast，键或签名不一致都会静默落到 stub）。
    auto f_getterm = reg.look_up<uint8_t(double, std::atomic<int>&)>(
        wolif::meta::kFlexivGetCutTerm);
    deps_.flexiv_get_cut_term_ =
        f_getterm ? f_getterm : [](double, std::atomic<int>&) -> uint8_t { return 1; };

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
