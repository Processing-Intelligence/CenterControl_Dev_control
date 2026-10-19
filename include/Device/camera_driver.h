/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

/**
 * @file
 * @brief Hikvision (MvCameraControl) industrial camera driver.
 *
 * Device name on EventBus: "vision"
 *
 * Registered method meta names (consumed by ProcessUnits via MethodRegistry):
 *   - vision.capture        : capture one frame, save to <save_dir>/capture_<n>.bmp,
 *                             return the saved file path as std::string.
 *   - vision.capture_offset  : capture and compute alignment offset;
 *                             signature bool(double& offset).
 *
 * In offline/stub mode (WOLIF_OFFLINE), Open() publishes DeviceOnlineEvent
 * immediately and Capture() returns a fake path without touching the SDK.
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

class CameraDriver : public IDeviceExt, public IMethodProvider {
public:
    CameraDriver();
    ~CameraDriver() override;

    bool Open() override;
    void Close() override;

    std::vector<MethodEntry>& Methods() override;

    std::string Capture(const std::string& save_dir);
    bool IsOpen() const { return opened_; }

    /// Global instance used by registered method lambdas.
    static CameraDriver* Instance() { return s_instance_; }

private:
    static CameraDriver* s_instance_;
    void*       handle_    = nullptr;
    bool        opened_     = false;
    std::string device_name_;
    uint64_t    frame_seq_  = 0;
};

} // namespace device
} // namespace wolif

#endif
