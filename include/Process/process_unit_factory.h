/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

#ifndef __WOLIF_CENTER_CONTROL_PROCESS_PROCESS_UNIT_FACTORY_H__
#define __WOLIF_CENTER_CONTROL_PROCESS_PROCESS_UNIT_FACTORY_H__

#include <string>
#include <unordered_map>
#include <memory>
#include <functional>
#include <vector>
#include <typeindex>
#include <typeinfo>

namespace wolif {
namespace process {

class ProcessUnit;
using CreateUnitFunc = std::function<std::shared_ptr<ProcessUnit>()>;

/**
 * @brief Registry of process unit constructors, keyed by unit id.
 *
 * Units self-register at static-init time via WOLIF_REGISTER_PROCESS_UNIT.
 * The factory can then instantiate a unit by id (e.g. driven by a recipe
 * editor or a JSON flow interpreter).
 *
 * Singleton.
 */
class ProcessUnitFactory {
public:
    /// @return The singleton instance.
    static ProcessUnitFactory& Instance() {
        static ProcessUnitFactory inst;
        return inst;
    }

    /**
     * @brief Register a unit with an explicit factory function.
     * @param id   Short numeric id, e.g. "6".
     * @param name Human-readable name, e.g. "tool change".
     * @param func Factory that returns a new unit instance.
     */
    void Register(const std::string& id, const std::string& name, CreateUnitFunc func);

    /**
     * @brief Templated registration: register Class with its default constructor.
     * @tparam T Unit class; must expose StaticId() and StaticName().
     */
    template <typename T>
    void Register(const std::string& id, const std::string& name) {
        std::type_index ti(typeid(T));
        factories_.insert_or_assign(
            id,
            FacToryInfo{
                name,
                []() -> std::shared_ptr<ProcessUnit> { return std::make_shared<T>(); },
                ti});
        type_to_id_[ti] = id;
    }

    /**
     * @brief Instantiate a unit by id.
     * @param id Unit id.
     * @return New unit instance, or nullptr if the id is unknown.
     */
    std::shared_ptr<ProcessUnit> Create(const std::string& id);

    /// @return List of (id, name) pairs for every registered unit.
    std::vector<std::pair<std::string, std::string>> ListAll() const;

    /// @return true if the id is registered.
    bool Has(const std::string& id) const;

    /**
     * @brief Reverse-lookup the id for a live unit instance.
     * @param unit Live unit pointer (may be nullptr).
     * @return The id, or empty string if not found.
     */
    std::string GetIdByInstance(const ProcessUnit* unit) const;

private:
    ProcessUnitFactory() = default;

    struct FacToryInfo {
        std::string name;
        CreateUnitFunc func;
        std::type_index type;
    };
    std::unordered_map<std::string, FacToryInfo> factories_;
    std::unordered_map<std::type_index, std::string> type_to_id_;
};

} // namespace process
} // namespace wolif

/**
 * @file
 *
 * Usage:
 *   class GrindUnit : public ProcessUnit {
 *     static const char* StaticId();    // e.g. "4"
 *     static const char* StaticName();  // e.g. "grind"
 *   };
 *   WOLIF_REGISTER_PROCESS_UNIT(GrindUnit);
 */
#if defined(__GNUC__) || defined(__clang__)
#define WOLIF_PU_UNUSED __attribute__((unused))
#else
#define WOLIF_PU_UNUSED
#endif

/**
 * @brief Statically register a ProcessUnit subclass at static-init time.
 * @param Class The unit class name (must define StaticId/StaticName).
 */
#define WOLIF_REGISTER_PROCESS_UNIT(Class)                                      \
    namespace {                                                                 \
    static bool Class##_auto_reg WOLIF_PU_UNUSED = [] {                        \
        ::wolif::process::ProcessUnitFactory::Instance().Register<Class>(       \
            Class::StaticId(), Class::StaticName());                            \
        return true;                                                            \
    }();                                                                        \
    }

#endif
