/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

#ifndef __WOLIF_CENTER_CONTROL_PROCESS_PROCESS_NODE_H__
#define __WOLIF_CENTER_CONTROL_PROCESS_PROCESS_NODE_H__

#include <string>
#include <functional>
#include <chrono>
#include <memory>

namespace wolif {
namespace process {

/**
 * @brief Per-node execution state.
 */
enum class NodeState {
    IDLE,      ///< Not started.
    RUNNING,   ///< Currently executing.
    SUCCESS,   ///< Completed successfully.
    FAILED,    ///< Returned non-zero.
    TIMEOUT,   ///< Timed out (used by spin/poll nodes).
    SKIPPED    ///< Skipped by a condition.
};

/**
 * @brief Result of a node execution.
 */
struct NodeResult {
    bool success = false;          ///< true if the node returned 0.
    int error_code = 0;            ///< Node's non-zero return code on failure.
    std::string error_msg;         ///< Human-readable failure reason.

    /// @return A success result.
    static NodeResult OK() { return {true, 0, ""}; }
    /// @return A failure result with code and message.
    static NodeResult Fail(int code, const std::string& msg) {
        return {false, code, msg};
    }
};

/**
 * @brief Abstract action interface executed by a ProcessNode.
 */
class INodeAction {
public:
    virtual ~INodeAction() = default;
    /// @brief Execute the node; returns 0 on success.
    virtual int do_execute() = 0;
};

/**
 * @brief One step in a ProcessUnit's sequence.
 *
 * Template method: do_execute() runs pre_execute -> execute -> post_execute
 * and times the run. Subclasses implement execute() with the actual work.
 */
class ProcessNode : public INodeAction {
public:
    ProcessNode(std::string id, std::string name)
        : id_(id), name_(std::move(name)) {}
    virtual ~ProcessNode() = default;

    /// @brief Final template method; do not override.
    virtual int do_execute() final;
    /// @brief Hook run before execute(). Return non-zero to abort.
    virtual int pre_execute() = 0;
    /// @brief Hook run after execute(). Return non-zero to mark failure.
    virtual int post_execute() = 0;
    /// @brief Reset the node to IDLE.
    virtual void reset() = 0;

    /// @return Current node state.
    NodeState GetState() const { return state_; }
    /// @return The node's short id.
    const char* GetId() const { return id_.c_str(); }
    /// @return The node's human-readable name.
    const char* GetName() const { return name_.c_str(); }
    /// @return The last error message recorded by the node.
    const char* GetLastError() const { return last_error_.c_str(); }

    /**
     * @brief Wall-clock duration of the last (or current) run.
     * @return Milliseconds. Returns elapsed-so-far if still RUNNING.
     */
    double GetElapsedMs() const {
        auto end = (state_ == NodeState::RUNNING)
            ? std::chrono::steady_clock::now() : end_time_;
        return std::chrono::duration<double, std::milli>(end - start_time_).count();
    }

private:
    virtual int execute() = 0;

    std::string id_;
    std::string name_;
    NodeState state_ = NodeState::IDLE;
    std::chrono::steady_clock::time_point start_time_;
    std::chrono::steady_clock::time_point end_time_;
    std::string last_error_;
};

/**
 * @brief A node that only evaluates a condition (pre/post hooks are no-ops).
 *
 * Used as the condition half of a SpinNode.
 */
class ConditionNode : public ProcessNode {
public:
    ConditionNode(std::string id, std::string name) : ProcessNode(id, name) {}
    virtual ~ConditionNode() = default;
    int pre_execute() override { return 0; }
    int post_execute() override { return 0; }
    void reset() override {}
private:
    virtual int execute() override;
};

/**
 * @brief A polling node: repeatedly checks conditions until one fires or times out.
 *
 * Owns a list of condition nodes and a list of execute nodes; used to wait
 * for PLC states, robot termination signals, etc.
 */
class SpinNode : public ProcessNode {
public:
    SpinNode(std::string id, std::string name) : ProcessNode(id, name) {}
    virtual ~SpinNode() = default;
    int pre_execute() override { return 0; }
    int post_execute() override { return 0; }
    void reset() override {}
    /// @brief Attach a condition node.
    void add_condition_node(std::shared_ptr<ConditionNode>);
    /// @brief Attach an execute node.
    void add_execute_node(std::shared_ptr<ProcessNode>);
private:
    virtual int execute() override;
    std::vector<std::shared_ptr<ConditionNode>> condition_nodes_;
    std::vector<std::shared_ptr<ProcessNode>> execute_nodes_;
};

} // namespace process
} // namespace wolif
#endif
