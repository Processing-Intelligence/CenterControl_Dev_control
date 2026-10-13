/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

#include <gtest/gtest.h>

#include "process_node.h"
#include "process_unit.h"
#include "process_unit_factory.h"

#include <string>

using namespace wolif::process;

class MockNode: public ProcessNode{
public:
    int pre_ret = 0, exec_ret = 0, post_ret = 0;
    int pre_calls = 0, exec_calls = 0, post_calls = 0, reset_calls = 0;

    MockNode(std::string id = "mock", std::string name = "mock")
        : ProcessNode (std::move(id), std::move(name)) {}
    
    int pre_execute() override {
        ++pre_calls;
        return pre_ret;
    }
    int execute() override{
        ++exec_calls;
        return exec_ret;
    }
    int post_execute() override{
        ++post_calls;
        return post_ret;
    }
    void reset() override{
        ++reset_calls;
    }
};

TEST(NodeLifecycle, NormalPathSuccess) {
    MockNode n;
    EXPECT_EQ(n.do_execute(), 0);
    EXPECT_EQ(n.GetState(), NodeState::SUCCESS);
    EXPECT_EQ(n.pre_calls, 1);
    EXPECT_EQ(n.exec_calls, 1);
    EXPECT_EQ(n.post_calls, 1);
}

TEST(NodeLifecycle, PreFailureSkipsExecAndPost){
    MockNode n;
    n.pre_ret = -10;
    EXPECT_EQ(n.do_execute(), -10);
    EXPECT_EQ(n.GetState(), NodeState::FAILED);
    EXPECT_EQ(n.exec_calls, 0);
    EXPECT_EQ(n.post_calls, 0);
    EXPECT_STREQ(n.GetLastError(), "pre_execute failed: -10");
}

TEST(NodeLifecycle, ExecFailureStillCallsPost){
    MockNode n;
    n.exec_ret = -5;
    EXPECT_EQ(n.do_execute(), -5);
    EXPECT_EQ(n.GetState(),NodeState::FAILED);
    EXPECT_EQ(n.post_calls, 1);
    EXPECT_STREQ(n.GetLastError(), "execute failed: -5");
}

TEST(NodeLifecycle, PostFailureOverwriteExecFailure){
    MockNode n;
    n.exec_ret = -5;
    n.post_ret = -3;
    EXPECT_EQ(n.do_execute(), -3);
    EXPECT_EQ(n.GetState(), NodeState::FAILED);
    EXPECT_STREQ(n.GetLastError(), "post_execute failed: -3");
}

TEST(NodeLifeCycle, TimeoutNeverSetByDoExecute) {
    MockNode n;
    n.do_execute();
    EXPECT_NE(n.GetState(), NodeState::TIMEOUT);
}

TEST(UnitSequence, AllNodeSuccess){
    ProcessUnit u("t", "t");
    auto n1 = std::make_shared<MockNode >();
    auto n2 = std::make_shared<MockNode >();
    u.AddNode(n1);
    u.AddNode(n2);

    auto r = u.Run();
    EXPECT_TRUE(r.success);
    EXPECT_EQ(u.GetState(), UnitState::SUCCESS);
    EXPECT_EQ(u.GetTotalNodes(), 2);
    EXPECT_EQ(u.GetCurrentNodeIndex() , 1);
}

TEST(UnitSequence, AbortsOnFirstFailure){
    ProcessUnit u("t", "t");
    auto n1 = std::make_shared<MockNode>();
    auto n2 = std::make_shared<MockNode>();
    auto n3 = std::make_shared<MockNode>();
    n2->exec_ret = -1;
    u.AddNode(n1);
    u.AddNode(n2);
    u.AddNode(n3);

    auto r = u.Run();
    EXPECT_FALSE(r.success);
    EXPECT_EQ(u.GetState(), UnitState::FAILED);
    EXPECT_EQ(n1->exec_calls, 1);
    EXPECT_EQ(n2->exec_calls, 1);
    EXPECT_EQ(n3->exec_calls, 0);
}

TEST(UnitSequence, ResetCallsNodeReset) {
    ProcessUnit u("t", "t");
    auto n1 = std::make_shared<MockNode>();
    auto n2 = std::make_shared<MockNode>();
    u.AddNode(n1);
    u.AddNode(n2);
    u.Run();

    u.Reset();
    EXPECT_EQ(u.GetState(), UnitState::IDLE);
    EXPECT_EQ(n1->reset_calls, 1);
    EXPECT_EQ(n2->reset_calls, 1);
}

