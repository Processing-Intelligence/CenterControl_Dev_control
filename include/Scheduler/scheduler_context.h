/*
 * Copyright (c) 2026 Wolif
 */

/**
 * @file
 * @brief Shared context passed to every Command during execution.
 */

#ifndef __WOLIF_CENTER_CONTROL_SCHEDULER_CONTEXT_H__
#define __WOLIF_CENTER_CONTROL_SCHEDULER_CONTEXT_H__

#include <string>
#include <memory>

namespace wolif {
namespace scheduler {

class UnitRegistry;
class RuleEngine;

/**
 * @brief Read/write context passed to Command::execute().
 *
 * Decouples Commands from concrete Scheduler internals.
 */
class SchedulerContext {
public:
    SchedulerContext(UnitRegistry& units, RuleEngine& rules)
        : units_(units), rules_(rules) {}

    /// @return Access to the unit registry.
    UnitRegistry& units() { return units_; }

    /// @return Access to the rule engine.
    RuleEngine& rules() { return rules_; }

    /// @brief Set the name of the unit currently running.
    void setCurrentUnit(const std::string& name) { current_unit_ = name; }

    /// @return Name of the unit currently running (empty if idle).
    const std::string& currentUnit() const { return current_unit_; }

private:
    UnitRegistry& units_;
    RuleEngine& rules_;
    std::string current_unit_;
};

} // namespace scheduler
} // namespace wolif

#endif
