/**
 * @file process_node_test.cpp
 * @brief Unit tests for ProcessNode: lifecycle state machine (pre / execute /
 *        post), NodeResult, ConditionNode and SpinNode.
 */
#include <memory>
#include <string>

#include <gtest/gtest.h>

#include "Process/process_node.h"

using namespace wolif::process;

namespace {

class SimpleNode : public ProcessNode {
public:
    SimpleNode() : ProcessNode("n1", "simple") {}
    void configure(int pre, int exec, int post) {
        pre_ = pre; exec_ = exec; post_ = post;
    }
    int pre_execute() override { return pre_; }
    int post_execute() override { return post_; }
    void reset() override { ++resets_; }
    int resets() const { return resets_; }
private:
    int execute() override { return exec_; }
    int pre_ = 0, exec_ = 0, post_ = 0, resets_ = 0;
};

class FireCondition : public ConditionNode {
public:
    FireCondition() : ConditionNode("fire", "fire") {}
private:
    int execute() override { return 1; }   // condition met -> exit the spin
};

}  // namespace

TEST(ProcessNodeTest, SuccessPathSetsStateAndTimes) {
    SimpleNode node;
    node.configure(0, 0, 0);
    EXPECT_EQ(node.do_execute(), 0);
    EXPECT_EQ(node.GetState(), NodeState::SUCCESS);
    EXPECT_GE(node.GetElapsedMs(), 0.0);
    EXPECT_STREQ(node.GetName(), "simple");
    EXPECT_STREQ(node.GetId(), "n1");
}

TEST(ProcessNodeTest, PreExecuteFailureAborts) {
    SimpleNode node;
    node.configure(5, 0, 0);
    EXPECT_EQ(node.do_execute(), 5);
    EXPECT_EQ(node.GetState(), NodeState::FAILED);
    EXPECT_NE(std::string(node.GetLastError()).find("pre_execute failed"),
              std::string::npos);
}

TEST(ProcessNodeTest, ExecuteFailureFails) {
    SimpleNode node;
    node.configure(0, 7, 0);
    EXPECT_EQ(node.do_execute(), 7);
    EXPECT_EQ(node.GetState(), NodeState::FAILED);
    EXPECT_NE(std::string(node.GetLastError()).find("execute failed"),
              std::string::npos);
}

TEST(ProcessNodeTest, PostExecuteFailureFails) {
    SimpleNode node;
    node.configure(0, 0, 9);
    EXPECT_EQ(node.do_execute(), 9);
    EXPECT_EQ(node.GetState(), NodeState::FAILED);
    EXPECT_NE(std::string(node.GetLastError()).find("post_execute failed"),
              std::string::npos);
}

TEST(ProcessNodeTest, ResetInvokesResetHook) {
    SimpleNode node;
    node.configure(0, 0, 0);
    node.do_execute();
    EXPECT_EQ(node.GetState(), NodeState::SUCCESS);
    node.reset();
    EXPECT_EQ(node.resets(), 1);   // reset hook is invoked
}

TEST(ProcessNodeTest, NodeResultFactories) {
    auto ok = NodeResult::OK();
    EXPECT_TRUE(ok.success);
    EXPECT_EQ(ok.error_code, 0);
    auto fail = NodeResult::Fail(3, "boom");
    EXPECT_FALSE(fail.success);
    EXPECT_EQ(fail.error_code, 3);
    EXPECT_EQ(fail.error_msg, "boom");
}

TEST(ProcessNodeTest, ConditionNodeAlwaysSucceeds) {
    ConditionNode cond("c", "cond");
    EXPECT_EQ(cond.do_execute(), 0);
    EXPECT_EQ(cond.GetState(), NodeState::SUCCESS);
}

TEST(ProcessNodeTest, SpinNodeRunsExecuteNodesUntilConditionFires) {
    auto execute = std::make_shared<SimpleNode>();
    execute->configure(0, 0, 0);
    auto cond = std::make_shared<ConditionNode>("cond", "cond");
    auto fire = std::make_shared<FireCondition>();
    SpinNode spin("spin", "spin");
    spin.add_execute_node(execute);
    spin.add_condition_node(cond);
    spin.add_condition_node(fire);
    EXPECT_EQ(spin.do_execute(), 0);
    EXPECT_EQ(spin.GetState(), NodeState::SUCCESS);
    EXPECT_EQ(execute->GetState(), NodeState::SUCCESS);
}

TEST(ProcessNodeTest, SpinNodeEmptyIsNoop) {
    SpinNode spin("spin", "spin");
    EXPECT_EQ(spin.do_execute(), 0);
}

TEST(ProcessNodeTest, SpinNodeNeverFiringHitsSpinLimit) {
    auto execute = std::make_shared<SimpleNode>();
    execute->configure(0, 0, 0);
    auto cond = std::make_shared<ConditionNode>("cond", "cond");   // returns 0 forever
    SpinNode spin("spin", "spin");
    spin.add_execute_node(execute);
    spin.add_condition_node(cond);
    EXPECT_EQ(spin.do_execute(), -1);   // kMaxSpin exceeded
    EXPECT_EQ(spin.GetState(), NodeState::FAILED);
}
