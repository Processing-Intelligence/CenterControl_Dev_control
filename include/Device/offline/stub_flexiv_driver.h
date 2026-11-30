/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

/**
 * @file
 * @brief Offline stub of Flexiv driver (same meta names, simulated values).
 */
#ifndef __WOLIF_CENTER_CONTROL_DEVICE_OFFLINE_STUB_FLEXIV_DRIVER_H__
#define __WOLIF_CENTER_CONTROL_DEVICE_OFFLINE_STUB_FLEXIV_DRIVER_H__
// ============================================================
// ???????????? ?? Flexiv?????????????????????Stub???header-only???
// ???????????? FlexivDriver??????????????????????????? 9 ??? flexiv.* ?????????
// ?????????????????????????????????=4???????????????=?????????????????????=0???
// ============================================================
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <tuple>
#include <vector>
#include <sstream>

#include "Device/device_strategy.h"
#include "Device/device_meta_ext.h"
#include "Method/meta.h"
#include "Event/events.h"
#include "Event/event_bus.h"

namespace wolif {
namespace device {

class StubFlexivDriver : public IDeviceExt, public IMethodProvider {
public:
    StubFlexivDriver() {
        AddStrategy(std::make_shared<SemanticStrategy>());
        // 与在线驱动一致：订阅 UI 操作请求，回发 flexiv.resp（离线仿真）。
        sub_flexiv_req_ = wolif::event::EventBus::instance().subscribe<wolif::event::FlexivRequestEvent>(
            wolif::event::FlexivRequestEvent::kTopic,
            [this](const wolif::event::FlexivRequestEvent& e) { HandleFlexivRequest(e); });
    }

    void HandleFlexivRequest(const wolif::event::FlexivRequestEvent& req);

    bool Open() override {
        wolif::event::DeviceOnlineEvent ev;
        ev.device = "flexiv";
        ev.ip = "127.0.0.1";
        wolif::event::EventBus::instance().publish(wolif::event::topic::kDeviceOnline, ev);
        return true;
    }
    void Close() override {
        wolif::event::DeviceOfflineEvent ev;
        ev.device = "flexiv";
        ev.reason = "stub close";
        wolif::event::EventBus::instance().publish(wolif::event::topic::kDeviceOffline, ev);
    }

