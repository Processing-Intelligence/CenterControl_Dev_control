/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

#include "Recipe/RecipeManager.h"
#include "cc_log.h"
#include "Event/events.h"
#include "Event/event_bus.h"
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <iostream>

using wolif::meta::MethodRegistry;

// 构造即挂语义注册策略：DeviceManager::InitAll 先 RegisterMethods() 再 Open()，
// 只有在这里挂上，kMaterial* 方法（精定位单元 look_up 的物料接口）才会被注册。
wolif::recipe::RecipeManager::RecipeManager()
{
    AddStrategy(std::make_shared<wolif::device::SemanticStrategy>());
}

wolif::recipe::RecipeManager::~RecipeManager()
{
    Save();
}

bool wolif::recipe::RecipeManager::Open()
{
    bool ok = (Load() == 0);

    // Subscribe to tool change events: update tool magazine transactionally
    tool_change_sub_ = wolif::event::EventBus::instance().subscribe<wolif::event::ToolChangeEvent>(
        wolif::event::topic::kToolChange,
        [this](const wolif::event::ToolChangeEvent& ev) {
            if (!ev.success) {
                CC::Log::Error("[RecipeManager] Tool change failed, no commit");
                return;
            }
            CC::Log::Info("[RecipeManager] Received tool change event: tool_pos={}", (int)ev.tool_pos);

            // Begin transaction
            Transaction* tx = Begin();
            if (!tx) {
                CC::Log::Error("[RecipeManager] Failed to begin transaction");
                return;
            }

            try {
                // Update tool rack: store new tool position
                Edit(tx).racks_[ToolType::Cut].slots[0] = ev.tool_pos;

                // Commit
                if (Commit(tx)) {
                    CC::Log::Info("[RecipeManager] Tool change committed successfully");
                } else {
                    CC::Log::Error("[RecipeManager] Commit failed, rolling back");
                    Rollback(tx);
                }
            } catch (...) {
                CC::Log::Error("[RecipeManager] Exception during tool change, rolling back");
                Rollback(tx);
            }
        });

    CC::Log::Info("[RecipeManager] Subscribed to tool change events");
    return ok;
}

void wolif::recipe::RecipeManager::Close()
{
    Save();
}

std::vector<wolif::device::MethodEntry> &wolif::recipe::RecipeManager::Methods()
{
    static std::vector<wolif::device::MethodEntry> ret = {
        { wolif::meta::kMaterialGetGrindPos, [this](MethodRegistry& r) {
            r.regist(meta::kMaterialGetGrindPos, std::function<uint16_t()>(
                [this] { return TakeSlot(ToolType::Grind); })); } },
        { meta::kMaterialGetCutPos, [this](MethodRegistry& r) {
            r.regist(meta::kMaterialGetCutPos, std::function<uint16_t()>(
                [this] { return TakeSlot(ToolType::Cut); })); } },
        { meta::kMaterialGetPos, [this](MethodRegistry& r) {
            // ???????????? Deps???ToolChangeDeps.get_tool_pos_ = uint8_t(int32_t)
            r.regist(meta::kMaterialGetPos, std::function<uint8_t(int32_t)>(
                [this](int32_t t) { return static_cast<uint8_t>(
                    TakeSlot(static_cast<ToolType>(t))); })); } },
        { meta::kMaterialReplenish, [this](MethodRegistry& r) {
            r.regist(meta::kMaterialReplenish, std::function<void(uint16_t)>(
                [this](uint16_t p) {
                    Replenish(p <= 30 ? ToolType::Cut : ToolType::Grind,
                              p <= 30 ? p : static_cast<uint16_t>(p - 30)); })); } },
        { meta::kMaterialClear, [this](MethodRegistry& r) {
            r.regist(meta::kMaterialClear, std::function<void(uint16_t)>(
                [this](uint16_t p) {
                    Clear(p <= 30 ? ToolType::Cut : ToolType::Grind,
                          p <= 30 ? p : static_cast<uint16_t>(p - 30)); })); } },
        { meta::kMaterialSave, [this](MethodRegistry& r) {
            r.regist(meta::kMaterialSave, std::function<int()>(
                [this] { return Save(); })); } }
    };
    return ret;
}
uint16_t wolif::recipe::RecipeManager::TakeSlot(Transaction *t, ToolType type)
{
    auto& slots = Edit(t).racks_.at(type).slots;
    for(std::size_t i = 0; i < slots.size();++i){
        if(slots[i] != 0){
            slots[i] = 0;
            return static_cast<uint16_t>(i + 1);
        }
    }
    return 0;
}

void wolif::recipe::RecipeManager::Replenish(Transaction *t, ToolType type, uint16_t pos)
{
    auto& slots = Edit(t).racks_.at(type).slots;
    if(pos > slots.size()) return;
    if(pos == 0) std::fill(slots.begin(), slots.end() , 1);
    else slots[pos - 1] = 1;
}

void wolif::recipe::RecipeManager::Clear(Transaction *t, ToolType type, uint16_t pos)
{
    auto& slots = Edit(t).racks_.at(type).slots;
    if(pos > slots.size()) return;
    if(pos == 0) std::fill(slots.begin(), slots.end() , 0);
    else slots[pos - 1] = 0;
}

uint16_t wolif::recipe::RecipeManager::TakeSlot(ToolType type)
{
    Transaction* t = Begin();
    uint16_t pos = TakeSlot(t, type);
    if(pos)
        Commit(t);
    else
        Rollback(t);
    delete t;   // ??? Begin() ??? new ??????????????????
    return pos;
}

