/*
 * Copyright (c) 2026 Wolif
 */

/**
 * @file
 * @brief Command pattern: each command knows how to execute itself.
 */

#ifndef __WOLIF_CENTER_CONTROL_SCHEDULER_COMMAND_H__
#define __WOLIF_CENTER_CONTROL_SCHEDULER_COMMAND_H__

#include <string>
#include <nlohmann/json.hpp>

namespace wolif {
namespace scheduler {

class SchedulerContext;

/**
 * @brief Abstract command.
 *
 * The Command pattern turns a request into a self-contained object
 * that knows how to execute itself. Scheduler just queues and dispatches.
 */
class Command {
public:
    virtual ~Command() = default;

    /// @return Command type string (for logging / debugging).
    virtual std::string type() const = 0;

    /**
     * @brief Execute this command against the given context.
     * @param ctx Shared scheduler context.
     */
    virtual void execute(SchedulerContext& ctx) = 0;
};

/**
 * @brief Run a list of process units in order (process.json style).
 */
class RunProcessCommand : public Command {
public:
    std::string type() const override { return "run_process"; }
    void execute(SchedulerContext& ctx) override;

    std::vector<int> process_list;  ///< Ordered unit ids to run.
};

/**
 * @brief Run a single unit by name.
 */
class SingleUnitCommand : public Command {
public:
    std::string type() const override { return "single_unit"; }
    void execute(SchedulerContext& ctx) override;

    std::string unit_name;   ///< Target unit name.
    int32_t data = 0;        ///< Parameter passed to the unit.
};

/**
 * @brief Emergency stop: abort current unit immediately.
 */
class EstopCommand : public Command {
public:
    std::string type() const override { return "estop"; }
    void execute(SchedulerContext& ctx) override;

    std::string source = "hmi";  ///< Who triggered estop.
};

/**
 * @brief Graceful stop / pause.
 */
class StopCommand : public Command {
public:
    std::string type() const override { return "stop"; }
    void execute(SchedulerContext& ctx) override;
};

} // namespace scheduler
} // namespace wolif

#endif
