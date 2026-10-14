/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

/**
 * @file
 * @brief Versioned recipe manager: commit, save, load, transactional edit.
 */
#ifndef __WOLIF_CENTER_CONTROL_RECIPE_RECIPE_MANAGER_H__
#define __WOLIF_CENTER_CONTROL_RECIPE_RECIPE_MANAGER_H__
#include "Recipe/IVersioned.h"
#include "Method/meta.h"
#include "Device/device_strategy.h"
#include "Event/event_bus.h"

#include <nlohmann/json.hpp>

#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace wolif {
namespace recipe {

class RecipeManager : public wolif::device::IDeviceExt,
                    public wolif::device::IMethodProvider,
                    public IVersionMaterial{
public:
    RecipeManager() = default;
    ~RecipeManager() override;

    bool Open() override;
    void Close() override;

    std::vector<wolif::device::MethodEntry>& Methods() override;

    uint16_t TakeSlot(Transaction* t, ToolType type);
    void Replenish(Transaction* t, ToolType type, uint16_t pos = 0);
    void Clear(Transaction* t, ToolType type, uint16_t pos = 0);

    uint16_t TakeSlot(ToolType type);
    void Replenish(ToolType type, uint16_t pos = 0);
    void Clear(ToolType type, uint16_t pos = 0);
    const std::vector<int >& Slots(ToolType type) const;

    wolif::recipe::Snapshot GetSnapshot() const override;
    bool Restore(const Snapshot&) override;
    uint64_t Version() const override;
    wolif::recipe::Transaction* Begin() override;
    bool Commit(wolif::recipe::Transaction* t) override;
    void Rollback(wolif::recipe::Transaction*  t) override;
    State& Edit(wolif::recipe::Transaction* t) override;
    int Load(const std::string& file = "./config/tool.json");
    int Save() const;
    int Save(const wolif::recipe::Snapshot& s) const;
private:
    wolif::recipe::Snapshot current();
    const wolif::recipe::Snapshot current() const;
    mutable std::mutex mtx_;
    std::shared_ptr<const State> current_{std::make_shared<State>()};
    nlohmann::ordered_json data_;
    std::string filename_;
    wolif::event::SubscriptionHandle tool_change_sub_;  // subscribe to tool change events
};
}
}
#endif