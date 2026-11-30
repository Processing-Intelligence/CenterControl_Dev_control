#include "Scheduler/device_loader.h"
#include "Method/method_register.h"
#include "Method/meta.h"
#include "Event/event_bus.h"
#include "Event/events.h"
#include "cc_log.h"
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
    CC::Log::Info("[DeviceLoader] registered deps for unit: {} ({} methods)",
                  deps.unit_name, deps.methods.size());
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
    CC::Log::Info("[DeviceLoader] === Auto-bind flow started ===");
    
    for (auto& unit : units_) {
        if (!unit) continue;
        
        // Step 1: Get unit's dependency symbol table
        auto deps = unit->getDeps();
        CC::Log::Info("[DeviceLoader] Unit: {} requires {} methods",
                      unit->GetName(), deps.size());

        // Step 2: Print each required meta name and resolved device meta name
        std::string deps_table;
        for (const auto& proc_meta : deps) {
            std::string dev_meta = resolveMetaName(proc_meta);
            deps_table += "  " + proc_meta + "  ->  " + dev_meta + "\n";
        }
        CC::Log::Debug("[DeviceLoader] {}", deps_table);
        
        // Step 3: Trigger binding
        unit->bindDepsFromRegistry();
    }
    
    CC::Log::Info("[DeviceLoader] === Auto-bind flow completed ===");

    CC::Log::Info("[DeviceLoader] loadAll: {} units deps bound, {} deps groups loaded",
                  units_.size(), deps_.size());

    // Subscribe to device online/offline events for auto load/unload.
    event::EventBus::instance().subscribe<event::DeviceOnlineEvent>(
        event::topic::kDeviceOnline,
        [this](const event::DeviceOnlineEvent& ev) {
            CC::Log::Info("[DeviceLoader] event: device online -> {}", ev.device);
            loadDevice(ev.device);
        });

    event::EventBus::instance().subscribe<event::DeviceOfflineEvent>(
        event::topic::kDeviceOffline,
        [this](const event::DeviceOfflineEvent& ev) {
            CC::Log::Info("[DeviceLoader] event: device offline -> {} ({})",
                          ev.device, ev.reason);
            unloadDevice(ev.device);
        });

    CC::Log::Info("[DeviceLoader] event subscriptions ready (device.online / device.offline)");
}

void DeviceLoader::loadDevice(const std::string& device_name) {
    auto it = device_methods_.find(device_name);
    if (it == device_methods_.end()) {
        // Device not in map yet; mark all deps as available by default.
        // In offline stub mode, everything is available.
        CC::Log::Warn("[DeviceLoader] loadDevice: unknown device {}, defaulting all deps to available",
                      device_name);
        for (auto& [m, flag] : available_) {
            flag.store(true);
        }
        return;
    }
    for (const auto& m : it->second) {
        available_[m].store(true);
    }
    CC::Log::Info("[DeviceLoader] device ONLINE: {} ({} methods loaded)",
                  device_name, it->second.size());
}

void DeviceLoader::unloadDevice(const std::string& device_name) {
    auto it = device_methods_.find(device_name);
    if (it == device_methods_.end()) {
        CC::Log::Warn("[DeviceLoader] unloadDevice: unknown device {}", device_name);
        return;
    }
    for (const auto& m : it->second) {
        available_[m].store(false);
    }
    CC::Log::Info("[DeviceLoader] device OFFLINE: {} ({} methods unloaded)",
                  device_name, it->second.size());
}

bool DeviceLoader::isAvailable(const std::string& method_name) const {
    auto it = available_.find(method_name);
    // If not registered, treat as available (no-op check).
    // Only registered methods are subject to online/offline gating.
    return it == available_.end() ? true : it->second.load();
}

} // namespace scheduler
} // namespace wolif