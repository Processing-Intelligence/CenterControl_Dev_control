/**
 * @file console_application.cpp
 * @brief Console-only application implementation.
 */
#include "Application/console_application.h"
#include "cc_log.h"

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
        CC::Log::Info("[console] no tasks specified, will wait for commands...");
    } else {
        std::string joined;
        for (const auto& t : tasks_) {
            if (!joined.empty()) joined += " ";
            joined += t;
        }
        CC::Log::Info("[console] parsed {} tasks: {}", tasks_.size(), joined);
    }
}

static void printHelp() {
    std::cout << "[console] commands:" << std::endl;
    std::cout << "  reload_config   re-read ./config/config.json and re-apply to idle units" << std::endl;
    std::cout << "  quit / exit     stop the application" << std::endl;
    std::cout << "  help            show this message" << std::endl;
}

void ConsoleApplication::run() {
    // Submit any tasks from the command line first.
    if (!tasks_.empty()) {
        CC::Log::Info("[console] running {} tasks...", tasks_.size());
        for (const auto& task : tasks_) {
            auto cmd = std::make_shared<scheduler::SingleUnitCommand>();
            cmd->unit_name = task;
            cmd->data = 1;
            if (scheduler_) scheduler_->submit(cmd);
            CC::Log::Info("[console] submitted: {}", task);
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
        }
    }

    // Interactive stdin loop.
    printHelp();
    std::cout << "> " << std::flush;
    std::string line;
    while (!stop_flag_.load() && std::getline(std::cin, line)) {
        // trim whitespace
        size_t b = line.find_first_not_of(" \t\r\n");
        size_t e = line.find_last_not_of(" \t\r\n");
        std::string cmd = (b == std::string::npos) ? "" : line.substr(b, e - b + 1);

        if (cmd == "quit" || cmd == "exit") {
            CC::Log::Info("[console] bye");
            stop();
            break;
        } else if (cmd == "reload_config") {
            std::string err;
            if (reloadConfig(err)) {
                CC::Log::Info("[console] reload_config OK");
            } else {
                CC::Log::Error("[console] reload_config FAILED: {}", err);
            }
        } else if (cmd == "help" || cmd == "?") {
            printHelp();
        } else if (!cmd.empty()) {
            CC::Log::Warn("[console] unknown command: {}", cmd);
            printHelp();
        }
        std::cout << "> " << std::flush;
    }

    CC::Log::Info("[console] stopped");
}

} // namespace app
} // namespace wolif
