/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

/**
 * @file
 * @brief Interface for versioned objects used by RecipeManager.
 */
#ifndef __WOLIF_CENTER_CONTROL_RECIPE_VERSION_H__
#define __WOLIF_CENTER_CONTROL_RECIPE_VERSION_H__
#include <map>
#include <memory>
#include <string>
#include <vector>
#include <stdint.h>

namespace wolif {
namespace recipe{

enum class ToolType : uint16_t { Cut = 1, Grind = 2 };
struct ToolRack{
    std::string name;
    uint16_t size = 20;
    std::vector<int> slots;
    bool operator==(const ToolRack& o) const {
        return name == o.name && slots == o.slots;
    }
};

struct State{
    std::map<ToolType, ToolRack > racks_;
    uint64_t version = 0;
    bool operator==(const State& o) const {return racks_ == o.racks_;}
};

using Snapshot = std::shared_ptr<const State>;

struct Transaction{
    Snapshot base;
    std::shared_ptr<State> work;
};

class IVersionMaterial {
public:
    virtual ~IVersionMaterial() = default;
    virtual Snapshot GetSnapshot() const = 0;
    virtual bool Restore(const Snapshot&) = 0;
    virtual uint64_t Version() const = 0;

    virtual Transaction* Begin() = 0;
    virtual bool Commit(Transaction*) = 0;
    virtual void Rollback(Transaction*) = 0;
    virtual State& Edit(Transaction*) = 0;
};
}
}
#endif