void wolif::recipe::RecipeManager::Replenish(ToolType type, uint16_t pos)
{
    Transaction* t = Begin();
    Replenish(t, type, pos);
    Commit(t);
    delete t;   // ??? Begin() ??? new ??????????????????
}

void wolif::recipe::RecipeManager::Clear(ToolType type, uint16_t pos)
{
    Transaction* t = Begin();
    Clear(t, type, pos);
    Commit(t);
    delete t;   // ??? Begin() ??? new ??????????????????
}

const std::vector<int> &wolif::recipe::RecipeManager::Slots(ToolType type) const
{   
    // ??????????????????????????????????????????????????????????????????????????????????????????
    // COW ????????? immutable?????????????????? current_ ??????????????????????????????
    return current()->racks_.at(type).slots;
}

 wolif::recipe::Snapshot wolif::recipe::RecipeManager::GetSnapshot() const
{
    return current();
}

bool wolif::recipe::RecipeManager::Restore(const Snapshot & s)
{
    if(!s) return false;
    std::lock_guard<std::mutex>lk(mtx_);
    current_ = s;
    return true;
}

uint64_t wolif::recipe::RecipeManager::Version() const
{
    return current()->version;
}

wolif::recipe::Transaction* wolif::recipe::RecipeManager::Begin()
{
    // ??????????????? Transaction* t ???????????????????????????UB/?????????
    auto t = std::make_unique<wolif::recipe::Transaction>();
    t->base = current();
    t->work = std::make_shared<State>(*t->base);
    return t.release();
}

bool wolif::recipe::RecipeManager::Commit(wolif::recipe::Transaction *t)
{
    if(!t->work) return false;
    if (*t->work == *t->base) { t->work.reset(); return true; }
    t->work->version = t->base->version + 1;
    // ??? ???????????????????????????????????????????????????????????????????????????????????????????????????
    //    ????????????"??????????????????????????????"?????????/?????????????????????
    if (Save(t->work) != 0) { t->work.reset(); return false; }
    {
        std::lock_guard<std::mutex> lk(mtx_);
        // ??? ??????????????????base ?????????????????????????????????????????? ??????????????????????????????
        if (current_.get() != t->base.get()) { t->work.reset(); return false; }
        current_ = t->work;   // ??? ????????????????????????
    }
    t->work.reset();
    // TODO(????????????): ????????????????????? material.updated???UI ????????????
    return true;
}

void wolif::recipe::RecipeManager::Rollback(wolif::recipe::Transaction *t)
{
    t->work.reset();
}

wolif::recipe::State &wolif::recipe::RecipeManager::Edit(wolif::recipe::Transaction *t)
{
    if (!t->work) throw std::runtime_error("transaction already ended");
    return *t->work;
}

int wolif::recipe::RecipeManager::Load(const std::string &file)
{
    std::ifstream f(file);
    if (!f.is_open()) { CC::Log::Error("[Material] open failure: {}", file); return -1; }
    try { f >> data_; }
    catch (const nlohmann::json::parse_error& e) {
        CC::Log::Error("[Material] json parse: {}", e.what()); return -2;
    }
    auto s = std::make_shared<State>();
    s->racks_[ToolType::Grind] = { "grind", 30, data_["Tool"]["grind"].get<std::vector<int>>() };
    s->racks_[ToolType::Cut]   = { "cut",   30, data_["Tool"]["cut"].get<std::vector<int>>() };
    {
        std::lock_guard<std::mutex> lk(mtx_);
        current_ = s;
    }
    filename_ = file;
    // Publish recipe.loaded.
    {
        wolif::event::RecipeLoadedEvent ev;
        ev.file = file;
        ev.version = current_->version;
        wolif::event::EventBus::instance().publish(
            wolif::event::topic::kRecipeLoaded, ev);
    }
    return 0;
    return 0;
}

int wolif::recipe::RecipeManager::Save() const
{
    return Save(current());
}

int wolif::recipe::RecipeManager::Save(const wolif::recipe::Snapshot& s) const
{
    if (filename_.empty()) return 0;              // ??? Load ?????????????????????
    if (!s) { CC::Log::Error("[Material] save: null snapshot"); return -2; }
    // ?????????data_ ??? const ?????????????????? const???????????????????????????????????? 193/194??????
    // ???????????? json ????????????????????? slots ??????????????????????????? key/?????????????????????
    nlohmann::ordered_json data = data_;
    data["Tool"]["grind"] = s->racks_.at(ToolType::Grind).slots;
    data["Tool"]["cut"]   = s->racks_.at(ToolType::Cut).slots;
    std::string tmp = filename_ + ".tmp";
    {
        std::ofstream o(tmp);
        if (!o.is_open()) { CC::Log::Error("[Material] save failure"); return -1; }
        o << data.dump(2);
    }
    if (std::rename(tmp.c_str(), filename_.c_str()) != 0)   // ???????????????????????????
    { CC::Log::Error("[Material] rename failure"); return -3; }
    return 0;
}

wolif::recipe::Snapshot wolif::recipe::RecipeManager::current()
{
    std::lock_guard<std::mutex> lk(mtx_);
    return current_;
}

const wolif::recipe::Snapshot wolif::recipe::RecipeManager::current() const
{
    std::lock_guard<std::mutex> lk(mtx_);
    return current_;
}
