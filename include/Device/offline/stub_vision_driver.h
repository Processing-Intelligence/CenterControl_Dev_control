/*
 * Copyright (c) 2026 Wolif
 */

/**
 * @file
 * @brief Offline stub of vision/camera driver.
 */

#ifndef __WOLIF_CENTER_CONTROL_DEVICE_OFFLINE_STUB_VISION_DRIVER_H__
#define __WOLIF_CENTER_CONTROL_DEVICE_OFFLINE_STUB_VISION_DRIVER_H__

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "Device/device_strategy.h"
#include "Method/meta.h"
#include "Event/events.h"
#include "Event/event_bus.h"

namespace wolif {
namespace device {

/**
 * @brief Stub vision/camera driver for offline mode.
 *
 * Registers:
 *   - vision.capture.offset: returns a simulated offset value.
 */
class StubVisionDriver : public IDeviceExt, public IMethodProvider {
public:
    StubVisionDriver() {
        AddStrategy(std::make_shared<SemanticStrategy>());
    }

    bool Open() override {
        wolif::event::DeviceOnlineEvent ev;
        ev.device = "Vision";
        ev.ip = "127.0.0.1";
        wolif::event::EventBus::instance().publish(wolif::event::topic::kDeviceOnline, ev);
        return true;
    }

    void Close() override {
        wolif::event::DeviceOfflineEvent ev;
        ev.device = "Vision";
        ev.reason = "stub close";
        wolif::event::EventBus::instance().publish(wolif::event::topic::kDeviceOffline, ev);
    }

    std::vector<MethodEntry>& Methods() override {
        static std::vector<MethodEntry> ret = {
            {"vision.read.capture_offset", [](meta::MethodRegistry& reg) {
                reg.regist("vision.read.capture_offset",
                    std::function<bool(double&)>([](double& offset) {
                        offset = 0.001;  // stub: tiny offset, converges on first try
                        return true;
                    }));
            }},
        };
        return ret;
    }
};

} // namespace device
} // namespace wolif

#endif // __WOLIF_CENTER_CONTROL_DEVICE_OFFLINE_STUB_VISION_DRIVER_H__
