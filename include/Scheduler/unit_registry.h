/*
 * Copyright (c) 2026 Wolif
 */

/**
 * @file
 * @brief UnitRegistry: owns and looks up ProcessUnit instances by name.
 */

#ifndef __WOLIF_CENTER_CONTROL_SCHEDULER_UNIT_REGISTRY_H__
#define __WOLIF_CENTER_CONTROL_SCHEDULER_UNIT_REGISTRY_H__

#include <map>
#include <memory>
#include <string>
#include "Process/process_unit.h"

namespace wolif {
namespace scheduler {

/**
 * @brief Registry of all available ProcessUnits.
 *
 * Owns the unit instances (via unique_ptr) and provides lookup by name.
 * This replaces the ad-hoc map that lived inside Scheduler.
 */
class UnitRegistry {
public:
    /**
     * @brief Register a unit under a name (takes ownership).
     * @param name  Logical name, e.g. "tool_change".
     * @param unit  Owning pointer to the ProcessUnit.
     */
    void registerUnit(const std::string& name, std::shared_ptr<process::ProcessUnit> unit);

    /**
     * @brief Look up a unit by name.
     * @return Raw pointer (non-owning), or nullptr if not found.
     */
    process::ProcessUnit* find(const std::string& name) const;

    /// @return All registered unit names.
    std::vector<std::string> listNames() const;

private:
    std::map<std::string, std::shared_ptr<process::ProcessUnit>> units_;
};

} // namespace scheduler
} // namespace wolif

#endif
