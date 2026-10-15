/**
 * @file recipe_test.cpp
 * @brief Unit tests for the Recipe component: RecipeManager (transactional
 *        slot / version semantics, persistence) and SessionGuard (RAII
 *        commit / rollback).
 */
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "Recipe/RecipeManager.h"
#include "Recipe/SessionGuard.h"
#include "Event/events.h"

using namespace wolif::recipe;
using namespace wolif::event;

namespace {

int uniqueDirCounter = 0;

class RecipeTest : public ::testing::Test {
protected:
    void SetUp() override {
        dir_ = std::filesystem::temp_directory_path() /
               ("cc_recipe_" + std::to_string(++uniqueDirCounter));
        std::filesystem::create_directories(dir_);
        file_ = (dir_ / "tool.json").string();
        nlohmann::json j;
        j["Tool"]["grind"] = std::vector<int>(30, 1);
        j["Tool"]["cut"]   = std::vector<int>(30, 1);
        std::ofstream out(file_);
        out << j.dump();
    }
    void TearDown() override {
        std::error_code ec;
        std::filesystem::remove_all(dir_, ec);
    }
    std::filesystem::path dir_;
    std::string file_;
};

}  // namespace

// ================= Load / save =================

TEST_F(RecipeTest, LoadParsesRacksFromFile) {
    RecipeManager mgr;
    ASSERT_EQ(mgr.Load(file_), 0);
    EXPECT_EQ(mgr.Slots(ToolType::Grind).size(), 30u);
    EXPECT_EQ(mgr.Slots(ToolType::Cut).size(), 30u);
    EXPECT_EQ(mgr.Version(), 0u);
}

TEST_F(RecipeTest, LoadMissingFileFails) {
    RecipeManager mgr;
    EXPECT_NE(mgr.Load((dir_ / "missing.json").string()), 0);
}

TEST_F(RecipeTest, SavePersistsSnapshotToFile) {
    RecipeManager mgr;
    ASSERT_EQ(mgr.Load(file_), 0);
    mgr.Clear(ToolType::Cut, 1);
    ASSERT_EQ(mgr.Save(), 0);
    // Reload a fresh manager from the same file and verify persistence.
    RecipeManager mgr2;
    ASSERT_EQ(mgr2.Load(file_), 0);
    EXPECT_EQ(mgr2.Slots(ToolType::Cut)[0], 0);
}

// ================= Slot operations =================

TEST_F(RecipeTest, TakeSlotConsumesFirstNonZeroSlot) {
    RecipeManager mgr;
    ASSERT_EQ(mgr.Load(file_), 0);
    mgr.Clear(ToolType::Cut, 1);
    mgr.Clear(ToolType::Cut, 2);
    uint16_t pos = mgr.TakeSlot(ToolType::Cut);
    EXPECT_EQ(pos, 3);
    const auto& slots = mgr.Slots(ToolType::Cut);
    EXPECT_EQ(slots[0], 0);
    EXPECT_EQ(slots[1], 0);
    EXPECT_EQ(slots[2], 0);
}

TEST_F(RecipeTest, TakeSlotReturnsZeroWhenEmpty) {
    RecipeManager mgr;
    ASSERT_EQ(mgr.Load(file_), 0);
    mgr.Clear(ToolType::Grind, 0);
    EXPECT_EQ(mgr.TakeSlot(ToolType::Grind), 0);
}

TEST_F(RecipeTest, ReplenishFillsSingleSlot) {
    RecipeManager mgr;
    ASSERT_EQ(mgr.Load(file_), 0);
    mgr.Clear(ToolType::Cut, 0);
    mgr.Replenish(ToolType::Cut, 5);
    const auto& slots = mgr.Slots(ToolType::Cut);
    for (int i = 0; i < 30; ++i) EXPECT_EQ(slots[i], (i == 4) ? 1 : 0);
}

TEST_F(RecipeTest, ReplenishAllFillsEverySlot) {
    RecipeManager mgr;
    ASSERT_EQ(mgr.Load(file_), 0);
    mgr.Clear(ToolType::Grind, 0);
    mgr.Replenish(ToolType::Grind, 0);
    for (int v : mgr.Slots(ToolType::Grind)) EXPECT_EQ(v, 1);
}

TEST_F(RecipeTest, OutOfRangePosIsIgnored) {
    RecipeManager mgr;
    ASSERT_EQ(mgr.Load(file_), 0);
    mgr.Clear(ToolType::Cut, 0);
    mgr.Replenish(ToolType::Cut, 31);   // > size -> ignored
    for (int v : mgr.Slots(ToolType::Cut)) EXPECT_EQ(v, 0);
}

