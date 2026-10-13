/**
 * @file console_application.cpp
 * @brief Console-only application implementation.
 */
#include "Application/console_application.h"

#include <iostream>
#include <thread>
#include <chrono>

#include "Scheduler/command.h"

namespace wolif {
namespace app {

void ConsoleApplication::parse(int argc, char* argv[]) {
    // Parse -t/--task argument: comma-separated task list
    // Format: ./cc --task run,1,2,grind
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if ((arg == "-t" || arg == "--task") && i + 1 < argc) {
            std::string taskStr = argv[++i];
            // Split by comma
            size_t pos = 0;
            while ((pos = taskStr.find(',')) != std::string::npos) {
                tasks_.push_back(taskStr.substr(0, pos));
                taskStr.erase(0, pos + 1);
            }
            tasks_.push_back(taskStr);  // last item
            break;
        }
    }

    if (tasks_.empty()) {
        std::cout << "[console] no tasks specified, will wait for commands..." << std::endl;
    } else {
        std::cout << "[console] parsed " << tasks_.size() << " tasks: ";
        for (const auto& t : tasks_) std::cout << t << " ";
        std::cout << std::endl;
    }
}

void ConsoleApplication::run() {
    // If no tasks specified, wait for producer (UI/command) to submit
    if (tasks_.empty()) {
        std::cout << "[console] no tasks specified, waiting for commands..." << std::endl;
        while (!stop_flag_.load()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
        }
        std::cout << "[console] stopped" << std::endl;
        return;
    }

    // Parse task list and submit commands
    std::cout << "[console] running " << tasks_.size() << " tasks..." << std::endl;
    for (const auto& task : tasks_) {
        auto cmd = std::make_shared<scheduler::SingleUnitCommand>();
        cmd->unit_name = task;
        cmd->data = 1;
        if (scheduler_) scheduler_->submit(cmd);
        std::cout << "[console] submitted: " << task << std::endl;
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }

    // Wait for all tasks to finish
    while (!stop_flag_.load()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }
    std::cout << "[console] stopped" << std::endl;
}

} // namespace app
} // namespace wolif
