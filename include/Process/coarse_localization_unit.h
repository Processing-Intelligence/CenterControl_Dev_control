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
    // SetPLC(Function, v)
    std::function<void(int)> set_function;
    // WaitPLC(FunctionState, v, timeout_ms)
    std::function<bool(int, int)> wait_function_state;

    std::function<void(int)> set_aubo_tpos;
    std::function<bool(int, int)> wait_aubo_state;

    std::function<void(int)> set_rotary_trig;
    std::function<void(int)> set_rotary_tpos;
    std::function<bool(int, int)> wait_rotary_state;

    
    std::function<bool(double& /*offset*/)> capture_offset;

    double accuracy = 0.1;     
    int settle_ms = 500;    
    int timeout_ms = 360; 
    int max_iter = 200;    
};

class CoarseLocalizationUnit : public ProcessUnit {
public:
    static const char* StaticId()   { return "2"; }
    static const char* StaticName() { return "coarse_localization"; }

    CoarseLocalizationUnit();

    /// @brief Device methods this unit depends on.
    std::vector<std::string> getDeps() const override {
        return {
            "coarse.set_function", "coarse.wait_function_state",
            "coarse.set_aubo_tpos", "coarse.wait_aubo_state",
            "coarse.set_rotary_trig", "coarse.set_rotary_tpos",
            "coarse.wait_rotary_state", "coarse.capture_offset"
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
