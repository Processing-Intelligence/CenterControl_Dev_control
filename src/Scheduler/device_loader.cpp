#include "Scheduler/device_loader.h"
#include "Method/method_register.h"
#include "Method/meta.h"
#include "Event/event_bus.h"
#include "Event/events.h"
#include <iostream>

namespace wolif {
namespace scheduler {

DeviceLoader& DeviceLoader::instance() {
    static DeviceLoader inst;
    return inst;
}

void DeviceLoader::registerDeps(const UnitDeps& deps) {
    deps_[deps.unit_name] = deps.methods;
    for (const auto& m : deps.methods) {
        available_[m].store(false);
    }
    std::cout << "[DeviceLoader] registered deps for unit: " << deps.unit_name
              << " (" << deps.methods.size() << " methods)" << std::endl;
}

void DeviceLoader::loadAll() {
    // Mark all registered methods as available (offline mode: all stubs are online).
    for (const auto& [unit, methods] : deps_) {
        for (const auto& m : methods) {
            available_[m].store(true);
        }
    }

    // Offline stub: register simulated grind.* methods into MethodRegistry.
    auto& reg = meta::MethodRegistry::instance();
    reg.regist(meta::kGrindOpen, std::function<bool(const std::string&, const int&)>(
        [](const std::string& ip, const int& port) -> bool {
            std::cout << "[stub] grind.open(" << ip << ":" << port << ")" << std::endl;
            return true;
        }));
    reg.regist(meta::kGrindSetPwm, std::function<void(const int&)>(
        [](const int& pwm) {
            std::cout << "[stub] grind.set_pwm(" << pwm << ")" << std::endl;
        }));
    reg.regist(meta::kGrindSetProg, std::function<void(uint32_t)>(
        [](uint32_t prog) {
            std::cout << "[stub] grind.set_prog(" << prog << ")" << std::endl;
        }));
    std::cout << "[DeviceLoader] loadAll: " << deps_.size() << " units deps loaded, stub methods registered" << std::endl;

    // Subscribe to device online/offline events for auto load/unload.
    event::EventBus::instance().subscribe<event::DeviceOnlineEvent>(
        event::topic::kDeviceOnline,
        [this](const event::DeviceOnlineEvent& ev) {
            std::cout << "[DeviceLoader] event: device online -> " << ev.device << std::endl;
            loadDevice(ev.device);
        });

    event::EventBus::instance().subscribe<event::DeviceOfflineEvent>(
        event::topic::kDeviceOffline,
        [this](const event::DeviceOfflineEvent& ev) {
            std::cout << "[DeviceLoader] event: device offline -> " << ev.device
                      << " (" << ev.reason << ")" << std::endl;
            unloadDevice(ev.device);
        });

    std::cout << "[DeviceLoader] event subscriptions ready (device.online / device.offline)" << std::endl;
}

void DeviceLoader::loadDevice(const std::string& device_name) {
    auto it = device_methods_.find(device_name);
    if (it == device_methods_.end()) {
        // Device not in map yet; mark all deps as available by default.
        // In offline stub mode, everything is available.
        std::cerr << "[DeviceLoader] loadDevice: unknown device " << device_name
                  << ", defaulting all deps to available" << std::endl;
        for (auto& [m, flag] : available_) {
            flag.store(true);
        }
        return;
    }
    for (const auto& m : it->second) {
        available_[m].store(true);
    }
    std::cout << "[DeviceLoader] device ONLINE: " << device_name
              << " (" << it->second.size() << " methods loaded)" << std::endl;
}

void DeviceLoader::unloadDevice(const std::string& device_name) {
    auto it = device_methods_.find(device_name);
    if (it == device_methods_.end()) {
        std::cerr << "[DeviceLoader] unloadDevice: unknown device " << device_name << std::endl;
        return;
    }
    for (const auto& m : it->second) {
        available_[m].store(false);
    }
    std::cout << "[DeviceLoader] device OFFLINE: " << device_name
              << " (" << it->second.size() << " methods unloaded)" << std::endl;
}

bool DeviceLoader::isAvailable(const std::string& method_name) const {
    auto it = available_.find(method_name);
    // If not registered, treat as available (no-op check).
    // Only registered methods are subject to online/offline gating.
    return it == available_.end() ? true : it->second.load();
}

} // namespace scheduler
} // namespace wolif