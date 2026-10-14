/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

#ifndef __WOLIF_CENTER_CONTROL_DEVICE_DEVICE_STRATEGY_H__
#define __WOLIF_CENTER_CONTROL_DEVICE_DEVICE_STRATEGY_H__

#include <iostream>
#include <cctype>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "Device/device.h"
#include "Method/method_register.h"
#include "Event/events.h"
#include "Event/event_bus.h"

namespace wolif {
namespace device {

class IDeviceExt;

/**
 * @brief One registration entry for a semantic-style device.
 *
 * A device that implements IMethodProvider returns a vector of these. Each
 * entry binds a meta name to a registrar callback that installs the actual
 * std::function into the MethodRegistry.
 */
struct MethodEntry {
    std::string key;                                          ///< Meta name, e.g. "flexiv.get_grind_term".
    std::function<void(meta::MethodRegistry&)> registrar;    ///< Callback that installs the callable.
};

/**
 * @brief Mixin interface for devices that expose a list of MethodEntry.
 *
 * Flexiv and SRLink devices use this instead of point-table registration.
 */
class IMethodProvider {
public:
    virtual ~IMethodProvider() = default;
    /// @return Mutable list of method entries this device provides.
    virtual std::vector<MethodEntry>& Methods() = 0;
};

/**
 * @brief Strategy interface that registers/unregisters a device's meta names.
 *
 * Two built-in strategies exist:
 *  - PointTableStrategy: walks DataPoints() and generates read/write meta names.
 *  - SemanticStrategy:    delegates to IMethodProvider::Methods().
 */
class IRegisterStrategy {
public:
    virtual ~IRegisterStrategy() = default;
    /// @brief Install this device's methods into the MethodRegistry.
    virtual void Register(IDeviceExt* dev) = 0;
    /// @brief Remove this device's methods from the MethodRegistry.
    virtual void Unregister(IDeviceExt* dev) = 0;
    /// @return The domain prefix owned by this strategy (e.g. "plc").
    virtual std::string Domain() const { return {}; }
};

/**
 * @brief Unified device contract: lifecycle + strategy list + optional IO.
 *
 * A device owns zero or more IRegisterStrategy objects. RegisterMethods() and
 * UnregisterMethods() fan out to every strategy. Domains() collects all
 * strategy domains so DeviceManager can purge them on offline.
 *
 * The default Read/Write no-ops let point-table-driven devices inherit this
 * without reimplementing them; real devices override.
 */
class IDeviceExt {
public:
    virtual ~IDeviceExt() = default;

    /// @brief Open the underlying connection. @return true on success.
    virtual bool Open() = 0;
    /// @brief Close the underlying connection.
    virtual void Close() = 0;

    /// @brief Append a registration strategy (takes ownership).
    void AddStrategy(std::shared_ptr<IRegisterStrategy> s) { strategies_.push_back(std::move(s)); }
    /// @brief Run every strategy's Register().
    void RegisterMethods()   { for (auto& s : strategies_) if (s) s->Register(this); }
    /// @brief Run every strategy's Unregister().
    void UnregisterMethods() { for (auto& s : strategies_) if (s) s->Unregister(this); }

    /// @return All non-empty domains from the attached strategies.
    std::vector<std::string> Domains() const {
        std::vector<std::string> ds;
        for (const auto& s : strategies_)
            if (s) { auto d = s->Domain(); if (!d.empty()) ds.push_back(std::move(d)); }
        return ds;
    }

    /// @brief Optional point table (point-table-driven devices override).
    virtual const std::vector<device_abstraction::DataPoint>& DataPoints() const {
        static const std::vector<device_abstraction::DataPoint> empty;
        return empty;
    }
    /// @brief Optional raw read by point id.
    virtual bool Read(const std::string&, void*, int) { return false; }
    /// @brief Optional raw write by point id.
    virtual bool Write(const std::string&, const void*, int) { return false; }

protected:
    std::vector<std::shared_ptr<IRegisterStrategy>> strategies_;  ///< Attached strategies.
};

/**
 * @brief Point-table registration strategy (used by PLC).
 *
 * For every DataPoint the device exposes, generates a meta name of the form
 * "<domain>.read.<id_lower>" or "<domain>.write.<id_lower>" and binds it to a
 * lambda that calls Read() or Write().
 */
class PointTableStrategy : public IRegisterStrategy {
public:
    /// @param domain Domain prefix, e.g. "plc".
    explicit PointTableStrategy(std::string domain) : domain_(std::move(domain)) {}

    void Register(IDeviceExt* dev) override {
        std::cout << "[DEBUG] PointTableStrategy::Register() called for domain: " << domain_ << std::endl;
        for (const auto& dp : dev->DataPoints()) {
            using DT = device_abstraction::DataType;
            std::string key = domain_
                + (dp.access == device_abstraction::Access::READ ? ".read." : ".write.")
                + ToLower(dp.id);
            std::cout << "[DEBUG] PointTableStrategy registering: " << key << std::endl;

            // Broadcast event: UI will build method tree dynamically
            wolif::event::MethodRegisteredEvent ev;
            ev.device = domain_;
            ev.access = (dp.access == device_abstraction::Access::READ) ? "read" : "write";
            ev.method = ToLower(dp.id);
            wolif::event::EventBus::instance().publish(wolif::event::topic::kMethodRegistered, ev);

            switch (dp.type) {
                case DT::U8:  RegPoint<uint8_t>(key, dev, dp); break;
                case DT::I16: RegPoint<int16_t>(key, dev, dp); break;
                case DT::I32: RegPoint<int32_t>(key, dev, dp); break;
            }
        }
    }

    void Unregister(IDeviceExt*) override {
        meta::MethodRegistry::instance().unregist_prefix(domain_ + ".");
    }

    std::string Domain() const override { return domain_; }

private:
    template<typename T>
    void RegPoint(const std::string& key, IDeviceExt* dev,
                  const device_abstraction::DataPoint& dp) {
        auto& reg = meta::MethodRegistry::instance();
        if (dp.access == device_abstraction::Access::READ) {
            reg.regist(key, std::function<T()>([dev, id = dp.id] {
                T v{};
                dev->Read(id, &v, sizeof(T));
                return v;
            }));
        } else {
            reg.regist(key, std::function<void(T)>([dev, id = dp.id](T v) {
                dev->Write(id, &v, sizeof(T));
            }));
        }
    }

    static std::string ToLower(std::string s) {
        for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return s;
    }
    std::string domain_;
};

/**
 * @brief Semantic registration strategy (used by Flexiv / SRLink).
 *
 * Casts the device to IMethodProvider and installs every MethodEntry.
 */
class SemanticStrategy : public IRegisterStrategy {
public:
    void Register(IDeviceExt* dev) override {
        auto* provider = dynamic_cast<IMethodProvider*>(dev);
        if (!provider) return;
        auto& reg = meta::MethodRegistry::instance();
        for (auto& e : provider->Methods()) e.registrar(reg);
    }

    void Unregister(IDeviceExt* dev) override {
        auto* provider = dynamic_cast<IMethodProvider*>(dev);
        if (!provider) return;
        for (auto& e : provider->Methods())
            meta::MethodRegistry::instance().unregist(e.key);
    }
};

} // namespace device
} // namespace wolif
#endif
