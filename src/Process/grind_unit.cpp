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
#include "cc_log.h"
#include "Event/event_bus.h"
#include "Event/events.h"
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
        // P0：统一发 FlexivTrig=2（停止/结束）
        // 原因：sig_ret_=4 是 GetGrindTerminationSignal 的异常返回值
        // （超时/卡死/重连失败），直接写 FlexivTrig=4 等于"再次启动打磨"，
        // 会导致过磨事故。正常完成也是 2，异常也必须发 2。
        if (sig_ret_ != 2) {
            CC::Log::Error("Grind abnormal termination sig={}, force FlexivTrig=2 (stop)", sig_ret_);
        }
        if(d.plc_read_work_state_()){
            if(d.plc_set_flexiv_trig_) d.plc_set_flexiv_trig_(0);
            if(d.sleep_) d.sleep_(500);
            if(d.plc_set_flexiv_trig_) d.plc_set_flexiv_trig_(2);
        }else {
            if(d.plc_set_flexiv_trig_) d.plc_set_flexiv_trig_(0);
            if(d.sleep_) d.sleep_(500);
            if(d.plc_set_flexiv_trig_) d.plc_set_flexiv_trig_(2);
        }
        return 0;
    }
    void reset() override{}
private:
    int execute() override{
        const auto& d = unit_->deps_;
        // 每次 run 重置 stop_state（默认 0=运行中；estop 置 3 立即打断 Modbus 轮询）
        unit_->flexiv_stop_.store(0);
        auto estopHandle = wolif::event::EventBus::instance().subscribe<wolif::event::EstopEvent>(
            wolif::event::topic::kEstop, [this](const wolif::event::EstopEvent& ev){
                if (ev.active) unit_->flexiv_stop_.store(3);
            });

        // 非夕 Modbus 接入：打开连接（幂等）→ 读打磨终止信号 → 关闭连接，
        // 对应旧 CenterControl::GrindUnit 的 OpenModbus/GetGrindTerminationSignal/CloseModbus。
        // release 版 GetGrindTerminationSignal 内部会先向机器人下发目标点位
        // （modbus_write 寄存器 144 起 12 个 = P1(x,y,z)+P2(x,y,z)）再轮询判量。
        if (d.flexiv_open_) {
            if (d.flexiv_open_(d.flexiv_ip_, d.flexiv_port_) != 0) {
                CC::Log::Error("Grind: Flexiv Modbus open failed ({}:{}), set error=4",
                               d.flexiv_ip_, d.flexiv_port_);
                if (d.plc_set_error_) d.plc_set_error_(4);
                sig_ret_ = 3;
            } else {
                if (d.grind_ref_pos_.size() < 2 || (d.grind_ref_pos_.size() % 2) != 0) {
                    // 参考轨迹线段集缺失或格式错（需至少 2 个点且成对出现），
                    // 无法计算理论打磨量，按终止失败处理（release 版同样返回 3）。
                    CC::Log::Error("Grind: grind reference segments missing/invalid (program {}, {} pts), termination failed",
                                   d.program_data_, d.grind_ref_pos_.size());
                    sig_ret_ = 3;
                } else if (d.flexiv_get_grind_term_) {
                    sig_ret_ = d.flexiv_get_grind_term_(d.grind_ref_pos_,
                                                        d.termination_position_,
                                                        d.grind_type_,
                                                        d.grind_offset_,
                                                        d.grind_posn_,
                                                        unit_->flexivStop());
                } else {
                    sig_ret_ = 3;
                }
            }
        } else {
            sig_ret_ = 3;
        }
        if (d.flexiv_close_) d.flexiv_close_();
        if (d.plc_close_)d.plc_close_();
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

    // flexiv Modbus open/close（签名与 FlexivDriver 注册的 flexiv.open.connection 一致）
    auto f_flexiv_open = reg.look_up<int(std::string, int)>(meta::kFlexivOpen);
    deps_.flexiv_open_ = f_flexiv_open ? f_flexiv_open : [](std::string, int) { return -1; };
    auto f_flexiv_close = reg.look_up<void()>(meta::kFlexivClose);
    deps_.flexiv_close_ = f_flexiv_close ? f_flexiv_close : []() {};

    // get_termination (flexiv device): 非夕 Modbus 读打磨终止信号（release 版签名）。
    // 签名必须与 FlexivDriver 注册的
    //   uint8_t(const std::vector<std::vector<double>>&, double, int32_t,
    //           std::vector<double>, int, std::atomic<int>&)
    // 完全一致（MethodRegistry 按 std::function 类型做 any_cast，不一致会静默落到 stub）。
    auto f_getterm = reg.look_up<uint8_t(const std::vector<std::vector<double>>&,
                                         double, int32_t, std::vector<double>,
                                         int, std::atomic<int>&)>(
        meta::kFlexivGetGrindTerm);
    deps_.flexiv_get_grind_term_ =
        f_getterm ? f_getterm
                  : [](const std::vector<std::vector<double>>&, double, int32_t,
                       std::vector<double>, int, std::atomic<int>&) { return 1; };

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
