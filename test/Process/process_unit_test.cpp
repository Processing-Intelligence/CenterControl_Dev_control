/**
 * @file process_unit_test.cpp
 * @brief Unit tests for the base ProcessUnit: run / abort / reset state
 *        machine, state event publishing and dependency availability gating.
 */
#include <atomic>
#include <chrono>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include "Process/process_unit.h"
#include "Process/process_node.h"
#include "Event/event_bus.h"
#include "Event/events.h"
#include "Scheduler/device_loader.h"

using namespace wolif::process;
using namespace wolif::event;
using namespace wolif::scheduler;

namespace {

class SimpleNode : public ProcessNode {
public:
    explicit SimpleNode(int ret = 0, int sleep_ms = 0)
        : ProcessNode("sn", "simple"), ret_(ret), sleep_ms_(sleep_ms) {}
    int pre_execute() override { return 0; }
    int post_execute() override { return 0; }
    void reset() override { ++resets_; }
    int resets() const { return resets_; }
private:
    int execute() override {
        if (sleep_ms_ > 0)
            std::this_thread::sleep_for(std::chrono::milliseconds(sleep_ms_));
        return ret_;
    }
    int ret_;
    int sleep_ms_;
    int resets_ = 0;
};

// A unit whose deps are gated by DeviceLoader.
class GatedUnit : public ProcessUnit {
public:
    GatedUnit() : ProcessUnit("88", "gated") {
        AddNode(std::make_shared<SimpleNode>());
    }
    std::vector<std::string> getDeps() const override { return {"ut.gate.method"}; }
};

}  // namespace

TEST(ProcessUnitTest, RunPublishesStateEvents) {
    EventBus::instance();   // sync dispatch (dispatcher not started)
    std::vector<int32_t> states;
    auto h = EventBus::instance().subscribe<ProcessStateEvent>(
        "process.9.state",
        [&](const ProcessStateEvent& ev) { states.push_back(ev.state); });
    auto unit = std::make_shared<ProcessUnit>("9", "fake");
    unit->AddNode(std::make_shared<SimpleNode>());
    unit->AddNode(std::make_shared<SimpleNode>());
    auto result = unit->Run();
    EXPECT_TRUE(result.success);
    EXPECT_EQ(unit->GetState(), UnitState::SUCCESS);
    EXPECT_EQ(unit->GetCurrentNodeIndex(), 1u);   // 0-based index of last node
    EXPECT_EQ(unit->GetTotalNodes(), 2u);
    // RUNNING(1) then SUCCESS(2)
    ASSERT_EQ(states.size(), 2u);
    EXPECT_EQ(states[0], 1);
    EXPECT_EQ(states[1], 2);
    h.disconnect();
}

TEST(ProcessUnitTest, NodeFailureStopsUnit) {
    auto unit = std::make_shared<ProcessUnit>("9", "fake");
    unit->AddNode(std::make_shared<SimpleNode>(0));
    unit->AddNode(std::make_shared<SimpleNode>(3));
    unit->AddNode(std::make_shared<SimpleNode>(0));   // must never run
    auto result = unit->Run();
    EXPECT_FALSE(result.success);
    EXPECT_EQ(result.error_code, 3);
    EXPECT_EQ(unit->GetState(), UnitState::FAILED);
    EXPECT_EQ(unit->GetCurrentNodeIndex(), 1u);
    EXPECT_EQ(unit->GetAllNodes()[2]->GetState(), NodeState::IDLE);
}

TEST(ProcessUnitTest, AbortStopsAtNextNodeBoundary) {
    auto unit = std::make_shared<ProcessUnit>("9", "fake");
    unit->AddNode(std::make_shared<SimpleNode>(0, 400));
    unit->AddNode(std::make_shared<SimpleNode>(0));   // must never run
    std::thread t([&] { unit->Run(); });
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    unit->Abort();
    t.join();
    EXPECT_EQ(unit->GetState(), UnitState::ABORTED);
    EXPECT_EQ(unit->GetAllNodes()[1]->GetState(), NodeState::IDLE);
}

TEST(ProcessUnitTest, ResetReturnsToIdleAndResetsNodes) {
    auto unit = std::make_shared<ProcessUnit>("9", "fake");
    auto node = std::make_shared<SimpleNode>(3);
    unit->AddNode(node);
    unit->Run();   // fails
    EXPECT_EQ(unit->GetState(), UnitState::FAILED);
    unit->Reset();
    EXPECT_EQ(unit->GetState(), UnitState::IDLE);
    EXPECT_EQ(unit->GetCurrentNodeIndex(), 0u);
    EXPECT_EQ(node->resets(), 1);
}

TEST(ProcessUnitTest, UnavailableDepsBlockRun) {
    auto& loader = DeviceLoader::instance();
    loader.registerDeps({"gated", {"ut.gate.method"}});   // available = false
    GatedUnit unit;
    auto result = unit.Run();
    EXPECT_FALSE(result.success);
    EXPECT_EQ(result.error_code, -1);
    EXPECT_EQ(unit.GetState(), UnitState::FAILED);
}

TEST(ProcessUnitTest, AvailableDepsAllowRun) {
    auto& loader = DeviceLoader::instance();
    loader.loadAll();   // marks all registered deps available
    GatedUnit unit;
    auto result = unit.Run();
    EXPECT_TRUE(result.success);
    EXPECT_EQ(unit.GetState(), UnitState::SUCCESS);
}
