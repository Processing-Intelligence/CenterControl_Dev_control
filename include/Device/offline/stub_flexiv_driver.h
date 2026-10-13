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

#include "Device/device_strategy.h"
#include "Device/device_meta_ext.h"
#include "Method/meta.h"
#include "Event/events.h"
#include "Event/event_bus.h"

namespace wolif {
namespace device {

class StubFlexivDriver : public IDeviceExt, public IMethodProvider {
public:
    StubFlexivDriver() { AddStrategy(std::make_shared<SemanticStrategy>()); }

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
                    std::function<uint8_t(std::vector<double>, double, std::atomic<int>&)>(
                        [](std::vector<double> pz, double gtc, std::atomic<int>& ss) {
                            (void)pz; (void)gtc; (void)ss;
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
        };
        return ret;
    }
};

}  // namespace device
}  // namespace wolif
#endif