// ================= Transaction semantics =================

TEST_F(RecipeTest, TransactionCommitBumpsVersion) {
    RecipeManager mgr;
    ASSERT_EQ(mgr.Load(file_), 0);
    Transaction* tx = mgr.Begin();
    ASSERT_TRUE(tx);
    mgr.Edit(tx).racks_[ToolType::Cut].slots[0] = 0;
    ASSERT_TRUE(mgr.Commit(tx));
    delete tx;
    EXPECT_EQ(mgr.Version(), 1u);
    EXPECT_EQ(mgr.Slots(ToolType::Cut)[0], 0);
}

TEST_F(RecipeTest, TransactionRollbackDiscardsChanges) {
    RecipeManager mgr;
    ASSERT_EQ(mgr.Load(file_), 0);
    Transaction* tx = mgr.Begin();
    mgr.Edit(tx).racks_[ToolType::Grind].slots[0] = 0;
    mgr.Rollback(tx);
    delete tx;
    EXPECT_EQ(mgr.Version(), 0u);
    EXPECT_EQ(mgr.Slots(ToolType::Grind)[0], 1);
}

TEST_F(RecipeTest, NoOpCommitKeepsVersion) {
    RecipeManager mgr;
    ASSERT_EQ(mgr.Load(file_), 0);
    Transaction* tx = mgr.Begin();
    ASSERT_TRUE(mgr.Commit(tx));   // work == base -> no version bump
    delete tx;
    EXPECT_EQ(mgr.Version(), 0u);
}

TEST_F(RecipeTest, EditAfterCommitThrows) {
    RecipeManager mgr;
    ASSERT_EQ(mgr.Load(file_), 0);
    Transaction* tx = mgr.Begin();
    mgr.Commit(tx);
    EXPECT_THROW(mgr.Edit(tx), std::runtime_error);
    delete tx;
}

TEST_F(RecipeTest, RestoreReplacesSnapshot) {
    RecipeManager mgr;
    ASSERT_EQ(mgr.Load(file_), 0);
    auto snap = mgr.GetSnapshot();
    ASSERT_TRUE(snap);
    auto modified = std::make_shared<State>(*snap);
    for (auto& v : modified->racks_[ToolType::Cut].slots) v = 0;
    ASSERT_TRUE(mgr.Restore(modified));
    EXPECT_EQ(mgr.Version(), snap->version);   // restore does not bump version
    for (int v : mgr.Slots(ToolType::Cut)) EXPECT_EQ(v, 0);
}

TEST_F(RecipeTest, RestoreNullSnapshotFails) {
    RecipeManager mgr;
    ASSERT_EQ(mgr.Load(file_), 0);
    EXPECT_FALSE(mgr.Restore(nullptr));
}

// ================= Event subscription (Open) =================

TEST_F(RecipeTest, ToolChangeEventCommitsNewPosition) {
    RecipeManager mgr;
    ASSERT_EQ(mgr.Load(file_), 0);
    // Open() also tries Load("./config/tool.json") which fails in the test
    // environment; the failure leaves the already-loaded state untouched but
    // the tool-change subscription is still installed.
    mgr.Open();
    ToolChangeEvent ev;
    ev.tool_pos = 7;
    ev.success = true;
    EventBus::instance().publish(ToolChangeEvent::kTopic, ev);
    EXPECT_EQ(mgr.Version(), 1u);
    EXPECT_EQ(mgr.Slots(ToolType::Cut)[0], 7);
    mgr.Close();
}

// ================= SessionGuard =================

TEST_F(RecipeTest, SessionGuardCommitPersistsChange) {
    RecipeManager mgr;
    ASSERT_EQ(mgr.Load(file_), 0);
    {
        SessionGuard guard(&mgr);
        mgr.Edit(guard.tx()).racks_[ToolType::Cut].slots[0] = 0;
        EXPECT_TRUE(guard.commit());
    }
    EXPECT_EQ(mgr.Version(), 1u);
    EXPECT_EQ(mgr.Slots(ToolType::Cut)[0], 0);
}

TEST_F(RecipeTest, SessionGuardRollsBackOnDestruction) {
    RecipeManager mgr;
    ASSERT_EQ(mgr.Load(file_), 0);
    {
        SessionGuard guard(&mgr);
        mgr.Edit(guard.tx()).racks_[ToolType::Grind].slots[0] = 0;
        // no commit -> destructor rolls back
    }
    EXPECT_EQ(mgr.Version(), 0u);
    EXPECT_EQ(mgr.Slots(ToolType::Grind)[0], 1);
}
