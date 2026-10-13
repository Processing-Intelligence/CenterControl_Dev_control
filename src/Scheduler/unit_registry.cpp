#include "Scheduler/unit_registry.h"
#include "Scheduler/device_loader.h"

namespace wolif {
namespace scheduler {

void UnitRegistry::registerUnit(const std::string& name,
                                std::shared_ptr<process::ProcessUnit> unit) {
    // Auto-hook: register this unit's device dependencies with DeviceLoader.
    DeviceLoader::instance().registerDeps({
        .unit_name = name,
        .methods = unit->getDeps()
    });
    units_[name] = std::move(unit);
}

process::ProcessUnit* UnitRegistry::find(const std::string& name) const {
    auto it = units_.find(name);
    return it == units_.end() ? nullptr : it->second.get();
}

std::vector<std::string> UnitRegistry::listNames() const {
    std::vector<std::string> names;
    names.reserve(units_.size());
    for (const auto& [k, v] : units_) names.push_back(k);
    return names;
}

} // namespace scheduler
} // namespace wolif