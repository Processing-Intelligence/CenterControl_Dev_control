/*
 * Copyright (c) 2026 Wolif
 */

/**
 * @file
 * @brief Hikvision industrial camera driver.
 *
 * Device: vision
 * Methods registered:
 *   - vision.capture.offset: capture image and compute alignment offset
 *   - vision.get.image: capture and save image
 */

#ifndef __WOLIF_CENTER_CONTROL_DEVICE_CAMERA_DRIVER_H__
#define __WOLIF_CENTER_CONTROL_DEVICE_CAMERA_DRIVER_H__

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
 * @brief Hikvision industrial camera driver.
 *
 * Wraps the MvCameraControl SDK. In offline/stub mode, methods return simulated values.
 */
class CameraDriver : public IDeviceExt, public IMethodProvider {
public:
    CameraDriver() {
        AddStrategy(std::make_shared<SemanticStrategy>());
    }

    /**
     * @brief Open camera connection.
     * @return true on success.
     */
    bool Open() override {
        // TODO: initialize MvCamera SDK, enumerate and open device
        // For now: stub success
        wolif::event::DeviceOnlineEvent ev;
        ev.device = "Vision";
        ev.ip = "127.0.0.1";
        wolif::event::EventBus::instance().publish(wolif::event::topic::kDeviceOnline, ev);
        return true;
    }

    /**
     * @brief Close camera connection.
     */
    void Close() override {
        // TODO: close MvCamera device, release resources
        wolif::event::DeviceOfflineEvent ev;
        ev.device = "Vision";
        ev.reason = "user close";
        wolif::event::EventBus::instance().publish(wolif::event::topic::kDeviceOffline, ev);
    }

    /**
     * @brief Register all camera methods.
     * @return List of method entries.
     */
    std::vector<MethodEntry>& Methods() override {
        static std::vector<MethodEntry> ret = {
            {
                "vision.read.capture_offset",
                [](meta::MethodRegistry& reg) {
                    reg.regist("vision.read.capture_offset",
                        std::function<bool(double&)>([](double& offset) {
                            // TODO: call GetPhoto(), run vision algorithm to compute offset
                            offset = 0.0;
                            return true;
                        }));
                }
            },
            {
                "vision.read.image",
                [](meta::MethodRegistry& reg) {
                    reg.regist("vision.read.image",
                        std::function<int()>([]() -> int {
                            // TODO: call GetPhoto() to capture and save image
                            return 0;  // 0 = success
                        }));
                }
            },
        };
        return ret;
    }
};

} // namespace device
} // namespace wolif

#endif // __WOLIF_CENTER_CONTROL_DEVICE_CAMERA_DRIVER_H__
