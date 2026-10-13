/*
 * Copyright (c) 2026 Wolif
 */

/**
 * @file
 * @brief DeviceLoader: binds device meta-methods to unit deps; unbinds on device offline.
 */

#ifndef __WOLIF_CENTER_CONTROL_SCHEDULER_DEVICE_LOADER_H__
#define __WOLIF_CENTER_CONTROL_SCHEDULER_DEVICE_LOADER_H__

#include <atomic>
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

private:
    DeviceLoader() = default;

    /// unit_name -> required method list.
    std::map<std::string, std::vector<std::string>> deps_;

    /// method_name -> availability flag.
    std::map<std::string, std::atomic<bool>> available_;

    /// device_name -> list of methods provided by this device.
    std::map<std::string, std::vector<std::string>> device_methods_;
};

} // namespace scheduler
} // namespace wolif

#endif