    std::vector<MethodEntry>& Methods() override {
        static std::vector<MethodEntry> ret = {
            {meta::kFlexivOpen, [](meta::MethodRegistry& reg) {
                reg.regist(meta::kFlexivOpen, std::function<int(std::string, int)>(
                    [](std::string ip, int port) {
                        (void)ip; (void)port;
                        return 0;                               // ?????????????????????
                    }));
            }},
            {meta::kFlexivClose, [](meta::MethodRegistry& reg) {
                reg.regist(meta::kFlexivClose, std::function<void()>(
                    [] {}));
            }},
            {meta::kFlexivGetGrindTerm, [](meta::MethodRegistry& reg) {
                reg.regist(meta::kFlexivGetGrindTerm,
                    std::function<uint8_t(const std::vector<std::vector<double>>&,
                                          double, int32_t, std::vector<double>,
                                          int, std::atomic<int>&)>(
                        [](const std::vector<std::vector<double>>& ref_pos, double gtc,
                           int32_t type, std::vector<double> offset, int posn,
                           std::atomic<int>& ss) {
                            (void)ref_pos; (void)gtc; (void)type;
                            (void)offset; (void)posn; (void)ss;
                            return 4;                           // ??????????????????
                        }));
            }},
            {meta::kFlexivGetCutTerm, [](meta::MethodRegistry& reg) {
                reg.regist(meta::kFlexivGetCutTerm,
                    std::function<uint8_t(double, std::atomic<int>&)>(
                        [](double ctc, std::atomic<int>& ss) {
                            (void)ctc; (void)ss;
                            return 4;
                        }));
            }},
            {meta::kFlexivGetGrindRef, [](meta::MethodRegistry& reg) {
                reg.regist(meta::kFlexivGetGrindRef,
                    std::function<std::vector<double>(std::atomic<int>&)>(
                        [](std::atomic<int>& ss) {
                            (void)ss;
                            return std::vector<double>{0.0, 0.0, 0.0,
                                                      10.0, 0.0, 0.0,
                                                      20.0, 0.0, 0.0};  // ??????????????????
                        }));
            }},
            {meta::kFlexivGetCutRef, [](meta::MethodRegistry& reg) {
                reg.regist(meta::kFlexivGetCutRef,
                    std::function<std::vector<double>(std::atomic<int>&)>(
                        [](std::atomic<int>& ss) {
                            (void)ss;
                            return std::vector<double>{0.0, 0.0, 0.0,
                                                      5.0, 0.0, 0.0};
                        }));
            }},
            {meta::kFlexivGetGridWear, [](meta::MethodRegistry& reg) {
                reg.regist(meta::kFlexivGetGridWear,
                    std::function<std::tuple<int, double>()>(
                        [] { return std::make_tuple(0, 0.0); }));  // ????????????=0
            }},
            {meta::kFlexivGetCutWear, [](meta::MethodRegistry& reg) {
                reg.regist(meta::kFlexivGetCutWear,
                    std::function<std::tuple<int, double>()>(
                        [] { return std::make_tuple(0, 0.0); }));
            }},
            {meta::kFlexivTest, [](meta::MethodRegistry& reg) {
                reg.regist(meta::kFlexivTest, std::function<int()>(
                    [] { return 0; }));
            }},
            {meta::kFlexivMove, [](meta::MethodRegistry& reg) {
                // 走点位 stub：模拟成功
                reg.regist(meta::kFlexivMove,
                    std::function<int(const std::vector<double>&, const std::vector<double>&)>(
                        [](const std::vector<double>& p1, const std::vector<double>& p2) {
                            (void)p1; (void)p2;
                            return 0;
                        }));
            }},
            {meta::kFlexivReadPos, [](meta::MethodRegistry& reg) {
                // 读点位 stub：模拟末端位置（mm）
                reg.regist(meta::kFlexivReadPos,
                    std::function<std::vector<double>()>(
                        [] { return std::vector<double>{12.345, 0.0, 6.789}; }));
            }},
            {meta::kFlexivCheck, [](meta::MethodRegistry& reg) {
                // 连接检查 stub：模拟已连接
                reg.regist(meta::kFlexivCheck, std::function<int()>(
                    [] { return 0; }));
            }},
        };
        return ret;
    }

private:
    wolif::event::SubscriptionHandle sub_flexiv_req_;  ///< flexiv.req 订阅句柄
};

// ── flexiv.req 请求分发（离线仿真：走 stub 注册方法，模拟成功）──
inline void StubFlexivDriver::HandleFlexivRequest(const wolif::event::FlexivRequestEvent& req)
{
    auto& bus = wolif::event::EventBus::instance();
    auto& reg = wolif::meta::MethodRegistry::instance();

    wolif::event::FlexivResponseEvent resp;
    resp.action = req.action;

    if (req.action == "open") {
        auto fn = reg.look_up<int(std::string, int)>(meta::kFlexivOpen);
        if (!fn) { resp.message = "flexiv.open.connection 未注册"; bus.publish(wolif::event::topic::kFlexivResp, resp); return; }
        const int rc = fn(req.ip, req.port);
        resp.rc = rc; resp.ok = (rc == 0);
        resp.message = rc == 0 ? "连接成功 " + req.ip + ":" + std::to_string(req.port)
                               : "连接失败 rc=" + std::to_string(rc);
    } else if (req.action == "close") {
        auto fn = reg.look_up<void()>(meta::kFlexivClose);
        if (!fn) { resp.message = "flexiv.close.connection 未注册"; bus.publish(wolif::event::topic::kFlexivResp, resp); return; }
        fn();
        resp.ok = true;
        resp.message = "已关闭 Modbus 连接";
    } else if (req.action == "move") {
        auto fn = reg.look_up<int(const std::vector<double>&, const std::vector<double>&)>(meta::kFlexivMove);
        if (!fn) { resp.message = "flexiv.move.robot 未注册"; bus.publish(wolif::event::topic::kFlexivResp, resp); return; }
        const int rc = fn(req.p1, req.p2);
        resp.rc = rc; resp.ok = (rc == 0);
        resp.message = resp.ok ? "已下发目标点位（寄存器 144）" : "下发失败 rc=" + std::to_string(rc);
    } else if (req.action == "read") {
        auto fn = reg.look_up<std::vector<double>()>(meta::kFlexivReadPos);
        if (!fn) { resp.message = "flexiv.read.position 未注册"; bus.publish(wolif::event::topic::kFlexivResp, resp); return; }
        auto pos = fn();
        if (pos.size() < 3) {
            resp.message = "读点位失败（未连接或读取失败）";
        } else {
            resp.ok = true;
            resp.pos = std::move(pos);
            std::ostringstream os;
            os << "当前末端位置 x=" << resp.pos[0] << " mm  y=" << resp.pos[1]
               << " mm  z=" << resp.pos[2] << " mm";
            resp.message = os.str();
        }
    } else if (req.action == "check") {
        auto fn = reg.look_up<int()>(meta::kFlexivCheck);
        if (!fn) { resp.message = "flexiv.check.connection 未注册"; bus.publish(wolif::event::topic::kFlexivResp, resp); return; }
        const int rc = fn();
        resp.rc = rc; resp.ok = (rc == 0);
        resp.message = rc == 0 ? "连接正常" : "未连接 rc=" + std::to_string(rc);
    } else {
        resp.message = "未知操作: " + req.action;
    }

    bus.publish(wolif::event::topic::kFlexivResp, resp);
}

}  // namespace device
}  // namespace wolif
#endif
