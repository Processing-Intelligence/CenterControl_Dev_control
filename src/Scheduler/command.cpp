#include "Scheduler/command.h"
#include "Scheduler/scheduler_context.h"
#include "Scheduler/unit_registry.h"
#include "Process/process_node.h"
#include <iostream>

namespace wolif {
namespace scheduler {

void RunProcessCommand::execute(SchedulerContext& ctx) {
    std::cout << "[RunProcessCommand] running " << process_list.size() << " units in order" << std::endl;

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
            std::cout << "[RunProcessCommand] aborted by estop, stopping loop" << std::endl;
            break;
        }

        // Wait while paused (cooperative: between units)
        while (paused.load() && !aborted.load()) {
            std::cout << "[RunProcessCommand] paused, waiting..." << std::endl;
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
        }

        auto it = id_to_name.find(id);
        if (it == id_to_name.end()) {
            std::cerr << "[RunProcessCommand] unknown unit id: " << id << std::endl;
            continue;
        }
        const std::string& unit_name = it->second;
        auto* unit = ctx.units().find(unit_name);
        if (!unit) {
            std::cerr << "[RunProcessCommand] unit not found: " << unit_name << std::endl;
            continue;
        }
        ctx.setCurrentUnit(unit_name);
        std::cout << "[RunProcessCommand] start: " << unit_name << std::endl;
        auto result = unit->Run();
        ctx.setCurrentUnit("");
        std::cout << "[RunProcessCommand] done: " << unit_name
                  << (result.success ? " OK" : " FAIL") << std::endl;
        
        // On failure: stop all remaining units and notify UI to reset
        if (!result.success) {
            std::cerr << "[RunProcessCommand] unit failed: " << unit_name 
                      << ", stopping all remaining tasks" << std::endl;
            // Publish estop event to trigger UI reset and scheduler stop
            wolif::event::EstopEvent ev;
            ev.active = true;
            wolif::event::EventBus::instance().publish(wolif::event::topic::kEstop, ev);
            break;  // stop running next units
        }
        
        // Add delay between units so demo is easier to watch
        std::this_thread::sleep_for(std::chrono::milliseconds(800));
    }

    std::cout << "[RunProcessCommand] all units finished" << std::endl;
}

void SingleUnitCommand::execute(SchedulerContext& ctx) {
    auto* unit = ctx.units().find(unit_name);
    if (!unit) {
        std::cerr << "[SingleUnitCommand] unknown unit: " << unit_name << std::endl;
        return;
    }
    ctx.setCurrentUnit(unit_name);
    std::cout << "[SingleUnitCommand] start: " << unit_name << std::endl;
    auto result = unit->Run();
    ctx.setCurrentUnit("");
    std::cout << "[SingleUnitCommand] done: " << unit_name
              << (result.success ? " OK" : " FAIL") << std::endl;
    
    // On failure: clear all pending tasks and stop scheduling
    if (!result.success) {
        std::cerr << "[SingleUnitCommand] unit failed, clearing pending tasks and stopping" << std::endl;
        // Publish estop event to trigger scheduler stop and UI reset
        wolif::event::EstopEvent ev;
        ev.active = true;
        wolif::event::EventBus::instance().publish(wolif::event::topic::kEstop, ev);
        std::cerr << "[SingleUnitCommand] published estop event due to unit failure" << std::endl;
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
    std::cout << "[EstopCommand] source=" << source << std::endl;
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
