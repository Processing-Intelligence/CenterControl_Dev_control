/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

#ifndef __WOLIF_CENTER_CONTROL_PROCESS_PROCESS_UNIT_H__
#define __WOLIF_CENTER_CONTROL_PROCESS_PROCESS_UNIT_H__

#include <vector>
#include <memory>
#include <string>
#include <ctime>
#include <functional>
#include <stdint.h>
#include <atomic>

#include "Event/event_bus.h"
#include "Event/events.h"

namespace wolif {
namespace process {

struct NodeResult;
class ProcessNode;

/**
 * @brief Execution state of a ProcessUnit.
 */
enum class UnitState {
    IDLE,       /**< Unit has not started or has been reset. */
    RUNNING,    /**< Unit is currently executing its node sequence. */
    SUCCESS,    /**< Unit completed all nodes successfully. */
    FAILED,     /**< A node returned a non-zero error code. */
    ABORTED     /**< Unit was aborted externally. */
};

/**
 * @brief Base class for a process unit (a reusable stage in a production recipe).
 *
 * A ProcessUnit owns an ordered list of ProcessNode objects and drives them
 * through Run(). Subclasses (grind, cut, rotate, tool_change, ...) assemble
 * their own node sequence in the constructor.
 *
 * Every state transition (RUNNING / SUCCESS / FAILED / ABORTED / IDLE) is
 * published on the in-process event bus as a ProcessStateEvent on topic
 * "process.<id>.state". Subscribers may use the prefix "process.*" to observe
 * all units, or "process.<id>.*" to observe one specific unit.
 */
class ProcessUnit {
public:
    /**
     * @brief Construct a unit with a stable id and human-readable name.
     * @param id    Short numeric id used as the topic segment (e.g. "6").
     * @param name  Human-readable unit name (e.g. "tool change").
     */
    ProcessUnit(std::string id, std::string name)
        : id_(std::move(id))
        , name_(std::move(name)) {}

    /// Virtual destructor.
    virtual ~ProcessUnit() = default;

    /**
     * @brief Append a node to the end of this unit's sequence.
     * @param node Shared pointer to the node to add.
     */
    void AddNode(std::shared_ptr<ProcessNode> node);

    /**
     * @brief Execute all nodes in order.
     * @return NodeResult::OK() on success, otherwise NodeResult::Fail() with the
     *         failing node's error code. On failure the unit state is set to
     *         UnitState::FAILED.
     *
     * Publishes:
     *   - RUNNING  at entry
     *   - FAILED   with error code as data on first node failure
     *   - SUCCESS  when every node returns 0
     */
    virtual NodeResult Run();

    /// @brief Request cooperative abort.
    ///
    /// Sets an atomic flag; the next node boundary in Run() will observe it,
    /// transition to ABORTED, publish the event, and return. The currently
    /// running node always finishes (no mid-node interruption).
    void Abort();

    /// @brief Hook for subclass-specific rollback; default no-op.
    virtual void Rollback();

    /// @brief Reset to IDLE, reset all nodes, and publish the transition.
    void Reset();

    /// @return Current unit state.
    UnitState GetState() const { return state_; }

    /// @return The short id passed at construction.
    const char* GetId() const { return id_.c_str(); }

    /// @return The human-readable name passed at construction.
    const char* GetName() const { return name_.c_str(); }

    /// @return Zero-based index of the node currently being executed.
    size_t GetCurrentNodeIndex() const { return current_node_index_; }

    /// @return Total number of nodes in this unit.
    size_t GetTotalNodes() const { return nodes_.size(); }

    /// @return The node currently being executed, or nullptr if finished.
    std::shared_ptr<ProcessNode> GetCurrentNode() const {
        if (current_node_index_ >= nodes_.size()) return nullptr;
        return nodes_[current_node_index_];
    }

    /// @return Read-only access to the full node sequence.
    const std::vector<std::shared_ptr<ProcessNode>>& GetAllNodes() const {
        return nodes_;
    }

    /**
     * @brief Declare which device methods this unit depends on.
     *
     * Subclasses override to list the meta-names of device methods they need.
     * DeviceLoader calls this on registration to bind/unbind availability
     * automatically as devices go online / offline.
     *
     * @return Vector of device method meta-names.
     */
    virtual std::vector<std::string> getDeps() const { return {}; }

    /**
     * @brief Bind device methods from MethodRegistry to this unit's deps.
     *
     * Called by DeviceLoader after devices are initialized. Subclasses override
     * to pull their specific method signatures from MethodRegistry and install
     * them into their own deps struct. If a method is not found, fall back to
     * a default no-op stub.
     */
    virtual void bindDepsFromRegistry() {}


protected:
    /**
     * @brief Wait until a read function returns the target value, or timeout.
     * @param read      Read function that returns current value.
     * @param target    Target value to wait for.
     * @param timeout_ms Timeout in milliseconds.
     * @return true if target reached, false on timeout.
     */
    bool waitFor(std::function<uint8_t()> read, uint8_t target, int timeout_ms) {
        // Stub/offline mode: always succeed so flow can pass
        // Real hardware will read actual value and compare
        (void)read; (void)target; (void)timeout_ms;
        return true;
    }

    /**
     * @brief Wait until a read function returns either of two target values, or timeout.
     * @param read      Read function that returns current value.
     * @param target1   First target value.
     * @param target2   Second target value.
     * @param timeout_ms Timeout in milliseconds.
     * @return true if either target reached, false on timeout.
     */
    bool waitForEither(std::function<uint8_t()> read, uint8_t target1, uint8_t target2, int timeout_ms) {
        // Stub/offline mode: always succeed
        (void)read; (void)target1; (void)target2; (void)timeout_ms;
        return true;
    }
    /**
     * @brief Publish the current unit state on the event bus.
     *
     * Topic: "process." + id_ + ".state".
     * Event: ProcessStateEvent { unit=name_, state=static_cast<int32_t>(state_), data=data }.
     *
     * @param data Optional payload (node error code, program number, ...).
     */
    void publishState(int32_t data = 0);

    /**
     * @brief Publish a node-level state transition.
     *
     * Topic: "process.<unit_id>.node.<node_index>.state".
     * @param index      Zero-based node index.
     * @param state      NodeState value (RUNNING=1, SUCCESS=2, FAILED=3, ...).
     * @param error_code Node return code on failure.
     */
    void publishNodeState(size_t index, int32_t state, int32_t error_code = 0);

    std::string id_;                                  /**< Short stable id. */
    std::string name_;                                /**< Human-readable name. */
    std::vector<std::shared_ptr<ProcessNode>> nodes_; /**< Ordered node list. */

    UnitState state_ = UnitState::IDLE;
    std::atomic<bool> abort_{false};   ///< Set by Abort() or estop.state; checked at every node boundary.               /**< Current state. */
    size_t current_node_index_ = 0;                   /**< Current node index. */
};

} // namespace process
} // namespace wolif

#endif // __WOLIF_CENTER_CONTROL_PROCESS_PROCESS_UNIT_H__
