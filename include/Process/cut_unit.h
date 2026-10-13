/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

/**
 * @file
 * @brief Cutting process unit (id=5): program number, flexiv trigger, termination.
 */
#ifndef __WOLIF_CENTER_CONTROL_PROCESS_CUT_UNIT_H__
#define __WOLIF_CENTER_CONTROL_PROCESS_CUT_UNIT_H__

#include "process_unit.h"
#include <memory>
#include <string>
#include <functional>

namespace wolif{
namespace process{
struct CutDeps{
    std::function<bool(const std::string&, const int&) > open_conn_;
    std::function<void(const int&)> set_func_;
    std::function<bool(const int&, const int&)> wait_func_state_;
    std::function<void(int32_t) > set_prog_num_;
    std::function<void(const int&) > set_flexiv_trig_;
    std::function<bool(const int&, const int&)> wait_flexiv_state_;
    std::function<uint8_t() > get_termination_signal_;
    std::function<void()> close_func_;
    std::function<bool() > is_run_func_;
    std::function<void(const int&) > force_set_flexiv_trig_;
    std::string ip_;
    int port_;
    int timeout_ms_ = 360;
    int settle_ms_ = 500;
    int32_t data_ = 0;
};

class CutOpenConnectionNode;
class CutActionNode;
class CutGetTerminationSignalNode;
class CutTerminationNode;

class CutUnit: public ProcessUnit{
public:
    static const char* StaticId() {return "5";}
    static const char* StaticName() {return "cut";}

    CutUnit();

    /// @brief Device methods this unit depends on.
    std::vector<std::string> getDeps() const override {
        return {
            "cut.open", "cut.set_func", "cut.wait_func_state", "cut.set_prog",
            "cut.set_flexiv_trig", "cut.wait_flexiv_state", "cut.get_termination",
            "cut.close", "cut.is_run", "cut.force_set_flexiv_trig"
        };
    }
    explicit CutUnit(CutDeps deps);
    virtual ~CutUnit() override = default;
    const CutDeps& deps() const {return deps_;}
    CutDeps& deps() {return deps_;}

    /// @brief Bind all deps from MethodRegistry, fallback to default stubs if not found.
    void bindDepsFromRegistry();

private:
    CutDeps deps_;
    friend class CutOpenConnectionNode;
    friend class CutActionNode;
    friend class CutGetTerminationSignalNode;
    friend class CutTerminationNode;
};
}
}
#endif