class RegisteredUnit : public ProcessUnit {
public:
    static const char* StaticId()   { return "ut_registered"; }
    static const char* StaticName() { return "UT Registered"; }
    RegisteredUnit() : ProcessUnit(StaticId(), StaticName()) {}
};

TEST(Factory, RegisterCreateAndReverseLookup) {
    auto& f = ProcessUnitFactory::Instance();
    f.Register<RegisteredUnit>(RegisteredUnit::StaticId(), RegisteredUnit::StaticName());

    EXPECT_TRUE(f.Has("ut_registered"));
    auto u = f.Create("ut_registered");
    ASSERT_NE(u, nullptr);
    EXPECT_EQ(f.GetIdByInstance(u.get()), "ut_registered");

    EXPECT_EQ(f.Create("not_exist"), nullptr);
}

// ==================== SpinNode ====================
// 条件节点：返回值 0=条件满足(继续转)，非0=不满足(退出)
class MockCondition : public ConditionNode {
public:
    explicit MockCondition(bool satisfied) : ConditionNode("cond", "cond"), satisfied_(satisfied) {}
    int pre_execute() override { return 0; }
    int post_execute() override { return 0; }
    void reset() override {}
    int call_count_ = 0;
private:
    int execute() override {
        ++call_count_;
        return satisfied_ ? 0 : -1;
    }
    bool satisfied_;
};

class MockNode1 : public ProcessNode {
public:
    MockNode1(std::string id, int pre_ret = 0, int exec_ret = 0, int post_ret = 0)
        : ProcessNode(id, "mock"), pre_ret_(pre_ret), exec_ret_(exec_ret), post_ret_(post_ret) {}

    int pre_execute() override {
        calls_.push_back("pre:" + std::string(GetId()));
        return pre_ret_;
    }
    int post_execute() override {
        calls_.push_back("post:" + std::string(GetId()));
        return post_ret_;
    }
    void reset() override { reset_calls_++; }
    std::vector<std::string> calls_;
    int reset_calls_ = 0;
private:
    int execute() override {
        calls_.push_back("exec:" + std::string(GetId()));
        return exec_ret_;
    }
    int pre_ret_, exec_ret_, post_ret_;
};
TEST(SpinNodeTest, ConditionNeverSatisfiedReturnsMinusOneAfterMaxSpin) {
    SpinNode spin("spin", "spin");
    auto cond = std::make_shared<MockCondition>(/*satisfied=*/true);  // 永远满足 → 永远转
    spin.add_condition_node(cond);
    auto exec = std::make_shared<MockNode1>("exec", 0, 0, 0);
    spin.add_execute_node(exec);

    // kMaxSpin=1000，到上限返回 -1，不会死循环
    int ret = spin.do_execute();
    EXPECT_EQ(ret, -1);
    EXPECT_EQ(cond->call_count_, 999);
    EXPECT_EQ(static_cast<int>(exec->calls_.size()), 999 * 3);  // 每轮 pre+exec+post
}

TEST(SpinNodeTest, ConditionNotSatisfiedBreaksAndReturnsZero) {
    SpinNode spin("spin", "spin");
    auto cond = std::make_shared<MockCondition>(/*satisfied=*/false);  // 第一轮就不满足
    spin.add_condition_node(cond);
    auto exec = std::make_shared<MockNode1>("exec", 0, 0, 0);
    spin.add_execute_node(exec);

    int ret = spin.do_execute();
    EXPECT_EQ(ret, 0);
    EXPECT_EQ(exec->calls_.size(), 3u);  // 执行节点只跑了一轮
}

TEST(SpinNodeTest, ExecuteNodeFailurePropagatesImmediately) {
    SpinNode spin("spin", "spin");
    auto cond = std::make_shared<MockCondition>(true);
    spin.add_condition_node(cond);
    auto bad_exec = std::make_shared<MockNode1>("bad", 0, /*exec_ret=*/7, 0);
    spin.add_execute_node(bad_exec);

    int ret = spin.do_execute();
    EXPECT_EQ(ret, 7);
    EXPECT_EQ(bad_exec->GetState(), NodeState::FAILED);
}

TEST(SpinNodeTest, EmptyExecOrCondReturnsZeroWithoutLoop1) {
    SpinNode spin1("spin", "spin");
    EXPECT_EQ(spin1.do_execute(), 0);  // 都空 → 直接 0

    SpinNode spin2("spin", "spin");
    spin2.add_condition_node(std::make_shared<MockCondition>(true));
    EXPECT_EQ(spin2.do_execute(), 0);  // 只有条件 → 直接 0
}
