#include "Scheduler/unit_proxy.h"
#include "Process/process_node.h"
#include <iostream>

namespace wolif {
namespace scheduler {

process::NodeResult UnitProxy::run(int32_t /*param*/) {
    if (!unit_) return process::NodeResult::Fail(-1, "no unit");
    cached_state_.store(process::UnitState::RUNNING);
    std::cout << "[UnitProxy] " << name() << " RUNNING" << std::endl;
    auto result = unit_->Run();
    cached_state_.store(result.success ? process::UnitState::SUCCESS
                                       : process::UnitState::FAILED);
    std::cout << "[UnitProxy] " << name()
              << (result.success ? " SUCCESS" : " FAILED") << std::endl;
    return result;
}

} // namespace scheduler
} // namespace wolif
