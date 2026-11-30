#include "Scheduler/unit_proxy.h"
#include "Process/process_node.h"
#include "cc_log.h"
#include <iostream>

namespace wolif {
namespace scheduler {

process::NodeResult UnitProxy::run(int32_t /*param*/) {
    if (!unit_) return process::NodeResult::Fail(-1, "no unit");
    cached_state_.store(process::UnitState::RUNNING);
    CC::Log::Info("[UnitProxy] {} RUNNING", name());
    auto result = unit_->Run();
    cached_state_.store(result.success ? process::UnitState::SUCCESS
                                       : process::UnitState::FAILED);
    CC::Log::Info("[UnitProxy] {}{}", name(),
                  result.success ? " SUCCESS" : " FAILED");
    return result;
}

} // namespace scheduler
} // namespace wolif
