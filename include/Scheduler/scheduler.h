/*
 * Copyright (c) 2026 Wolif
 */

/**
 * @file
 * @brief Scheduler: thin queue + worker thread, dispatches Commands polymorphically.
 */

#ifndef __WOLIF_CENTER_CONTROL_SCHEDULER_SCHEDULER_H__
#define __WOLIF_CENTER_CONTROL_SCHEDULER_SCHEDULER_H__

#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <queue>
#include <string>
#include <thread>

#include "command.h"
#include "rule_engine.h"
#include "scheduler_context.h"
#include "unit_registry.h"

namespace wolif {
namespace scheduler {

/**
 * @brief Central command scheduler.
 *
 * Responsibilities:
 *   - Own the UnitRegistry and RuleEngine (dependency injection).
 *   - Queue submitted commands.
 *   - Run a single worker thread that pops and executes commands.
 *
 * NOT responsible for:
 *   - Knowing what each command does (that lives in Command::execute).
 *   - Business rules (that lives in RuleEngine).
 */
class Scheduler {
public:
    /**
     * @brief Construct a Scheduler with injected dependencies.
     * @param units  Owned unit registry.
     * @param rules  Owned rule engine.
     */
    Scheduler(std::unique_ptr<UnitRegistry> units,
              std::unique_ptr<RuleEngine> rules);

    ~Scheduler();

    Scheduler(const Scheduler&) = delete;
    Scheduler& operator=(const Scheduler&) = delete;

    /// @brief Start the worker thread.
    void start();

    /// @brief Stop the worker thread and join.
    void stop();

    /// @brief Submit a command (thread-safe, non-blocking).
    void submit(std::shared_ptr<Command> cmd);

    /// @return Access to the unit registry (for setup).
    UnitRegistry& units() { return *units_; }

    /// @return Access to the rule engine (for hot-reload).
    RuleEngine& rules() { return *rules_; }

    /// @return True while a command/unit is executing (currentUnit non-empty).
    bool isBusy() const { return ctx_ && !ctx_->currentUnit().empty(); }

private:
    void workerLoop();

    std::unique_ptr<UnitRegistry> units_;
    std::unique_ptr<RuleEngine> rules_;
    std::unique_ptr<SchedulerContext> ctx_;

    std::mutex mtx_;
    std::condition_variable cv_;
    std::queue<std::shared_ptr<Command>> queue_;
    std::thread worker_;
    std::atomic<bool> running_{false};
    std::atomic<bool> paused_{false};  ///< Pause flag: when true, worker waits.
};

} // namespace scheduler
} // namespace wolif

#endif
