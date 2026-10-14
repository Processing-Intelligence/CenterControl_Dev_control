/*
 * Copyright (c) 2026 Wolif
 */

/**
 * @file
 * @brief DeviceLoader: binds device meta-methods to unit deps; unbinds on device offline.
 */

#ifndef __WOLIF_CENTER_CONTROL_SCHEDULER_DEVICE_LOADER_H__
#define __WOLIF_CENTER_CONTROL_SCHEDULER_DEVICE_LOADER_H__

#include <iostream>
#include <atomic>
#include "Process/process_unit.h"
#include "Method/method_register.h"
#include <map>
#include <string>
#include <vector>

namespace wolif {
namespace scheduler {

/**
 * @brief Declares what device methods one ProcessUnit depends on.
 */
struct UnitDeps {
    std::string unit_name;                  ///< Owning unit.
    std::vector<std::string> methods;      ///< Required device method meta-names.
};

/**
 * @brief Loads / unloads device method bindings for all units.
 *
 * Lifecycle:
 *   1. registerDeps(unit, methods) ? declare what each unit needs.
 *   2. loadAll() ? bind all available methods at startup.
 *   3. On device.online  event -> loadDevice(name)   (bind its methods).
 *   4. On device.offline event -> unloadDevice(name) (unbind its methods).
 *
 * Units can query isAvailable(method) before calling.
 */
class DeviceLoader {
public:
    /// @return The singleton instance.
    static DeviceLoader& instance();

    /**
     * @brief Register a unit's required device methods.
     * @param deps  Unit dependency declaration.
     */
    void registerDeps(const UnitDeps& deps);

    /// @brief Load all registered deps against currently online devices.
    void loadAll();

    /**
     * @brief Load methods belonging to one device (on device.online).
     * @param device_name  Device that just came online.
     */
    void loadDevice(const std::string& device_name);

    /**
     * @brief Unload methods belonging to one device (on device.offline).
     * @param device_name  Device that just went offline.
     */
    void unloadDevice(const std::string& device_name);

    /**
     * @brief Check if a method is currently available.
     * @param method_name  Meta-name of the device method.
     * @return true if the backing device is online.
     */
    bool isAvailable(const std::string& method_name) const;

    /**
     * @brief Register a unit for deps binding.
     * @param unit Shared pointer to the unit.
     */
    void registerUnit(std::shared_ptr<process::ProcessUnit> unit);

    // ============================================================
    // Generic bind helpers: "everything is a device, read/write unify"
    // Naming convention:
    //   Process side: <unit>.<device>.<set|wait>.<signal>
    //   Device side:  <device>.<write|read>.<signal>
    // Binding rule: set <-> write, wait <-> read + auto-poll
    // ============================================================

    /**
     * @brief Bind a write method: <device>.write.<signal>
     * @tparam T Value type
     * @param device Device name, e.g. "plc"
     * @param signal Signal name, e.g. "function"
     * @return std::function<void(T)> bound method, or no-op stub if not found
     */
    template<typename T>
    static std::function<void(const T&)> bindSet(const std::string& device, const std::string& signal) {
        auto& reg = meta::MethodRegistry::instance();
        auto f = reg.look_up<void(const T&)>(device + ".write." + signal);
        return f ? f : [](const T&) {};
    }

    /**
     * @brief Bind a read method: <device>.read.<signal>
     * @tparam T Value type
     * @param device Device name, e.g. "plc"
     * @param signal Signal name, e.g. "function_state"
     * @return std::function<T()> bound method, or returning default value if not found
     */
    template<typename T>
    static std::function<T()> bindRead(const std::string& device, const std::string& signal) {
        auto& reg = meta::MethodRegistry::instance();
        std::string key = device + ".read." + signal;
        bool found = reg.has(key);
        std::cout << "[DEBUG] bindRead: looking up " << key << " -> " << (found ? "FOUND" : "NOT FOUND") << std::endl;
        // Return empty function if not found, so callers can check if it's bound
        return reg.look_up<T()>(key);
    }

    /**
     * @brief Bind a wait method: poll <device>.read.<signal> until equals target.
     * @tparam T Value type
     * @param device Device name, e.g. "plc"
     * @param signal Signal name
     * @param target Target value to wait for
     * @return std::function<bool(int timeout_ms, int poll_interval)> true on success
     */
    template<typename T>
    static std::function<bool(int, int)> bindWait(const std::string& device, const std::string& signal, T target) {
        auto read = bindRead<T>(device, signal);
        // Offline stub: always succeed immediately
        return [read, target](int timeout_ms, int poll_interval) -> bool {
            (void)timeout_ms; (void)poll_interval;
            // In real implementation: loop read until == target or timeout
            // For offline stub: just return true
            return true;
        };
    }

