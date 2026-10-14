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

static void printHelp() {
    std::cout << "[console] commands:" << std::endl;
    std::cout << "  reload_config   re-read ./config/config.json and re-apply to idle units" << std::endl;
    std::cout << "  quit / exit     stop the application" << std::endl;
    std::cout << "  help            show this message" << std::endl;
}

void ConsoleApplication::run() {
    // Submit any tasks from the command line first.
    if (!tasks_.empty()) {
        std::cout << "[console] running " << tasks_.size() << " tasks..." << std::endl;
        for (const auto& task : tasks_) {
            auto cmd = std::make_shared<scheduler::SingleUnitCommand>();
            cmd->unit_name = task;
            cmd->data = 1;
            if (scheduler_) scheduler_->submit(cmd);
            std::cout << "[console] submitted: " << task << std::endl;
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
            std::cout << "[console] bye" << std::endl;
            stop();
            break;
        } else if (cmd == "reload_config") {
            std::string err;
            if (reloadConfig(err)) {
                std::cout << "[console] reload_config OK" << std::endl;
            } else {
                std::cout << "[console] reload_config FAILED: " << err << std::endl;
            }
        } else if (cmd == "help" || cmd == "?") {
            printHelp();
        } else if (!cmd.empty()) {
            std::cout << "[console] unknown command: " << cmd << std::endl;
            printHelp();
        }
        std::cout << "> " << std::flush;
    }

    std::cout << "[console] stopped" << std::endl;
}

} // namespace app
} // namespace wolif
