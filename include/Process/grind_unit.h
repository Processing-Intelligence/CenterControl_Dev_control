/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

/**
 * @file
 * @brief Grinding process unit (id=4): PWM, flexiv trigger, termination wait.
 */
#ifndef __WOLIF_CENTER_CONTROL_PROCESS_GRIND_UNIT_H__
#define __WOLIF_CENTER_CONTROL_PROCESS_GRIND_UNIT_H__

#include "process_unit.h"
#include <memory>
#include <string>
#include <functional>
#include <atomic>
#include <vector>

namespace wolif{
namespace process{
struct GrindDeps{
    // === PLC write methods: grind.plc.set.<signal> ===
    std::function<void(const int&)> plc_set_function_;
    std::function<void(const int&)> plc_set_motor_pwm_cmd_;
    std::function<void(uint32_t)> plc_set_program_num_;
    std::function<void(const int&)> plc_set_error_;
    std::function<void(int)> plc_set_flexiv_trig_;

    // === PLC wait methods: grind.plc.wait.<signal> ===
    std::function<bool(int, int)> plc_read_function_state_;
    std::function<bool(int, int)> plc_read_flexiv_state_;
    std::function<bool()> plc_read_work_state_;

    // === Flexiv methods: flexiv.* (非夕 Modbus，签名与 FlexivDriver 注册一致) ===
    // 打磨终止信号（release 版语义）：
    //   ref_pos  = 参考轨迹线段点集（每 2 个点一条线段，坐标 mm）
    //   gtc      = 打磨去除量容差(mm)：实际去除量 > 理论量-容差 判完成
    //   type     = 打磨类型（选择 ./depend/<type>/ 下的判量脚本目录）
    //   offset   = [起点缩进, 终点缩进]（mm；非 2 元素时按 0,0 处理）
    //   posn     = 程序号（当前 release 实现未直接使用）
    // 读机器人末端位置(寄存器 84~89, 单位×1000→mm)与数据有效标志(168)，
    // 先向机器人下发目标点位（寄存器 144 起，12 个寄存器 = P1(x,y,z)+P2(x,y,z)）。
    std::function<uint8_t(const std::vector<std::vector<double>>&,
                          double, int32_t, std::vector<double>,
                          int, std::atomic<int>&)> flexiv_get_grind_term_;

    // === PLC open/close ===
    std::function<bool(const std::string&, const int&)> plc_open_;
    std::function<void()> plc_close_;

    // === Flexiv Modbus open/close（每次打磨 run 前打开、结束后关闭，
    //     对应旧 CenterControl::GrindUnit 的 OpenModbus/CloseModbus 生命周期）===
    std::function<int(std::string, int)> flexiv_open_;
    std::function<void()> flexiv_close_;

    // === Local helpers ===
    std::function<void(int)> sleep_;

    // === Config (not device methods) ===
    std::string ip_ = "";
    int port_ = -1;
    int settle_ms = 0;
    int timeout_ms_ = 100;
    int auto_motor_pwm_ = -1;
    int32_t program_data_ = -1;
    // 非夕 Modbus 接入参数（来自 config.json / data.json）
    std::vector<std::vector<double>> grind_ref_pos_;  ///< 参考轨迹线段点集（data.json 按程序号，mm）
    double termination_position_ = 0.01;   ///< gtc：打磨去除量容差(mm)，release 语义
    int32_t grind_type_ = 1;               ///< type：判量脚本目录号（release 用纠偏类型，dev 暂用程序号）
    std::vector<double> grind_offset_;     ///< offset：[起点缩进, 终点缩进]（mm），空=0,0
    int grind_posn_ = 1;                   ///< posn：程序号
    std::string flexiv_ip_ = "";           ///< 非夕 Modbus TCP IP
    int flexiv_port_ = 502;                ///< 非夕 Modbus TCP 端口
};

class GrindOpenConnectionNode;
class GrindConfigurationArgsNode;
class GrindActinNode;
class GrindGetGrindTerminationSignalNode;
class GrindTerminationNode;

class GrindUnit: public ProcessUnit{
public:
    static const char* StaticId() {return "4";}
    static const char* StaticName() {return "grind";}

    GrindUnit();

    /// @brief Device methods this unit depends on.
    std::vector<std::string> getDeps() const override {
        return {
            "grind.plc.set.function",
            "grind.plc.set.motor_pwm_cmd",
            "grind.plc.set.program_num",
            "grind.plc.set.error",
            "grind.plc.set.flexiv_trig",
            "grind.plc.wait.function_state",
            "grind.plc.wait.flexiv_state",
            "grind.plc.wait.work_state",
            "grind.flexiv.get_grind_term",
            "grind.plc.open",
            "grind.plc.close",
        };
    }
    explicit GrindUnit(GrindDeps deps);
    virtual ~GrindUnit() override = default;
    const GrindDeps& deps() const {return deps_;}
    GrindDeps& deps() {return deps_;}

    /// @brief 非夕 Modbus 终止轮询的 stop_state 引用（estop 置 3 可立即打断轮询）。
    std::atomic<int>& flexivStop() { return flexiv_stop_; }

    /// @brief Bind all deps from MethodRegistry, fallback to default stubs if not found.
    void bindDepsFromRegistry();

private:
    GrindDeps deps_;
    std::atomic<int> flexiv_stop_{0};   ///< 传给 flexiv.get.grind_term 的 stop_state
    friend class GrindOpenConnectionNode;
    friend class GrindConfigurationArgsNode;
    friend class GrindActionNode;
    friend class GrindGetGrindTerminationSignalNode;
    friend class GrindTerminationNode;
};
}
}
#endif