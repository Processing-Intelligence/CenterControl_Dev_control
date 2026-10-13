/*
 * Copyright (c) 2026 Wolif
 */

/**
 * @file
 * @brief UnitProxy: caches unit state, forwards events, mediates access.
 */

#ifndef __WOLIF_CENTER_CONTROL_SCHEDULER_UNIT_PROXY_H__
#define __WOLIF_CENTER_CONTROL_SCHEDULER_UNIT_PROXY_H__

#include <atomic>
#include <string>
#include "Process/process_unit.h"

namespace wolif {
namespace scheduler {

/**
 * @brief Proxy for one ProcessUnit.
 *
 * Adds a layer of indirection:
 *   - Caches the latest state (no need to query the unit every time).
 *   - Forwards state changes to the Scheduler / RuleEngine.
 *   - Can intercept run() for logging, timing, or policy checks.
 *
 * Currently a thin wrapper; will grow as we add event bridging.
 */
class UnitProxy {
public:
    explicit UnitProxy(process::ProcessUnit* unit) : unit_(unit) {}

    /// @brief Execute the unit (blocks until done).
    process::NodeResult run(int32_t param = 0);

    /// @brief Abort the running unit.
    void abort() { if (unit_) unit_->Abort(); }

    /// @return Cached unit state.
    process::UnitState state() const { return cached_state_.load(); }

    /// @return Unit name.
    std::string name() const { return unit_ ? unit_->GetName() : ""; }

    /// @brief Refresh cached state from the underlying unit.
    void refreshState() {
        if (unit_) cached_state_.store(unit_->GetState());
    }

private:
    process::ProcessUnit* unit_;                       ///< Non-owning.
    std::atomic<process::UnitState> cached_state_{process::UnitState::IDLE};
};

} // namespace scheduler
} // namespace wolif

#endif