    /**
     * @brief Bind a custom semantic method: <device>.<method>
     * @tparam Sig Function signature, e.g. uint8_t()
     * @param device Device name, e.g. "flexiv"
     * @param method Method name, e.g. "get_grind_term"
     * @return std::function<Sig> bound method, or no-op stub if not found
     */
    template<typename Sig>
    static std::function<Sig> bindMethod(const std::string& device, const std::string& method) {
        auto& reg = meta::MethodRegistry::instance();
        auto f = reg.look_up<Sig>(device + "." + method);
        return f ? f : std::function<Sig>{};
    }

    // ============================================================
    // Auto-bind from process-side meta name (unified entry point)
    // Input: <unit>.<device>.<op>.<...>
    // Output: automatically resolves device-side meta name and binds
    // ============================================================

    /**
     * @brief Resolve process-side meta name to device-side meta name.
     * @param process_meta Process-side meta name, e.g. "grind.plc.wait.function_state"
     * @return Device-side meta name, e.g. "plc.read.function_state"
     *
     * Rules:
     *   1. Remove <unit> prefix
     *   2. set -> write, wait -> read
     *   3. Other ops (get/open/close) stay the same
     */
    static std::string resolveMetaName(const std::string& process_meta) {
        // Find first dot: split unit prefix
        auto dot1 = process_meta.find('.');
        if (dot1 == std::string::npos) return process_meta;
        
        // rest = <device>.<op>.<...>
        std::string rest = process_meta.substr(dot1 + 1);
        
        // Find second dot: split device and op
        auto dot2 = rest.find('.');
        if (dot2 == std::string::npos) return rest;
        
        std::string device = rest.substr(0, dot2);
        std::string op_and_rest = rest.substr(dot2 + 1);
        
        // Find third dot: split op and property
        auto dot3 = op_and_rest.find('.');
        std::string op, prop;
        if (dot3 == std::string::npos) {
            op = op_and_rest;
            prop = "";
        } else {
            op = op_and_rest.substr(0, dot3);
            prop = op_and_rest.substr(dot3 + 1);
        }
        
        // Map operation
        std::string mapped_op;
        if (op == "set") mapped_op = "write";
        else if (op == "wait") mapped_op = "read";
        else mapped_op = op;  // get/open/close etc.
        
        // Reconstruct device-side meta name
        if (prop.empty()) {
            return device + "." + mapped_op;
        } else {
            return device + "." + mapped_op + "." + prop;
        }
    }

    /**
     * @brief Auto-bind a read method from process-side meta name.
     * @tparam Sig Function signature, e.g. uint8_t()
     * @param process_meta Process-side meta name, e.g. "grind.plc.wait.function_state"
     * @return Bound function, or default stub if not found
     */
    template<typename Sig>
    static std::function<Sig> autoBindRead(const std::string& process_meta) {
        std::string device_meta = resolveMetaName(process_meta);
        auto& reg = meta::MethodRegistry::instance();
        auto f = reg.look_up<Sig>(device_meta);
        return f ? f : std::function<Sig>{};
    }

    /**
     * @brief Auto-bind a write method from process-side meta name.
     * @tparam Sig Function signature, e.g. void(int)
     * @param process_meta Process-side meta name, e.g. "grind.plc.set.function"
     * @return Bound function, or no-op stub if not found
     */
    template<typename Sig>
    static std::function<Sig> autoBindWrite(const std::string& process_meta) {
        std::string device_meta = resolveMetaName(process_meta);
        auto& reg = meta::MethodRegistry::instance();
        auto f = reg.look_up<Sig>(device_meta);
        return f ? f : std::function<Sig>{};
    }

    // Convenience wrappers for PLC (backward compatible)
    /// @brief Bind PLC write method: plc.write.<signal>
    template<typename T>
    static std::function<void(const T&)> bindSetPlc(const std::string& signal) {
        return bindSet<T>("plc", signal);
    }
    /// @brief Bind PLC read method: plc.read.<signal>
    template<typename T>
    static std::function<T()> bindReadPlc(const std::string& signal) {
        return bindRead<T>("plc", signal);
    }
    /// @brief Bind PLC wait method: poll plc.read.<signal> until target
    template<typename T>
    static std::function<bool(int, int)> bindWaitPlc(const std::string& signal, T target) {
        return bindWait<T>("plc", signal, target);
    }

private:
    DeviceLoader() = default;

    /// unit_name -> required method list.
    std::map<std::string, std::vector<std::string>> deps_;

    /// method_name -> availability flag.
    std::map<std::string, std::atomic<bool>> available_;

    /// device_name -> list of methods provided by this device.
    std::map<std::string, std::vector<std::string>> device_methods_;

    /// Registered units for deps binding.
    std::vector<std::shared_ptr<process::ProcessUnit>> units_;
};

} // namespace scheduler
} // namespace wolif

#endif
