/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

/**
 * @file
 * @brief Offline stub of SRLink driver (same meta names, simulated values).
 */
#ifndef __WOLIF_CENTER_CONTROL_DEVICE_OFFLINE_STUB_SRLINK_DRIVER_H__
#define __WOLIF_CENTER_CONTROL_DEVICE_OFFLINE_STUB_SRLINK_DRIVER_H__
// ============================================================
// ???????????? ?? SRLink???????????????????????????Stub???header-only???
// ???????????? SrlinkDriver??????????????????????????? 3 ??? srlink.* ?????????
// ????????????????????????????????????????????? CSV ???????????????
// ============================================================
#include <memory>
#include <string>
#include <tuple>
#include <vector>
#include <cmath>

#include "Device/device_strategy.h"
#include "Device/srlink_online.h"
#include "Method/meta.h"
#include "Event/events.h"
#include "Event/event_bus.h"

namespace wolif {
namespace device {

class StubSrlinkDriver : public IDeviceExt, public IMethodProvider {
public:
    StubSrlinkDriver() {
        AddStrategy(std::make_shared<SemanticStrategy>());
        // 与在线驱动一致：订阅 UI 操作请求，回发 srlink.resp（离线仿真）。
        sub_srl_req_ = wolif::event::EventBus::instance().subscribe<wolif::event::SrlRequestEvent>(
            wolif::event::SrlRequestEvent::kTopic,
            [this](const wolif::event::SrlRequestEvent& e) { HandleSrlRequest(e); });
    }

    void HandleSrlRequest(const wolif::event::SrlRequestEvent& req);

    bool Open() override {
        wolif::event::DeviceOnlineEvent ev;
        ev.device = "srlink";
        ev.ip = "127.0.0.1";
        wolif::event::EventBus::instance().publish(wolif::event::topic::kDeviceOnline, ev);
        return true;
    }
    void Close() override {
        wolif::event::DeviceOfflineEvent ev;
        ev.device = "srlink";
        ev.reason = "stub close";
        wolif::event::EventBus::instance().publish(wolif::event::topic::kDeviceOffline, ev);
    }

