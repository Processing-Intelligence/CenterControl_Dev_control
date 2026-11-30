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
 * Every grabbed frame is published as CameraFrameEvent on "vision.frame"
 * (in-memory payload, no disk IO). The UI subscribes on that topic and writes
 * the frame straight into its model cache for display.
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

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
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

    // ---- 可插拔离线拍照 ----
    using OfflineCaptureFn = std::function<std::string(const std::string&)>;
    /// 注入自定义离线拍照实现（设备不在线时运行）；默认返回 stub 路径。
    void SetOfflineCapture(OfflineCaptureFn fn) { offline_capture_ = std::move(fn); }

    /// Global instance used by registered method lambdas.
    static CameraDriver* Instance() { return s_instance_; }

private:
    static CameraDriver* s_instance_;

    /// 默认离线拍照：设备不在线时返回模拟保存路径（可被 SetOfflineCapture 替换）。
    std::string CaptureOffline(const std::string& save_dir);
    OfflineCaptureFn offline_capture_;

    bool OpenFirstCamera();
    void HandleOffline(const std::string& reason);
    void WatchdogLoop();
    /// @brief Continuous grab thread: pulls one frame, publishes
    ///        CameraFrameEvent ("vision.frame"), never touches disk.
    void GrabLoop();
    static void OnException(unsigned int nMsgType, void* pUser);
    void*       handle_    = nullptr;
    bool        opened_     = false;
    std::string device_name_;
    uint64_t    frame_seq_  = 0;

    std::mutex sdk_mtx_;                 ///< guards handle_ lifetime across threads
    std::thread watchdog_;
    std::thread grab_thread_;
    std::atomic<bool> running_{false};
    std::atomic<bool> reconnect_{false};
};

} // namespace device
} // namespace wolif

#endif
