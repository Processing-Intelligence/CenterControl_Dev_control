/**
 * @file main.cpp
 * @brief Top-level entry: console-only by default, --gui starts HMI.
 *
 * Usage:
 *   cc                 -> console mode (control logic only)
 *   cc --gui           -> console logic in background thread + Qt HMI in main thread
 */

#include <iostream>
#include <memory>
#include <thread>
#include <chrono>
#include <atomic>
#include <vector>
#include <string>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <unistd.h>

#include "Event/event_bus.h"
#include "Event/events.h"

#include "Process/process_unit.h"
#include "Process/process_unit_factory.h"
#include "Process/grind_unit.h"
#include "Process/cut_unit.h"
#include "Process/rotate_unit.h"
#include "Process/tool_change_unit.h"
#include "Process/tool_inspection_unit.h"
#include "Process/coarse_localization_unit.h"
#include "Process/precision_localization_unit.h"

#include "Scheduler/scheduler.h"
#include "Scheduler/unit_registry.h"
#include "Scheduler/command.h"
#include "Scheduler/rule_engine.h"
#include "Scheduler/device_loader.h"

#ifdef WITH_GUI
#include <QApplication>
#include "mainwindow.h"
#endif

using namespace wolif;

// ============================================================
// Console-side logic (shared by both modes)
// ============================================================

static bool probeTcp(const std::string& ip, int port, int timeout_ms = 500) {
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) return false;
    struct timeval tv;
    tv.tv_sec = timeout_ms / 1000;
    tv.tv_usec = (timeout_ms % 1000) * 1000;
    setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    struct sockaddr_in addr;
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    inet_pton(AF_INET, ip.c_str(), &addr.sin_addr);
    int rc = connect(sock, (struct sockaddr*)&addr, sizeof(addr));
    close(sock);
    return rc == 0;
}

static void probeDevice(const std::string& name, const std::string& ip, int port) {
    bool online = probeTcp(ip, port, 500);
    if (online)
        std::cout << "  [OK] " << name << " at " << ip << ":" << port << " -> REAL driver" << std::endl;
    else
        std::cout << "  [--] " << name << " at " << ip << ":" << port << " -> STUB fallback" << std::endl;
}

/// @brief Run the control-side main loop. Blocks until stop_flag is set.
static void runConsoleLoop(std::atomic<bool>& stop_flag) {
    std::cout << "[control] starting console loop" << std::endl;

    event::EventBus::instance().start();

    std::cout << "[control] probing devices..." << std::endl;
    probeDevice("Flexiv robot", "192.168.2.100", 50021);
    probeDevice("PLC (S7)",     "192.168.0.10",   102);
    probeDevice("SRLink",       "192.168.0.10", 8888);
    probeDevice("Camera",       "192.168.0.10", 8889);

    auto& factory = process::ProcessUnitFactory::Instance();
    factory.Register<process::PrecisionLocalizationUnit>("1", "precision_localization");
    factory.Register<process::CoarseLocalizationUnit>("2", "coarse_localization");
    factory.Register<process::RotateUnit>("3", "rotate");
    factory.Register<process::GrindUnit>("4", "grind");
    factory.Register<process::CutUnit>("5", "cut");
    factory.Register<process::ToolChangeUnit>("6", "tool_change");
    factory.Register<process::ToolInspectionUnit>("7", "tool_inspection");

    auto all = factory.ListAll();
    std::cout << "[control] factory has " << all.size() << " units" << std::endl;

    auto registry = std::make_unique<scheduler::UnitRegistry>();
    for (const auto& [id, name] : all) {
        auto unit = factory.Create(id);
        if (unit) registry->registerUnit(name, unit);
    }

    scheduler::DeviceLoader::instance().loadAll();

    auto rules = std::make_unique<scheduler::SimpleRuleEngine>();
    scheduler::Scheduler scheduler(std::move(registry), std::move(rules));
    scheduler.start();
    std::cout << "[control] scheduler started" << std::endl;

    // Demo: auto-submit grind
    // auto cmd = std::make_shared<scheduler::SingleUnitCommand>();
    // cmd->unit_name = "grind";
    // cmd->data = 1;
    // scheduler.submit(cmd);
    // std::cout << "[control] submitted: grind" << std::endl;

    // Wait for stop
    while (!stop_flag.load()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }

    std::cout << "[control] stopping..." << std::endl;
    scheduler.stop();
    event::EventBus::instance().stop();
    std::cout << "[control] stopped" << std::endl;
}

// ============================================================
// Main entry
// ============================================================

int main(int argc, char* argv[]) {
    bool gui_mode = false;
    for (int i = 1; i < argc; ++i) {
        if (std::string(argv[i]) == "--gui") gui_mode = true;
    }

    std::cout << "=== CenterControl ===" << std::endl;
    std::cout << "mode: " << (gui_mode ? "GUI (console + HMI)" : "console only") << std::endl;

    std::atomic<bool> stop_flag{false};

#ifdef WITH_GUI
    if (gui_mode) {
        // Start console logic in background thread
        std::thread console_thread(runConsoleLoop, std::ref(stop_flag));

        // Run Qt HMI in main thread (Qt requires GUI on main thread)
        QApplication app(argc, argv);
        MainWindow win;
        win.show();
        int rc = app.exec();

        stop_flag = true;
        if (console_thread.joinable()) console_thread.join();
        return rc;
    }
#endif

    // Console-only mode
    runConsoleLoop(stop_flag);
    return 0;
}
