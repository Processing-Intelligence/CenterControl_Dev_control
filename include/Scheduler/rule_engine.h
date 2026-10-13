/*
 * Copyright (c) 2026 Wolif
 */

/**
 * @file
 * @brief RuleEngine strategy: human JSON now, AI later.
 */

#ifndef __WOLIF_CENTER_CONTROL_SCHEDULER_RULE_ENGINE_H__
#define __WOLIF_CENTER_CONTROL_SCHEDULER_RULE_ENGINE_H__

#include <string>
#include <vector>
#include <nlohmann/json.hpp>

namespace wolif {
namespace scheduler {

/**
 * @brief One action produced by rule evaluation.
 */
struct Action {
    std::string action;     ///< "run_unit" / "wait_success" / "abort" / "publish".
    std::string unit;       ///< Target unit name.
    int32_t param = 0;      ///< Parameter for the target unit.
};

/**
 * @brief Snapshot of system state used by the rule engine.
 */
struct Context {
    std::string current_unit;       ///< Currently running unit.
    int32_t current_state = 0;     ///< Its state (UnitState).
    std::string last_event_unit;    ///< Unit that just fired an event.
    int32_t last_event_state = 0;   ///< Event state.
    int32_t last_event_data = 0;    ///< Event data payload.
};

/**
 * @brief Abstract rule engine strategy.
 *
 * Now: JsonRuleEngine (human-written rules.json).
 * Later: AIRuleEngine (neural / learned rules).
 * Both implement the same interface ? Scheduler doesn't care.
 */
class RuleEngine {
public:
    virtual ~RuleEngine() = default;

    /**
     * @brief Evaluate the current context and return actions to take.
     * @param ctx Current state snapshot.
     * @return Vector of actions (empty = do nothing).
     */
    virtual std::vector<Action> evaluate(const Context& ctx) = 0;

    /**
     * @brief (Re)load rules from a source file.
     * @param path Path to rules config.
     * @return true on success.
     */
    virtual bool loadRules(const std::string& path) = 0;
};

/**
 * @brief Built-in hardcoded rule engine for offline demo.
 *
 * Rule: if tool_inspection SUCCESS and data >= threshold -> run tool_change.
 */
class SimpleRuleEngine : public RuleEngine {
public:
    std::vector<Action> evaluate(const Context& ctx) override;
    bool loadRules(const std::string& /*path*/) override { return true; }

    int32_t wear_threshold = 1;  ///< Wear data threshold.
};

} // namespace scheduler
} // namespace wolif

#endif
