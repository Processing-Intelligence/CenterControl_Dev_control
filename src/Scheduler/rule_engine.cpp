#include "Scheduler/rule_engine.h"

namespace wolif {
namespace scheduler {

std::vector<Action> SimpleRuleEngine::evaluate(const Context& ctx) {
    std::vector<Action> actions;

    // Rule: if tool_inspection just succeeded and wear data exceeds threshold,
    // automatically trigger tool_change.
    if (ctx.last_event_unit == "tool_inspection" &&
        ctx.last_event_state == 2 /* SUCCESS */ &&
        ctx.last_event_data >= wear_threshold) {
        actions.push_back({"run_unit", "tool_change", 0});
    }

    return actions;
}

} // namespace scheduler
} // namespace wolif
