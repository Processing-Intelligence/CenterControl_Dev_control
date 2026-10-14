/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

/**
 * @file
 * @brief Precision localization unit (id=1): SRLink profile + correction.
 */
#ifndef __WOLIF_PROCESS_PRECISION_LOCALIZATIION_UNIT_H__
#define __WOLIF_PROCESS_PRECISION_LOCALIZATION_UNIT_H__

#include "process_unit.h"
#include <memory>
#include <string>
#include <functional>


namespace wolif {
namespace process {
class BeforePrecisionLocalizationNode;
class PrecisionLocalizationNode;
class AfterPrecisionLocalizationNode;

struct PrecisionLocalizationDeps{
    // === PLC write methods: precision.plc.set.<signal> ===
    std::function<void(int)> plc_set_function_;
    std::function<void(int)> plc_set_aubo_tpos_;
    std::function<void(int)> plc_set_rotary_trig_;
    std::function<void(int)> plc_set_rotary_tpos_;

    // === PLC wait methods: precision.plc.wait.<signal> ===
    std::function<bool()> plc_read_work_state_;
    std::function<bool(int, int)> plc_read_function_state_;
    std::function<bool(int, int)> plc_read_aubo_state_;
    std::function<bool(int, int)> plc_read_rotary_state_;
    std::function<bool()> plc_read_error_state_;

    // === SRLink methods: precision.srlink.<method> ===
    std::function<void()> srlink_get_link_;

    // === Local helpers ===
    std::function<void()> save_data_;
    std::function<bool()> validate_;
    std::function<void()> resistence_;

    // === Config ===
    int timeout_ms_ = 360;
    int settle_ms_ = 500;
    int max_iter = 100;
    double accuracy = 0.1;
    int pos = 0;
};

class PrecisionLocalizationUnit: public ProcessUnit {
public:
    static const char* StaticId() {return "1";}
    static const char* StaticName() {return "precision_localization";}

    PrecisionLocalizationUnit();

    /// @brief Device methods this unit depends on.
    std::vector<std::string> getDeps() const override {
        return {
            "precision.plc.wait.work_state", "precision.plc.set.function",
            "precision.plc.wait.function_state", "precision.flexiv.set.aubo_tpos",
            "precision.flexiv.wait.aubo_state", "precision.srlink.read.link",
            "precision.vision.save.data", "precision.plc.wait.error_state",
            "precision.vision.validate.data", "precision.plc.set.rotary_trig",
            "precision.plc.set.rotary_tpos", "precision.plc.wait.rotary_state"
        };
    }
    explicit PrecisionLocalizationUnit(PrecisionLocalizationDeps deps);

    virtual ~PrecisionLocalizationUnit() override = default;

    const PrecisionLocalizationDeps& deps() const {return deps_;}
    PrecisionLocalizationDeps& deps() {return deps_;}

    /// @brief Bind all deps from MethodRegistry, fallback to default stubs if not found.
    void bindDepsFromRegistry();

private:
    PrecisionLocalizationDeps deps_;
    friend class BeforePrecisionLocalizationNode;
    friend class PrecisionLocalizationNode;
    friend class AfterPrecisionLocalizationNode;
};
}
}
#endif