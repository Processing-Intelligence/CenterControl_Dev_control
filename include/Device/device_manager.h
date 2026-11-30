/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

#ifndef __WOLIF_CENTER_CONTROL_DEVICE_DEVICE_MANAGER_H__
#define __WOLIF_CENTER_CONTROL_DEVICE_DEVICE_MANAGER_H__

#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "device_strategy.h"
#include "Event/events.h"
#include "Event/event_bus.h"

/// Shorthand macro for the global device manager singleton.
#define i_device_manager wolif::device::DeviceManager::instance()

namespace wolif {
namespace device {

/**
 * @brief Global singleton that owns device lifetime and method registration.
 *
 * Devices are added with Add<T>(), then InitAll() opens each device and runs
 * its registration strategies. OnDeviceLost() drops all meta names for a device
 * that went offline. Shutdown() unregisters and closes everything.
 *
 * Thread-safe. Non-copyable.
 */
class DeviceManager {
public:
    /// @return The singleton instance.
    static DeviceManager& instance() {
        static DeviceManager inst;
        return inst;
    }

    DeviceManager(const DeviceManager&) = delete;
    DeviceManager& operator=(const DeviceManager&) = delete;

    /**
     * @brief Construct and register a device.
     * @tparam T     Device class implementing IDeviceExt.
     * @param args   Constructor arguments forwarded to T.
     * @return Raw pointer to the stored device (owned by the manager).
     */
    template<typename T, typename... Args>
    T* Add(Args&&... args) {
        std::lock_guard<std::mutex> lk(mtx_);
        auto p = std::make_unique<T>(std::forward<Args>(args)...);
        T* raw = p.get();
        devices_.push_back(std::move(p));
        return raw;
    }

    /**
     * @brief Open every added device and run its registration strategies.
     * @return true if every device opened successfully; otherwise the failing
     *         device is recorded and can be queried via LastFailed().
     */
    bool InitAll() {
        std::lock_guard<std::mutex> lk(mtx_);
        bool all_ok = true;
        for (auto& d : devices_) {
            // Register methods regardless of Open() result, so the method tree
            // and UI buttons (e.g. vision.capture) stay available even when a
            // device is temporarily offline.
            d->RegisterMethods();
            if (!d->Open()) {
                all_ok = false;
                last_failed_ = d.get();
            }
        }
        return all_ok;
    }

    /// @brief Unregister and close every device, then clear the list.
    void Shutdown() {
        std::lock_guard<std::mutex> lk(mtx_);
        for (auto& d : devices_) {
            d->UnregisterMethods();
            d->Close();
        }
        devices_.clear();
        last_failed_ = nullptr;
    }

    /**
     * @brief Handle a device that went offline at runtime.
     *
     * Unregisters the device's own methods and then purges every meta name in
     * the device's registered domains from the MethodRegistry.
     */
    void OnDeviceLost(IDeviceExt* dev) {
        std::lock_guard<std::mutex> lk(mtx_);
        if (!dev) return;
        dev->UnregisterMethods();
        for (auto& d : dev->Domains()) {
            meta::MethodRegistry::instance().unregist_prefix(d + ".");
            // Publish device.offline so UI / subscribers can react.
            wolif::event::DeviceOfflineEvent ev;
            ev.device = d;
            ev.reason = "device lost";
            wolif::event::EventBus::instance().publish(
                wolif::event::topic::kDeviceOffline, ev);
        }
    }

    /// @return The device that failed the last InitAll(), or nullptr.
    IDeviceExt* LastFailed() const { return last_failed_; }

private:
    DeviceManager() = default;

    std::vector<std::unique_ptr<IDeviceExt>> devices_;
    IDeviceExt* last_failed_ = nullptr;
    std::mutex mtx_;
};

} // namespace device
} // namespace wolif
#endif
