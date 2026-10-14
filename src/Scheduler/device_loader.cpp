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

void DeviceLoader::registerUnit(std::shared_ptr<process::ProcessUnit> unit) {
    if (!unit) return;
    units_.push_back(unit);
    // Note: deps are already registered via UnitRegistry::registerUnit() -> DeviceLoader::registerDeps()
}

void DeviceLoader::loadAll() {
    // Devices are already registered via DeviceManager::InitAll() in ApplicationBase.
    // Mark all registered deps as available (offline mode: all stubs are online).
    for (const auto& [unit, methods] : deps_) {
        for (const auto& m : methods) {
            available_[m].store(true);
        }
    }

    // ============================================================
    // Auto-bind flow:
    // 1. Iterate all registered units
    // 2. Print each unit's dependency symbol table
    // 3. Trigger bindDepsFromRegistry() to wire up methods
    // ============================================================
    std::cout << "[DeviceLoader] === Auto-bind flow started ===" << std::endl;
    
    for (auto& unit : units_) {
        if (!unit) continue;
        
        // Step 1: Get unit's dependency symbol table
        auto deps = unit->getDeps();
        std::cout << "[DeviceLoader] Unit: " << unit->GetName() 
                  << " requires " << deps.size() << " methods" << std::endl;
        
        // Step 2: Print each required meta name and resolved device meta name
        for (const auto& proc_meta : deps) {
            std::string dev_meta = resolveMetaName(proc_meta);
            std::cout << "  " << proc_meta << "  ->  " << dev_meta << std::endl;
        }
        
        // Step 3: Trigger binding
        unit->bindDepsFromRegistry();
    }
    
    std::cout << "[DeviceLoader] === Auto-bind flow completed ===" << std::endl;

    std::cout << "[DeviceLoader] loadAll: " << units_.size() << " units deps bound, "
              << deps_.size() << " deps groups loaded" << std::endl;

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