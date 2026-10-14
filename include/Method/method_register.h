/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

#ifndef __WOLIF_CENTER_CONTROL_META_META_REGISTRY_H__
#define __WOLIF_CENTER_CONTROL_META_META_REGISTRY_H__

#include <any>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>

namespace wolif {
namespace meta {

/**
 * @brief Global method registry that decouples process units from device drivers.
 *
 * A device driver registers "meta names" (e.g. "plc.read.function_state") as
 * type-erased std::function callbacks. A process unit looks up the same meta
 * name by string and invokes the callback. Neither side includes the other's
 * header; they only agree on the string key and the function signature.
 *
 * Thread-safe. Singleton.
 */
class MethodRegistry {
public:
    /// @return The singleton instance.
    static MethodRegistry& instance() {
        static MethodRegistry inst;
        return inst;
    }

    /// @brief Get all registered method meta names
    std::vector<std::string> all_methods() const {
        std::vector<std::string> ret;
        ret.reserve(table_.size());
        for (const auto& pair : table_) {
            ret.push_back(pair.first);
        }
        return ret;
    }

    /**
     * @brief Register a callable under a meta name.
     * @param key  Dotted meta name, e.g. "plc.read.function_state".
     * @param f    Callable with a known signature.
     *
     * If the key already exists it is overwritten.
     */
    template<typename ReturnType, typename... Args>
    void regist(const std::string& key, std::function<ReturnType(Args...)> f) {
        std::lock_guard<std::mutex> lk(mtx_);
        table_[key] = std::any(std::move(f));
    }

    /**
     * @brief Look up a previously registered callable.
     * @tparam Sig The expected function signature, e.g. uint8_t().
     * @param key  Meta name to look up.
     * @return The callable, or an empty std::function if not found or the
     *         signature does not match (bad_any_cast is swallowed).
     */
    template<typename Sig>
    std::function<Sig> look_up(const std::string& key) const {
        std::lock_guard<std::mutex> lk(mtx_);
        auto it = table_.find(key);
        if (it == table_.end()) return {};
        try {
            return std::any_cast<std::function<Sig>>(it->second);
        } catch (const std::bad_any_cast) {
            return {};
        }
    }

    /// @return true if the key exists.
    bool has(const std::string& name) const {
        std::lock_guard<std::mutex> lk(mtx_);
        return table_.count(name) != 0;
    }

    /// @brief Remove all registered entries.
    void clear() {
        std::lock_guard<std::mutex> lk(mtx_);
        table_.clear();
    }

    /// @brief Remove a single key. @return true if it was present.
    bool unregist(const std::string& key) {
        std::lock_guard<std::mutex> lk(mtx_);
        return table_.erase(key) != 0;
    }

    /**
     * @brief Remove every key that starts with the given prefix.
     * @param prefix Domain prefix, e.g. "flexiv." (trailing dot included).
     * @return Number of entries removed.
     *
     * Used when a device goes offline to drop all its methods at once.
     */
    size_t unregist_prefix(const std::string& prefix) {
        std::lock_guard<std::mutex> lk(mtx_);
        size_t n = 0;
        for (auto it = table_.begin(); it != table_.end();) {
            if (it->first.rfind(prefix, 0) == 0) {
                it = table_.erase(it);
                ++n;
            } else {
                ++it;
            }
        }
        return n;
    }

private:
    mutable std::mutex mtx_;
    std::unordered_map<std::string, std::any> table_;
};

} // namespace meta
} // namespace wolif
#endif
