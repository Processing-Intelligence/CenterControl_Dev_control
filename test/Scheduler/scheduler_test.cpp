/**
 * @file scheduler_test.cpp
 * @brief Unit tests for the Scheduler component:
 *        Scheduler worker thread, Command implementations (RunProcess /
 *        SingleUnit / Estop / Stop), UnitRegistry, UnitProxy and
 *        SimpleRuleEngine.
 */
#include <algorithm>
#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include "Scheduler/scheduler.h"
#include "Scheduler/command.h"
#include "Scheduler/rule_engine.h"
#include "Scheduler/scheduler_context.h"
#include "Scheduler/unit_registry.h"
#include "Scheduler/unit_proxy.h"
#include "Process/process_unit.h"
#include "Process/process_node.h"
#include "Event/events.h"

using namespace wolif::scheduler;
using namespace wolif::process;
using wolif::event::EventBus;

namespace {

// Simple node: returns a fixed code, optionally sleeping.
class FakeNode : public ProcessNode {
public:
    explicit FakeNode(int ret = 0, int sleep_ms = 0)
        : ProcessNode("fake", "fake"), ret_(ret), sleep_ms_(sleep_ms) {}
    int pre_execute() override { return 0; }
    int post_execute() override { return 0; }
    void reset() override {}
private:
    int execute() override {
        if (sleep_ms_ > 0)
            std::this_thread::sleep_for(std::chrono::milliseconds(sleep_ms_));
        return ret_;
    }
    int ret_;
    int sleep_ms_;
};

// A command that appends its tag to a shared log (runs on the worker thread).
class RecordingCommand : public Command {
public:
    RecordingCommand(std::string tag, std::vector<std::string>& log, std::mutex& mtx)
        : tag_(std::move(tag)), log_(&log), mtx_(&mtx) {}
    std::string type() const override { return "recording"; }
    void execute(SchedulerContext&) override {
        std::lock_guard<std::mutex> lk(*mtx_);
        log_->push_back(tag_);
    }
private:
    std::string tag_;
    std::vector<std::string>* log_;
    std::mutex* mtx_;
};

std::shared_ptr<ProcessUnit> makeOkUnit(const std::string& id, const std::string& name) {
    auto u = std::make_shared<ProcessUnit>(id, name);
    u->AddNode(std::make_shared<FakeNode>());
    return u;
}

std::shared_ptr<ProcessUnit> makeFailUnit(const std::string& id, const std::string& name, int code) {
    auto u = std::make_shared<ProcessUnit>(id, name);
    u->AddNode(std::make_shared<FakeNode>(code));
    return u;
}

std::unique_ptr<Scheduler> makeScheduler() {
    auto units = std::make_unique<UnitRegistry>();
    auto rules = std::make_unique<SimpleRuleEngine>();
    return std::make_unique<Scheduler>(std::move(units), std::move(rules));
}

// Poll until pred() is true or the timeout elapses.
bool waitUntil(const std::function<bool()>& pred, int timeout_ms = 3000) {
    auto start = std::chrono::steady_clock::now();
    while (std::chrono::steady_clock::now() - start <
           std::chrono::milliseconds(timeout_ms)) {
        if (pred()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return pred();
}

}  // namespace

// ================= Scheduler worker thread =================

TEST(SchedulerTest, ExecutesSubmittedCommandsInOrder) {
    auto sched = makeScheduler();
    std::vector<std::string> log;
    std::mutex mtx;
    sched->start();
    sched->submit(std::make_shared<RecordingCommand>("a", log, mtx));
    sched->submit(std::make_shared<RecordingCommand>("b", log, mtx));
    sched->submit(std::make_shared<RecordingCommand>("c", log, mtx));
    waitUntil([&] { std::lock_guard<std::mutex> lk(mtx); return log.size() >= 3; });
    sched->stop();
    ASSERT_EQ(log.size(), 3u);
    EXPECT_EQ(log[0], "a");
    EXPECT_EQ(log[1], "b");
    EXPECT_EQ(log[2], "c");
}

TEST(SchedulerTest, SingleUnitCommandRunsRegisteredUnit) {
    auto sched = makeScheduler();
    auto unit = makeOkUnit("1", "grind");
    ProcessUnit* raw = unit.get();
    sched->units().registerUnit("grind", unit);
    sched->start();
    auto cmd = std::make_shared<SingleUnitCommand>();
    cmd->unit_name = "grind";
    sched->submit(cmd);
    EXPECT_TRUE(waitUntil([&] { return raw->GetState() == UnitState::SUCCESS; }));
    sched->stop();
    EXPECT_EQ(raw->GetState(), UnitState::SUCCESS);
}

TEST(SchedulerTest, IsBusyWhileUnitRuns) {
    auto sched = makeScheduler();
    auto unit = std::make_shared<ProcessUnit>("1", "slow");
    unit->AddNode(std::make_shared<FakeNode>(0, 400));
    ProcessUnit* raw = unit.get();
    sched->units().registerUnit("slow", unit);
    sched->start();
    auto cmd = std::make_shared<SingleUnitCommand>();
    cmd->unit_name = "slow";
    sched->submit(cmd);
    std::this_thread::sleep_for(std::chrono::milliseconds(80));
    EXPECT_TRUE(sched->isBusy());
    EXPECT_TRUE(waitUntil([&] { return raw->GetState() == UnitState::SUCCESS; }, 3000));
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    EXPECT_FALSE(sched->isBusy());
    sched->stop();
}

TEST(SchedulerTest, StopWithoutStartIsSafe) {
    auto sched = makeScheduler();
    sched->stop();
    SUCCEED();
}

TEST(SchedulerTest, SubmitAfterStopIsSafe) {
    auto sched = makeScheduler();
    sched->start();
    sched->stop();
    sched->submit(std::make_shared<SingleUnitCommand>());  // must not crash
    SUCCEED();
}

// ================= Commands =================

TEST(CommandTest, SingleUnitUnknownUnitIsNoop) {
    auto units = std::make_unique<UnitRegistry>();
    auto rules = std::make_unique<SimpleRuleEngine>();
    SchedulerContext ctx(*units, *rules);
    SingleUnitCommand cmd;
    cmd.unit_name = "does_not_exist";
    cmd.execute(ctx);   // no crash
    EXPECT_TRUE(ctx.currentUnit().empty());
}

TEST(CommandTest, SingleUnitFailurePublishesEstop) {
    std::atomic<int> estop{0};
    auto h = EventBus::instance().subscribe<wolif::event::EstopEvent>(
        wolif::event::topic::kEstop,
        [&](const wolif::event::EstopEvent&) { ++estop; });
    auto units = std::make_unique<UnitRegistry>();
    auto rules = std::make_unique<SimpleRuleEngine>();
    units->registerUnit("grind", makeFailUnit("1", "grind", 7));
    SchedulerContext ctx(*units, *rules);
    SingleUnitCommand cmd;
    cmd.unit_name = "grind";
    cmd.execute(ctx);
    EXPECT_EQ(estop.load(), 1);
    EXPECT_TRUE(ctx.currentUnit().empty());
    h.disconnect();
}

TEST(CommandTest, RunProcessRunsUnitsInOrderAndStopsOnFailure) {
    std::atomic<int> estop{0};
    auto h = EventBus::instance().subscribe<wolif::event::EstopEvent>(
        wolif::event::topic::kEstop,
        [&](const wolif::event::EstopEvent&) { ++estop; });
    auto units = std::make_unique<UnitRegistry>();
    auto rules = std::make_unique<SimpleRuleEngine>();
    auto good = makeOkUnit("4", "grind");
    auto bad  = makeFailUnit("5", "cut", 3);
    auto after = makeOkUnit("6", "tool change");   // must NOT run
    ProcessUnit* good_raw = good.get();
    ProcessUnit* after_raw = after.get();
    units->registerUnit("grind", good);
    units->registerUnit("cut", bad);
    units->registerUnit("tool change", after);
    SchedulerContext ctx(*units, *rules);
    RunProcessCommand cmd;
    cmd.process_list = {4, 5, 6};
    cmd.execute(ctx);
    EXPECT_EQ(good_raw->GetState(), UnitState::SUCCESS);
    EXPECT_EQ(bad->GetState(), UnitState::FAILED);
    EXPECT_EQ(after_raw->GetState(), UnitState::IDLE);   // stopped after failure
    EXPECT_GE(estop.load(), 1);
    h.disconnect();
}

TEST(CommandTest, RunProcessSkipsUnknownId) {
    auto units = std::make_unique<UnitRegistry>();
    auto rules = std::make_unique<SimpleRuleEngine>();
    units->registerUnit("tool_inspection", makeOkUnit("7", "tool_inspection"));
    SchedulerContext ctx(*units, *rules);
    RunProcessCommand cmd;
    cmd.process_list = {7, 999};   // 999 unknown -> skipped
    cmd.execute(ctx);
    SUCCEED();
}

TEST(CommandTest, EstopAbortsCurrentUnit) {
    auto units = std::make_unique<UnitRegistry>();
    auto rules = std::make_unique<SimpleRuleEngine>();
    auto slow = std::make_shared<ProcessUnit>("1", "slow");
    slow->AddNode(std::make_shared<FakeNode>(0, 400));
    units->registerUnit("slow", slow);
    SchedulerContext ctx(*units, *rules);
    ctx.setCurrentUnit("slow");
    EstopCommand estop;
    estop.source = "ut";
    estop.execute(ctx);
    EXPECT_EQ(slow->GetState(), UnitState::ABORTED);
    EXPECT_TRUE(ctx.currentUnit().empty());
}

TEST(CommandTest, EstopWithoutCurrentUnitIsSafe) {
    auto units = std::make_unique<UnitRegistry>();
    auto rules = std::make_unique<SimpleRuleEngine>();
    SchedulerContext ctx(*units, *rules);
    EstopCommand estop;
    estop.execute(ctx);   // no current unit -> no abort, no crash
    EXPECT_TRUE(ctx.currentUnit().empty());
}

TEST(CommandTest, StopAbortsCurrentUnit) {
    auto units = std::make_unique<UnitRegistry>();
    auto rules = std::make_unique<SimpleRuleEngine>();
    auto slow = std::make_shared<ProcessUnit>("1", "slow");
    slow->AddNode(std::make_shared<FakeNode>(0, 400));
    units->registerUnit("slow", slow);
    SchedulerContext ctx(*units, *rules);
    ctx.setCurrentUnit("slow");
    StopCommand stop;
    stop.execute(ctx);
    EXPECT_EQ(slow->GetState(), UnitState::ABORTED);
    EXPECT_TRUE(ctx.currentUnit().empty());
}

// ================= SimpleRuleEngine =================

TEST(RuleEngineTest, ToolInspectionSuccessTriggersToolChange) {
    SimpleRuleEngine engine;
    engine.wear_threshold = 1;
    Context ctx;
    ctx.last_event_unit = "tool_inspection";
    ctx.last_event_state = 2;   // SUCCESS
    ctx.last_event_data = 5;
    auto actions = engine.evaluate(ctx);
    ASSERT_EQ(actions.size(), 1u);
    EXPECT_EQ(actions[0].action, "run_unit");
    EXPECT_EQ(actions[0].unit, "tool_change");
}

TEST(RuleEngineTest, BelowThresholdYieldsNoAction) {
    SimpleRuleEngine engine;
    engine.wear_threshold = 10;
    Context ctx;
    ctx.last_event_unit = "tool_inspection";
    ctx.last_event_state = 2;
    ctx.last_event_data = 3;
    EXPECT_TRUE(engine.evaluate(ctx).empty());
}

TEST(RuleEngineTest, NonInspectionEventYieldsNoAction) {
    SimpleRuleEngine engine;
    Context ctx;
    ctx.last_event_unit = "grind";
    ctx.last_event_state = 2;
    ctx.last_event_data = 99;
    EXPECT_TRUE(engine.evaluate(ctx).empty());
}

TEST(RuleEngineTest, FailedInspectionYieldsNoAction) {
    SimpleRuleEngine engine;
    Context ctx;
    ctx.last_event_unit = "tool_inspection";
    ctx.last_event_state = 3;   // FAILED
    ctx.last_event_data = 99;
    EXPECT_TRUE(engine.evaluate(ctx).empty());
}

TEST(RuleEngineTest, LoadRulesAlwaysSucceeds) {
    SimpleRuleEngine engine;
    EXPECT_TRUE(engine.loadRules("does/not/matter.json"));
}

// ================= UnitRegistry =================

TEST(UnitRegistryTest, RegisterFindAndList) {
    UnitRegistry reg;
    auto a = makeOkUnit("1", "alpha");
    auto b = makeOkUnit("2", "beta");
    reg.registerUnit("alpha", a);
    reg.registerUnit("beta", b);
    EXPECT_EQ(reg.find("alpha"), a.get());
    EXPECT_EQ(reg.find("beta"), b.get());
    EXPECT_EQ(reg.find("nope"), nullptr);
    auto names = reg.listNames();
    ASSERT_EQ(names.size(), 2u);
    EXPECT_NE(std::find(names.begin(), names.end(), "alpha"), names.end());
    EXPECT_NE(std::find(names.begin(), names.end(), "beta"), names.end());
}

TEST(UnitRegistryTest, OverwriteReplacesUnit) {
    UnitRegistry reg;
    auto a = makeOkUnit("1", "alpha");
    auto b = makeOkUnit("1", "alpha");
    ProcessUnit* b_raw = b.get();
    reg.registerUnit("alpha", a);
    reg.registerUnit("alpha", b);
    EXPECT_EQ(reg.find("alpha"), b_raw);
    EXPECT_EQ(reg.listNames().size(), 1u);
}

// ================= UnitProxy =================

TEST(UnitProxyTest, RunCachesSuccessState) {
    auto unit = makeOkUnit("1", "alpha");
    UnitProxy proxy(unit.get());
    EXPECT_EQ(proxy.state(), UnitState::IDLE);
    auto result = proxy.run();
    EXPECT_TRUE(result.success);
    EXPECT_EQ(proxy.state(), UnitState::SUCCESS);
    EXPECT_EQ(proxy.name(), "alpha");
    proxy.refreshState();
    EXPECT_EQ(proxy.state(), UnitState::SUCCESS);
}

TEST(UnitProxyTest, RunCachesFailureState) {
    auto unit = makeFailUnit("1", "alpha", 5);
    UnitProxy proxy(unit.get());
    auto result = proxy.run();
    EXPECT_FALSE(result.success);
    EXPECT_EQ(result.error_code, 5);
    EXPECT_EQ(proxy.state(), UnitState::FAILED);
}

TEST(UnitProxyTest, NullUnitIsHandled) {
    UnitProxy proxy(nullptr);
    EXPECT_EQ(proxy.name(), "");
    auto result = proxy.run();
    EXPECT_FALSE(result.success);
    EXPECT_EQ(result.error_code, -1);
    proxy.abort();   // must not crash
    SUCCEED();
}

TEST(UnitProxyTest, AbortSetsUnitAborted) {
    auto unit = std::make_shared<ProcessUnit>("1", "slow");
    unit->AddNode(std::make_shared<FakeNode>(0, 400));
    UnitProxy proxy(unit.get());
    proxy.abort();
    EXPECT_EQ(unit->GetState(), UnitState::ABORTED);
}
