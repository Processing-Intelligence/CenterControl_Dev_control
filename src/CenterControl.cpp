/**
 * @file CenterControl.cpp
 * @brief Main entry: boots via ConsoleApplication.
 *
 * All control-side logic lives in ApplicationBase / ConsoleApplication.
 * This file is a thin shell that just starts the application.
 */

#include <iostream>
#include "Application/console_application.h"

int main(int argc, char* argv[]) {
    (void)argc; (void)argv;

    std::cout << "=== CenterControl ===" << std::endl;

    wolif::app::ConsoleApplication app;
    app.init();
    app.run();
    app.shutdown();

    return 0;
}
