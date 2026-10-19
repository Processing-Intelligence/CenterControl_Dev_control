#include "Scheduler/scheduler.h"
#include "Event/event_bus.h"
#include "Event/events.h"
#include "Error/error_manager.h"
#include <iostream>
#include <iostream>

namespace wolif {
namespace scheduler {

Scheduler::Scheduler(std::unique_ptr<UnitRegistry> units,
                     std::unique_ptr<RuleEngine> rules)
    : units_(std::move(units)),
      rules_(std::move(rules)),
      ctx_(std::make_unique<SchedulerContext>(*units_, *rules_)) {
    // Subscribe to estop events: clear queue and stop on trigger
    wolif::event::EventBus::instance().subscribe<wolif::event::EstopEvent>(
        "estop.state",
        [this](const wolif::event::EstopEvent& e) {
            if (e.active) {
                std::cout << "[Scheduler] estop received, clearing queue" << std::endl;
                {
                    std::lock_guard<std::mutex> lk(mtx_);
                    while (!queue_.empty()) queue_.pop();
                }
                cv_.notify_all();
            }
        });

    // Subscribe to pause events: pause/resume worker, keep queue
    wolif::event::EventBus::instance().subscribe<wolif::event::PauseEvent>(
        "process.pause",
        [this](const wolif::event::PauseEvent& e) {
            std::cout << "[Scheduler] pause event: " << (e.paused ? "PAUSED" : "RESUMED") << std::endl;
            paused_.store(e.paused);
            cv_.notify_all();
        });
}

Scheduler::~Scheduler() { stop(); }

void Scheduler::start() {
    if (running_.exchange(true)) return;
    worker_ = std::thread([this] { workerLoop(); });
}

void Scheduler::stop() {
    if (!running_.exchange(false)) return;
    cv_.notify_all();
    if (worker_.joinable()) worker_.join();
}

void Scheduler::submit(std::shared_ptr<Command> cmd) {
    {
        std::lock_guard<std::mutex> lk(mtx_);
        queue_.push(std::move(cmd));
    }
    cv_.notify_one();
}

void Scheduler::workerLoop() {
    while (running_.load()) {
        std::shared_ptr<Command> cmd;
        {
            std::unique_lock<std::mutex> lk(mtx_);
            cv_.wait(lk, [this] { return !queue_.empty() || !running_.load(); });
            if (!running_.load() && queue_.empty()) break;
            if (queue_.empty()) continue;
            cmd = std::move(queue_.front());
            queue_.pop();
        }
        try {
            cmd->execute(*ctx_);
        } catch (const std::exception& e) {
            std::string msg = std::string("command '") + cmd->type()
                            + "' error: " + e.what();
            std::cerr << "[Scheduler] " << msg << std::endl;
            wolif::error::ErrorManager::Instance().systemError(
                "scheduler", msg, false);
        }
    }
}

} // namespace scheduler
} // namespace wolif
