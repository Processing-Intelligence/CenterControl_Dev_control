/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

#include "process_unit.h"
#include <iostream>
#include "Error/error_manager.h"
#include "process_node.h"
#include "Scheduler/device_loader.h"

using namespace wolif::process;

void ProcessUnit::AddNode(std::shared_ptr<ProcessNode> node) {
    nodes_.push_back(std::move(node));
}

void ProcessUnit::publishState(int32_t data) {
    // Topic form: "process.<id>.state", e.g. "process.6.state" for tool change.
    // Subscribers may use "process.*" to observe all units.
    wolif::event::ProcessStateEvent ev;
    ev.unit  = name_;
    ev.state = static_cast<int32_t>(state_);
    ev.data  = data;
    const std::string topic = "process." + id_ + ".state";
    wolif::event::EventBus::instance().publish(topic, ev);
}

void ProcessUnit::publishNodeState(size_t index, int32_t state, int32_t error_code) {
    if (index >= nodes_.size()) return;
    wolif::event::NodeStateEvent ev;
    ev.unit  = name_;
    ev.node  = nodes_[index]->GetName();
    ev.node_index = static_cast<int32_t>(index);
    ev.state = state;
    ev.error_code = error_code;
    const std::string topic = "process." + id_ + ".node." + std::to_string(index) + ".state";
    wolif::event::EventBus::instance().publish(topic, ev);
}

NodeResult ProcessUnit::Run() {

    // Check device dependencies before starting.
    for (const auto& method : getDeps()) {
        bool avail = wolif::scheduler::DeviceLoader::instance().isAvailable(method);
        std::cout << "[ProcessUnit] deps check: " << method << " = " << (avail ? "OK" : "FAIL") << std::endl;
        if (!avail) {
            state_ = UnitState::FAILED;
            publishState(-1);
            std::string emsg = "device method unavailable: " + method;
            wolif::error::ErrorManager::Instance().raise(
                wolif::error::ErrDomain::Process, -1,
                std::string("process.") + id_, emsg,
                wolif::event::ErrorSeverity::Error, false);
            return NodeResult::Fail(-1, emsg);
        }
    }

    abort_.store(false);
    state_ = UnitState::RUNNING;
    current_node_index_ = 0;
    publishState();

    // Subscribe to estop.state for the duration of this Run().
    // The RAII handle is destroyed when Run() returns, auto-unsubscribing.
    auto estopHandle = wolif::event::EventBus::instance().subscribe<wolif::event::EstopEvent>(
        wolif::event::topic::kEstop,
        [this](const wolif::event::EstopEvent& ev) {
            if (ev.active) {
                abort_.store(true);
            }
        });

    std::cout << "[ProcessUnit] " << name_ << " has " << nodes_.size() << " nodes" << std::endl;
    for (size_t i = 0; i < nodes_.size(); ++i) {
        std::cout << "[ProcessUnit] node " << i << " executing..." << std::endl;
        // Cooperative cancel: check before each node. The currently running
        // node always finishes; we stop before starting the next one.
        if (abort_.load()) {
            state_ = UnitState::ABORTED;
            publishState();
            return NodeResult::Fail(-1, "aborted by estop or external Abort()");
        }

        current_node_index_ = i;

        // Publish node RUNNING, then execute, then SUCCESS/FAILED.
        publishNodeState(i, 1);  // RUNNING
        const int ret = nodes_[i]->do_execute();
        if (ret != 0) {
            publishNodeState(i, 3, ret);  // FAILED
            state_ = UnitState::FAILED;
            publishState(ret);
            std::string emsg = std::string("node '") + nodes_[i]->GetName()
                             + "' failed with code " + std::to_string(ret);
            wolif::error::ErrorManager::Instance().raise(
                wolif::error::ErrDomain::Process, ret & 0xFF,
                std::string("process.") + id_, emsg,
                wolif::event::ErrorSeverity::Error, false);
            return NodeResult::Fail(ret, emsg);
        }
        publishNodeState(i, 2);  // SUCCESS
    }

    state_ = UnitState::SUCCESS;
    publishState();
    return NodeResult::OK();
}

void ProcessUnit::Abort() {
    abort_.store(true);
    state_ = UnitState::ABORTED;
    publishState();
}

void ProcessUnit::Rollback() {
    // Default no-op; subclasses may override to undo side effects.
}

void ProcessUnit::Reset() {
    abort_.store(false);
    state_ = UnitState::IDLE;
    current_node_index_ = 0;
    for (auto& node : nodes_) {
        node->reset();
    }
    publishState();
}
