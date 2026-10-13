/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

#include "process_unit_factory.h"
#include "process_unit.h"
using namespace wolif::process;

void wolif::process::ProcessUnitFactory::Register(
    const std::string &id,
    const std::string &name,
    CreateUnitFunc func)
{
    factories_.insert_or_assign(
        id,
        FacToryInfo{name, std::move(func), std::type_index(typeid(void))});
}

std::shared_ptr<ProcessUnit> wolif::process::ProcessUnitFactory::Create(
    const std::string &id)
{
    auto iter = factories_.find(id);
    return iter == factories_.end() ? nullptr : iter->second.func();
}

std::vector<std::pair<std::string, std::string>>
wolif::process::ProcessUnitFactory::ListAll() const
{
    std::vector<std::pair<std::string, std::string>> res;
        for (const auto& [id, info] : factories_) {
            res.push_back({id, info.name});
        }
        return res;
}

bool wolif::process::ProcessUnitFactory::Has(const std::string &id) const
{
    return factories_.find(id) != factories_.end();
}

std::string wolif::process::ProcessUnitFactory::GetIdByInstance(
    const ProcessUnit* unit) const
{
    if (unit == nullptr) {
        return {};
    }
    auto iter = type_to_id_.find(std::type_index(typeid(*unit)));
    if (iter != type_to_id_.end()) {
        return iter->second;
    }
    // 旧接口注册的实例没有类型映射，回退为实例自身携带的 id
    return unit->GetId();
}
