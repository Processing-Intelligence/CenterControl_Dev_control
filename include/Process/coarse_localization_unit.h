/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

/**
 * @file
 * @brief Coarse localization unit (id=2): Aubo + rotary alignment.
 */
#ifndef __WOLIF_PROCESS_COARSE_LOCALIZATION_UNIT_H__
#define __WOLIF_PROCESS_COARSE_LOCALIZATION_UNIT_H__

#include "process_unit.h"
#include <memory>
#include <string>
#include <functional>

namespace wolif {
namespace process {

class EnterCoarseModeNode;
class CoarseAlignmentNode;
class ExitCoarseModeNode;

struct CoarseLocalizationDeps {
    // === PLC write methods: coarse.plc.set.<signal> ===
    std::function<void(int)> plc_set_function_;
    std::function<void(int)> plc_set_aubo_tpos_;
    std::function<void(int)> plc_set_rotary_trig_;
    std::function<void(int)> plc_set_rotary_tpos_;

    // === PLC wait methods: coarse.plc.wait.<signal> ===
    std::function<bool(int, int)> plc_read_function_state_;
    std::function<bool(int, int)> plc_read_aubo_state_;
    std::function<bool(int, int)> plc_read_rotary_state_;

    // === SRLink methods: coarse.srlink.<method> ===
    std::function<bool(double&)> srlink_capture_offset_;

    // === Config ===
    int timeout_ms_ = 360;
    int settle_ms_ = 500;
    int max_iter = 20;  // max iterations before fail
    double accuracy = 0.1;
};

class CoarseLocalizationUnit : public ProcessUnit {
public:
    static const char* StaticId()   { return "2"; }
    static const char* StaticName() { return "coarse_localization"; }

    CoarseLocalizationUnit();

    /// @brief Device methods this unit depends on.
    std::vector<std::string> getDeps() const override {
        return {
            "coarse.plc.set.function", "coarse.plc.wait.function_state",
            "coarse.flexiv.set.aubo_tpos", "coarse.flexiv.wait.aubo_state",
            "coarse.plc.set.rotary_trig", "coarse.plc.set.rotary_tpos",
            "coarse.plc.wait.rotary_state", "coarse.vision.read.capture_offset"
        };
    }
    explicit CoarseLocalizationUnit(CoarseLocalizationDeps deps);

    virtual ~CoarseLocalizationUnit() override = default;
    
    const CoarseLocalizationDeps& deps() const { return deps_; }
    CoarseLocalizationDeps&       deps()       { return deps_; }

    /// @brief Bind all deps from MethodRegistry, fallback to default stubs if not found.
    void bindDepsFromRegistry();

private:
    CoarseLocalizationDeps deps_;
    friend class EnterCoarseModeNode;
    friend class CoarseAlignmentNode;
    friend class ExitCoarseModeNode;
};

}  // namespace process
}  // namespace wolif

#endif
