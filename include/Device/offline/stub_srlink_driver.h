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

#include "Device/device_strategy.h"
#include "Method/meta.h"
#include "Event/events.h"
#include "Event/event_bus.h"

namespace wolif {
namespace device {

class StubSrlinkDriver : public IDeviceExt, public IMethodProvider {
public:
    StubSrlinkDriver() { AddStrategy(std::make_shared<SemanticStrategy>()); }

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
        };
        return ret;
    }
};

}  // namespace device
}  // namespace wolif
#endif
