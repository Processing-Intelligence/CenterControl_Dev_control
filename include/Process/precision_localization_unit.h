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
    std::function<bool()> is_run_function;
    std::function<void(int) > set_function;
    std::function<bool(int, int) > wait_function_state;

    std::function<void(int) > set_aubo_tpos;
    std::function<bool(int, int) > wait_aubo_state;

    std::function<void() > get_link_function;
    std::function<void() > save_data_function;
    std::function<bool() > error_function;
    std::function<bool() > validate_function;

    std::function<void(int)> set_rotary_trig;
    std::function<void(int)> set_rotary_tpos;
    std::function<bool(int, int)> wait_rotary_state;
    std::function<void()> resistence_function;

    // nlohmann::ordered_json tmp_data;
    // std::vector<std::vector<int>>& tmp_data2;
    // std::vector<std::vector<int>>& tmp_data3;
    // std::tuple<int, int> ir;
    double precisionaccuracy;
    double mapcoeff;
    double mapcoeffinit;
    double accuracy = 0.1;     
    int settle_ms = 500;    
    int timeout_ms = 360; 
    int max_iter = 200;
    int pos;
};

class PrecisionLocalizationUnit: public ProcessUnit {
public:
    static const char* StaticId() {return "1";}
    static const char* StaticName() {return "precision_localization";}

    PrecisionLocalizationUnit();

    /// @brief Device methods this unit depends on.
    std::vector<std::string> getDeps() const override {
        return {
            "precision.is_run", "precision.set_function",
            "precision.wait_function_state", "precision.set_aubo_tpos",
            "precision.wait_aubo_state", "precision.get_link",
            "precision.save_data", "precision.error_check",
            "precision.validate", "precision.set_rotary_trig",
            "precision.set_rotary_tpos", "precision.wait_rotary_state"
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