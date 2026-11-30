#include "Scheduler/command.h"
#include "Scheduler/scheduler_context.h"
#include "Scheduler/unit_registry.h"
#include "Process/process_node.h"
#include "cc_log.h"
#include <iostream>

namespace wolif {
namespace scheduler {

void RunProcessCommand::execute(SchedulerContext& ctx) {
    CC::Log::Info("[RunProcessCommand] running {} units in order", process_list.size());

    // Map unit ids to names (1=precision, 2=coarse, 3=rotate, 4=grind, 5=cut, 6=tool_change, 7=tool_inspection)
    const std::map<int, std::string> id_to_name = {
        {1, "precision_localization"},
        {2, "coarse_localization"},
        {3, "rotate"},
        {4, "grind"},
        {5, "cut"},
        {6, "tool change"},  // actual registered name has space
        {7, "tool_inspection"},
        {8, "flip_workpiece"},
        {9, "finish_workpiece"},
    };

    // Subscribe to estop and pause events
    std::atomic<bool> aborted{false};
    std::atomic<bool> paused{false};
    auto estopHandle = wolif::event::EventBus::instance().subscribe<wolif::event::EstopEvent>(
        "estop.state",
        [&aborted](const wolif::event::EstopEvent& e) {
            if (e.active) aborted.store(true);
        });
    auto pauseHandle = wolif::event::EventBus::instance().subscribe<wolif::event::PauseEvent>(
        "process.pause",
        [&paused](const wolif::event::PauseEvent& e) {
            paused.store(e.paused);
        });

    for (int id : process_list) {
        // Check if we got aborted before starting next unit
        if (aborted.load()) {
            CC::Log::Warn("[RunProcessCommand] aborted by estop, stopping loop");
            break;
        }

        // Wait while paused (cooperative: between units)
        while (paused.load() && !aborted.load()) {
            CC::Log::Debug("[RunProcessCommand] paused, waiting...");
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
        }

        auto it = id_to_name.find(id);
        if (it == id_to_name.end()) {
            CC::Log::Error("[RunProcessCommand] unknown unit id: {}", id);
            continue;
        }
        const std::string& unit_name = it->second;
        auto* unit = ctx.units().find(unit_name);
        if (!unit) {
            CC::Log::Error("[RunProcessCommand] unit not found: {}", unit_name);
            continue;
        }
        ctx.setCurrentUnit(unit_name);
        CC::Log::Info("[RunProcessCommand] start: {}", unit_name);
        auto result = unit->Run();
        ctx.setCurrentUnit("");
        CC::Log::Info("[RunProcessCommand] done: {}{}", unit_name,
                      result.success ? " OK" : " FAIL");
        
        // On failure: stop all remaining units and notify UI to reset
        if (!result.success) {
            CC::Log::Error("[RunProcessCommand] unit failed: {}, stopping all remaining tasks", unit_name);
            // Publish estop event to trigger UI reset and scheduler stop
            wolif::event::EstopEvent ev;
            ev.active = true;
            wolif::event::EventBus::instance().publish(wolif::event::topic::kEstop, ev);
            break;  // stop running next units
        }
        
        // Add delay between units so demo is easier to watch
        std::this_thread::sleep_for(std::chrono::milliseconds(800));
    }

    CC::Log::Info("[RunProcessCommand] all units finished");
}

void SingleUnitCommand::execute(SchedulerContext& ctx) {
    auto* unit = ctx.units().find(unit_name);
    if (!unit) {
        CC::Log::Error("[SingleUnitCommand] unknown unit: {}", unit_name);
        return;
    }
    ctx.setCurrentUnit(unit_name);
    CC::Log::Info("[SingleUnitCommand] start: {}", unit_name);
    auto result = unit->Run();
    ctx.setCurrentUnit("");
    CC::Log::Info("[SingleUnitCommand] done: {}{}", unit_name,
                  result.success ? " OK" : " FAIL");
    
    // On failure: clear all pending tasks and stop scheduling
    if (!result.success) {
        CC::Log::Error("[SingleUnitCommand] unit failed, clearing pending tasks and stopping");
        // Publish estop event to trigger scheduler stop and UI reset
        wolif::event::EstopEvent ev;
        ev.active = true;
        wolif::event::EventBus::instance().publish(wolif::event::topic::kEstop, ev);
        CC::Log::Error("[SingleUnitCommand] published estop event due to unit failure");
    }
}

void EstopCommand::execute(SchedulerContext& ctx) {
    const auto& cur = ctx.currentUnit();
    if (!cur.empty()) {
        if (auto* unit = ctx.units().find(cur)) {
            unit->Abort();
        }
    }
    ctx.setCurrentUnit("");
    CC::Log::Info("[EstopCommand] source={}", source);
}

void StopCommand::execute(SchedulerContext& ctx) {
    const auto& cur = ctx.currentUnit();
    if (!cur.empty()) {
        if (auto* unit = ctx.units().find(cur)) {
            unit->Abort();
        }
    }
    ctx.setCurrentUnit("");
}

} // namespace scheduler
} // namespace wolif