    std::vector<MethodEntry>& Methods() override {
        static std::vector<MethodEntry> ret = {
            {meta::kSrlGetLink, [](meta::MethodRegistry& reg) {
                reg.regist(meta::kSrlGetLink,
                    std::function<std::tuple<int, int>(
                        std::string, double, double, std::vector<int>&, std::vector<int>&)>(
                        [](std::string ip, double mc, double mi,
                           std::vector<int>& data, std::vector<int>& usedata) {
                            (void)ip; (void)mc; (void)mi;
                            data.clear(); usedata.clear();
                            data.push_back(100); usedata.push_back(100);  // ????????????
                            return std::make_tuple(0, 1);                 // 0=??????,1=??????
                        }));
            }},
            {meta::kSrlGetLinkErrorCorrection, [](meta::MethodRegistry& reg) {
                reg.regist(meta::kSrlGetLinkErrorCorrection,
                    std::function<std::tuple<int, std::vector<double>>(
                        std::string, std::vector<int>&, std::vector<int>&)>(
                        [](std::string ip, std::vector<int>& data, std::vector<int>& usedata) {
                            (void)ip;
                            data.clear(); usedata.clear();
                            data.push_back(100); usedata.push_back(100);
                            std::vector<double> pos{0.0, 0.0, 0.0, 1.0, 1.0, 1.0};
                            return std::make_tuple(0, std::move(pos));     // ??????????????????
                        }));
            }},
            {meta::kSrlGetLinkHigh, [](meta::MethodRegistry& reg) {
                reg.regist(meta::kSrlGetLinkHigh,
                    std::function<std::tuple<int, double>(
                        std::string, std::vector<int>&, std::vector<int>&)>(
                        [](std::string ip, std::vector<int>& data, std::vector<int>& usedata) {
                            (void)ip;
                            data.clear(); usedata.clear();
                            data.push_back(100); usedata.push_back(100);
                            return std::make_tuple(0, 0.0);                 // ????????????
                        }));
            }},
            // 单条模式测量（模拟原始轮廓，签名与在线驱动一致）
            {meta::kSrlGetSingle, [](meta::MethodRegistry& reg) {
                reg.regist(meta::kSrlGetSingle,
                    std::function<std::tuple<int, std::vector<int>>(
                        std::string, double, double, std::vector<int>&, std::vector<int>&)>(
                        [](std::string ip, double mc, double mi,
                           std::vector<int>& data, std::vector<int>& usedata) {
                            (void)ip; (void)mc; (void)mi;
                            data.clear(); usedata.clear();
                            const int width = 256;   // 模拟 256 列
                            std::vector<int> hd((size_t)width, SrOnlineCamera::InvalidData);
                            for (int i = 0; i < width; ++i)
                                hd[(size_t)i] = 1000 + (int)(50.0 * std::sin(i * 0.05));  // 模拟正弦轮廓
                            data = hd;
                            return std::make_tuple(0, std::move(hd));
                        }));
            }},
            // 切换相机配方（模拟值：返回成功 + 配方号）
            {meta::kSrlSwitchProgram, [](meta::MethodRegistry& reg) {
                reg.regist(meta::kSrlSwitchProgram,
                    std::function<std::tuple<int, int>(std::string, int)>(
                        [](std::string ip, int programNo) {
                            (void)ip;
                            return std::make_tuple(0, programNo);        // 0=成功, 当前配方号
                        }));
            }},
            // 探测单条配方（模拟值：配方 0 可用）
            {meta::kSrlProbeProgram, [](meta::MethodRegistry& reg) {
                reg.regist(meta::kSrlProbeProgram,
                    std::function<std::tuple<int, int>(std::string)>(
                        [](std::string ip) {
                            (void)ip;
                            return std::make_tuple(0, 0);               // 0=成功, 可用配方号
                        }));
            }},
            // 在线单点设备操作（模拟值，与在线驱动元名/签名一致）
            {meta::kSrlOnlineOpen, [](meta::MethodRegistry& reg) {
                reg.regist(meta::kSrlOnlineOpen,
                    std::function<int(std::string, int, int)>(
                        [](std::string ip, int deviceId, int timeoutMs) {
                            (void)ip; (void)deviceId; (void)timeoutMs;
                            return 0; }));   // 0=成功
            }},
            {meta::kSrlOnlineConfig, [](meta::MethodRegistry& reg) {
                reg.regist(meta::kSrlOnlineConfig,
                    std::function<int(int)>(
                        [](int deviceId) {
                            (void)deviceId;
                            return 0; }));
            }},
            {meta::kSrlOnlineStart, [](meta::MethodRegistry& reg) {
                reg.regist(meta::kSrlOnlineStart,
                    std::function<int(int, int, int, int)>(
                        [](int triggerMode, int callbackRows, int scanLines, int deviceId) {
                            (void)triggerMode; (void)callbackRows; (void)scanLines; (void)deviceId;
                            return 0; }));
            }},
            {meta::kSrlOnlineStop, [](meta::MethodRegistry& reg) {
                reg.regist(meta::kSrlOnlineStop,
                    std::function<int(int)>(
                        [](int deviceId) {
                            (void)deviceId;
                            return 0; }));
            }},
            {meta::kSrlOnlineClose, [](meta::MethodRegistry& reg) {
                reg.regist(meta::kSrlOnlineClose,
                    std::function<void(int)>(
                        [](int deviceId) {
                            (void)deviceId; }));
            }},
            {meta::kSrlOnlineSetConsumer, [](meta::MethodRegistry& reg) {
                reg.regist(meta::kSrlOnlineSetConsumer,
                    std::function<void(std::function<void(const ScanFrame&)>)>(
                        [](std::function<void(const ScanFrame&)> cb) {
                            (void)cb; }));
            }},
            {meta::kSrlOnlineStatus, [](meta::MethodRegistry& reg) {
                reg.regist(meta::kSrlOnlineStatus,
                    std::function<bool(int)>(
                        [](int deviceId) {
                            (void)deviceId;
                            return true; }));  // 模拟在线
            }},
        };
        return ret;
    }

private:
    wolif::event::SubscriptionHandle sub_srl_req_;  ///< srlink.req 订阅句柄
};

// ── srlink.req 请求分发（离线仿真：走 stub 注册方法，模拟成功）──
inline void StubSrlinkDriver::HandleSrlRequest(const wolif::event::SrlRequestEvent& req)
{
    auto& bus = wolif::event::EventBus::instance();
    auto& reg = wolif::meta::MethodRegistry::instance();

    wolif::event::SrlResponseEvent resp;
    resp.action = req.action;

    if (req.action == "open") {
        auto fn = reg.look_up<int(std::string, int, int)>(meta::kSrlOnlineOpen);
        if (!fn) { resp.message = "srlink.online.open 未注册"; bus.publish(wolif::event::topic::kSrlResp, resp); return; }
        const int rc = fn(req.ip, req.device_id, req.timeout_ms);
        resp.rc = rc; resp.ok = (rc == 0);
        resp.message = rc == 0 ? "连接成功（已进入连续扫描）" : "连接失败 rc=" + std::to_string(rc);
    } else if (req.action == "start") {
        auto fn = reg.look_up<int(int, int, int, int)>(meta::kSrlOnlineStart);
        if (!fn) { resp.message = "srlink.online.start 未注册"; bus.publish(wolif::event::topic::kSrlResp, resp); return; }
        const int rc = fn(0, 1000, 0, req.device_id);
        resp.rc = rc; resp.ok = (rc == 0);
        resp.message = rc == 0 ? "已开始扫描" : "开始扫描失败 rc=" + std::to_string(rc);
    } else if (req.action == "stop") {
        auto fn = reg.look_up<int(int)>(meta::kSrlOnlineStop);
        if (!fn) { resp.message = "srlink.online.stop 未注册"; bus.publish(wolif::event::topic::kSrlResp, resp); return; }
        const int rc = fn(req.device_id);
        resp.rc = rc; resp.ok = (rc == 0);
        resp.message = rc == 0 ? "已停止" : "停止失败 rc=" + std::to_string(rc);
    } else if (req.action == "close") {
        auto fn = reg.look_up<void(int)>(meta::kSrlOnlineClose);
        if (!fn) { resp.message = "srlink.online.close 未注册"; bus.publish(wolif::event::topic::kSrlResp, resp); return; }
        fn(req.device_id);
        resp.ok = true;
        resp.message = "已断开";
    } else if (req.action == "status") {
        auto fn = reg.look_up<bool(int)>(meta::kSrlOnlineStatus);
        if (!fn) { resp.message = "srlink.online.status 未注册"; bus.publish(wolif::event::topic::kSrlResp, resp); return; }
        resp.ok = true;
        resp.online = fn(req.device_id);
        resp.message = resp.online ? "相机在线" : "相机离线";
    } else if (req.action == "measure") {
        auto fn = reg.look_up<std::tuple<int, int>(
            std::string, double, double, std::vector<int>&, std::vector<int>&)>(meta::kSrlGetLink);
        if (!fn) { resp.message = "srlink.get.link 未注册"; bus.publish(wolif::event::topic::kSrlResp, resp); return; }
        std::vector<int> data, usedata;
        auto r = fn(req.ip, req.map_coeff, req.map_coeff_init, data, usedata);
        resp.rc = std::get<0>(r); resp.ok = (resp.rc == 0);
        resp.pos = std::get<1>(r); resp.count = (int)data.size();
        resp.message = resp.ok ? "测量成功：位置=" + std::to_string(resp.pos) +
                                    " 数据点数=" + std::to_string(resp.count)
                               : "测量失败 rc=" + std::to_string(resp.rc);
    } else if (req.action == "single") {
        auto fn = reg.look_up<std::tuple<int, std::vector<int>>(
            std::string, double, double, std::vector<int>&, std::vector<int>&)>(meta::kSrlGetSingle);
        if (!fn) { resp.message = "srlink.get.single 未注册"; bus.publish(wolif::event::topic::kSrlResp, resp); return; }
        std::vector<int> data, usedata;
        auto r = fn(req.ip, req.map_coeff, req.map_coeff_init, data, usedata);
        resp.rc = std::get<0>(r); resp.ok = (resp.rc == 0);
        resp.count = (int)std::get<1>(r).size();
        resp.message = resp.ok ? "单条测量成功：点数=" + std::to_string(resp.count) +
                                    "（原始 heightdata，含无效点）"
                               : "单条测量失败 rc=" + std::to_string(resp.rc);
    } else if (req.action == "switch_program") {
        auto fn = reg.look_up<std::tuple<int, int>(std::string, int)>(meta::kSrlSwitchProgram);
        if (!fn) { resp.message = "srlink.switch_program 未注册"; bus.publish(wolif::event::topic::kSrlResp, resp); return; }
        auto r = fn(req.ip, req.program);
        resp.rc = std::get<0>(r); resp.ok = (resp.rc == 0);
        resp.program_no = std::get<1>(r);
        resp.message = resp.ok ? "切换成功：当前配方号=" + std::to_string(resp.program_no)
                               : "切换配方失败 rc=" + std::to_string(resp.rc);
    } else if (req.action == "probe_program") {
        auto fn = reg.look_up<std::tuple<int, int>(std::string)>(meta::kSrlProbeProgram);
        if (!fn) { resp.message = "srlink.probe_program 未注册"; bus.publish(wolif::event::topic::kSrlResp, resp); return; }
        auto r = fn(req.ip);
        resp.rc = std::get<0>(r); resp.ok = (resp.rc == 0);
        resp.program_no = std::get<1>(r);
        resp.message = resp.ok ? "单条可用配方 = " + std::to_string(resp.program_no) + "（已切到该配方，可直接「单条测量」）"
                               : "探测配方失败 rc=" + std::to_string(resp.rc);
    } else {
        resp.message = "未知操作: " + req.action;
    }

    bus.publish(wolif::event::topic::kSrlResp, resp);
}

}  // namespace device
}  // namespace wolif
#endif
