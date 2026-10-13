/**
 * @file console_application.h
 * @brief Console-only application. No GUI.
 */
#ifndef __WOLIF_CONTROL_CONSOLE_APPLICATION_H__
#define __WOLIF_CONTROL_CONSOLE_APPLICATION_H__

#include "Application/application_base.h"
#include <vector>
#include <string>

namespace wolif {
namespace app {

class ConsoleApplication : public ApplicationBase {
public:
    /// @brief Parse command line arguments (console-only feature).
    void parse(int argc, char* argv[]);

    void run() override;

private:
    std::vector<std::string> tasks_;  ///< Task list from command line
};

} // namespace app
} // namespace wolif

#endif
