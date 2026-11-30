/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

#include "Device/flexiv_driver.h"

#include "Device/device_meta_ext.h"
#include "Method/meta.h"

#include <sstream>

namespace wolif {
namespace device {

// ── flexiv.req 请求分发：执行注册方法 → 回发 flexiv.resp ──
void FlexivDriver::HandleFlexivRequest(const wolif::event::FlexivRequestEvent& req)
{
    auto& bus = wolif::event::EventBus::instance();
    auto& reg = wolif::meta::MethodRegistry::instance();

    wolif::event::FlexivResponseEvent resp;
    resp.action = req.action;

    if (req.action == "open") {
        auto fn = reg.look_up<int(std::string, int)>(meta::kFlexivOpen);
        if (!fn) { resp.message = "flexiv.open.connection 未注册（设备离线？）"; bus.publish(wolif::event::topic::kFlexivResp, resp); return; }
        const int rc = fn(req.ip, req.port);
        resp.rc = rc; resp.ok = (rc == 0);
        resp.message = rc == 0 ? "连接成功 " + req.ip + ":" + std::to_string(req.port)
                               : "连接失败 rc=" + std::to_string(rc);
    } else if (req.action == "close") {
        auto fn = reg.look_up<void()>(meta::kFlexivClose);
        if (!fn) { resp.message = "flexiv.close.connection 未注册（设备离线？）"; bus.publish(wolif::event::topic::kFlexivResp, resp); return; }
        fn();
        resp.ok = true;
        resp.message = "已关闭 Modbus 连接";
    } else if (req.action == "move") {
        auto fn = reg.look_up<int(const std::vector<double>&, const std::vector<double>&)>(meta::kFlexivMove);
        if (!fn) { resp.message = "flexiv.move.robot 未注册（设备离线？）"; bus.publish(wolif::event::topic::kFlexivResp, resp); return; }
        const int rc = fn(req.p1, req.p2);
        resp.rc = rc; resp.ok = (rc == 0);
        if (resp.ok) {
            auto fmt3 = [](const std::vector<double>& p) {
                std::ostringstream os;
                os << "(";
                for (int i = 0; i < 3; ++i) {
                    os << (i > 0 ? "," : "")
                       << (p.size() > (size_t)i ? p[i] : 0.0);
                }
                os << ")";
                return os.str();
            };
            resp.message = "已下发目标点位 P1" + fmt3(req.p1) + " → P2" + fmt3(req.p2) + " mm";
        } else {
            resp.message = "下发失败 rc=" + std::to_string(rc) + "（-1=未连接 -2=参数错 -3=写寄存器失败）";
        }
    } else if (req.action == "read") {
        auto fn = reg.look_up<std::vector<double>()>(meta::kFlexivReadPos);
        if (!fn) { resp.message = "flexiv.read.position 未注册（设备离线？）"; bus.publish(wolif::event::topic::kFlexivResp, resp); return; }
        auto pos = fn();
        if (pos.size() < 3) {
            resp.message = "读点位失败（未连接或读取失败）";
        } else {
            resp.ok = true;
            resp.pos = std::move(pos);
            resp.message = "当前末端位置 x=" + std::to_string(resp.pos[0]) +
                           " mm  y=" + std::to_string(resp.pos[1]) +
                           " mm  z=" + std::to_string(resp.pos[2]) + " mm";
        }
    } else if (req.action == "check") {
        auto fn = reg.look_up<int()>(meta::kFlexivCheck);
        if (!fn) { resp.message = "flexiv.check.connection 未注册（设备离线？）"; bus.publish(wolif::event::topic::kFlexivResp, resp); return; }
        const int rc = fn();
        resp.rc = rc; resp.ok = (rc == 0);
        resp.message = rc == 0 ? "连接正常" : "未连接 rc=" + std::to_string(rc);
    } else {
        resp.message = "未知操作: " + req.action;
    }

    bus.publish(wolif::event::topic::kFlexivResp, resp);
}

std::vector<MethodEntry>& FlexivDriver::Methods() {
    static std::vector<MethodEntry> ret = {
        {meta::kFlexivOpen, [this](meta::MethodRegistry& reg) {
            reg.regist(meta::kFlexivOpen, std::function<int(std::string, int)>(
                [](std::string ip, int port) { 
                    return OpenModbus(ip, port); 
                }));
        }},
        {meta::kFlexivClose, [this](meta::MethodRegistry& reg) {
            reg.regist(meta::kFlexivClose, std::function<void()>(
                [] { CloseModbus(); }));
        }},
        {meta::kFlexivGetGrindTerm, [this](meta::MethodRegistry& reg) {
            // release 版签名：ref_pos 线段点集(mm) + gtc 打磨容差 + type(脚本目录)
            // + offset(起终点缩进) + posn(程序号) + stop_state。
            reg.regist(meta::kFlexivGetGrindTerm,
                std::function<uint8_t(const std::vector<std::vector<double>>&,
                                      double, int32_t, std::vector<double>,
                                      int, std::atomic<int>&)>(
                    [](const std::vector<std::vector<double>>& ref_pos, double gtc,
                       int32_t type, std::vector<double> offset, int posn,
                       std::atomic<int>& ss) {
                        return GetGrindTerminationSignal(ref_pos, gtc, type,
                                                         std::move(offset), posn, ss);
                    }));
        }},
        {meta::kFlexivGetCutTerm, [this](meta::MethodRegistry& reg) {
            reg.regist(meta::kFlexivGetCutTerm,
                std::function<uint8_t(double, std::atomic<int>&)>(
                    [](double ctc, std::atomic<int>& ss) {
                        return GetCutTerminationSignal(ctc, ss); }));
        }},
        {meta::kFlexivGetGrindRef, [this](meta::MethodRegistry& reg) {
            reg.regist(meta::kFlexivGetGrindRef,
                std::function<std::vector<double>(std::atomic<int>&)>(
                    [](std::atomic<int>& ss) {
                        return GetGrindReferenceTrajectory(ss); }));
        }},
        {meta::kFlexivGetCutRef, [this](meta::MethodRegistry& reg) {
            reg.regist(meta::kFlexivGetCutRef,
                std::function<std::vector<double>(std::atomic<int>&)>(
                    [](std::atomic<int>& ss) {
                        return GetCutReferenceTrajectory(ss); }));
        }},
        {meta::kFlexivGetGridWear, [this](meta::MethodRegistry& reg) {
            reg.regist(meta::kFlexivGetGridWear,
                std::function<std::tuple<int, double>()>(
                    [] { return GetGridWear(); }));
        }},
        {meta::kFlexivGetCutWear, [this](meta::MethodRegistry& reg) {
            reg.regist(meta::kFlexivGetCutWear,
                std::function<std::tuple<int, double>()>(
                    [] { return GetCutWear(); }));
        }},
        {meta::kFlexivTest, [this](meta::MethodRegistry& reg) {
            reg.regist(meta::kFlexivTest, std::function<int()>(
                [this]() {
                    // 自带生命周期：open → test → close（与旧 CenterControl::FlexivTest 一致）。
                    // 连接可能已被工艺单元（打磨/切割）关闭，必须重新打开再测试。
                    if (OpenModbus(ip_, port_) != 0) return -1;
                    int rc = TestModbus();
                    CloseModbus();
                    return rc;
                }));
        }},
        {meta::kFlexivMove, [this](meta::MethodRegistry& reg) {
            // 走点位：下发目标线段 P1→P2（写寄存器 144 起 12 个，mm），
            // 与 release 版 GetGrindTerminationSignal 内部的 modbus_write_registers(ctx,144,12,data) 同一条通道。
            // 注意：需先 open（flexiv.open.connection），复用全局 Modbus ctx。
            reg.regist(meta::kFlexivMove,
                std::function<int(const std::vector<double>&, const std::vector<double>&)>(
                    [](const std::vector<double>& p1, const std::vector<double>& p2) {
                        return SendTargetPoint(p1, p2);
                    }));
        }},
        {meta::kFlexivReadPos, [this](meta::MethodRegistry& reg) {
            // 读点位：读机器人当前末端位置（寄存器 84~89，×1000 → mm）。
            // 注意：需先 open（flexiv.open.connection），复用全局 Modbus ctx。
            reg.regist(meta::kFlexivReadPos,
                std::function<std::vector<double>()>(
                    [] { return ReadCurrentPosition(); }));
        }},
        {meta::kFlexivCheck, [this](meta::MethodRegistry& reg) {
            // 连接状态检查：0=已连接 -1=未连接 -2=读寄存器失败（UI 状态栏轮询用）。
            reg.regist(meta::kFlexivCheck,
                std::function<int()>(
                    [] { return CheckModbusConnection(); }));
        }},
    };
    return ret;
}

}  // namespace device
}  // namespace wolif
