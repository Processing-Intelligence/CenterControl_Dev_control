/**
 * @file tool_magazine_test.cpp
 * @brief Unit tests for the ToolMagazine component: init / slot consumption
 *        / replenish / clear semantics against a real temp JSON file.
 */
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "ToolMagazine.h"

using namespace Tool;

namespace {

int uniqueDirCounter = 0;

class ToolMagazineTest : public ::testing::Test {
protected:
    void SetUp() override {
        dir_ = std::filesystem::temp_directory_path() /
               ("cc_tool_" + std::to_string(++uniqueDirCounter));
        std::filesystem::create_directories(dir_);
        file_ = (dir_ / "tool.json").string();
        writeDefault();
    }
    void TearDown() override {
        std::error_code ec;
        std::filesystem::remove_all(dir_, ec);
    }
    void writeDefault() {
        nlohmann::json j;
        std::vector<int> grind(30, 1), cut(30, 1);
        j["Tool"]["grind"] = grind;
        j["Tool"]["cut"]   = cut;
        std::ofstream out(file_);
        out << j.dump();
    }
    nlohmann::json readFile() {
        nlohmann::json j;
        std::ifstream in(file_);
        in >> j;
        return j;
    }
    std::filesystem::path dir_;
    std::string file_;
};

}  // namespace

TEST_F(ToolMagazineTest, InitLoadsArrays) {
    ToolMagazine mag;
    ASSERT_EQ(mag.InitToolMagazine(file_), 0);
    EXPECT_EQ(mag.GetGrindTools().size(), 30u);
    EXPECT_EQ(mag.GetCutTools().size(), 30u);
    EXPECT_EQ(mag.GetGrindTools()[0], 1);
}

TEST_F(ToolMagazineTest, InitMissingFileFails) {
    ToolMagazine mag;
    EXPECT_NE(mag.InitToolMagazine((dir_ / "missing.json").string()), 0);
}

TEST_F(ToolMagazineTest, GetCutToolPosConsumesFirstSlot) {
    ToolMagazine mag;
    ASSERT_EQ(mag.InitToolMagazine(file_), 0);
    EXPECT_EQ(mag.GetCutToolPos(), 1);
    EXPECT_EQ(mag.GetCutToolPos(), 2);
    auto j = readFile();
    EXPECT_EQ(j["Tool"]["cut"][0], 0);   // both consumed and persisted
    EXPECT_EQ(j["Tool"]["cut"][1], 0);
}

TEST_F(ToolMagazineTest, GetGrindToolPosReturnsOffsetPosition) {
    ToolMagazine mag;
    ASSERT_EQ(mag.InitToolMagazine(file_), 0);
    // Grind slots live in the 31..60 range: first slot -> 1 + 30.
    EXPECT_EQ(mag.GetGrindToolPos(), 31);
    auto j = readFile();
    EXPECT_EQ(j["Tool"]["grind"][0], 0);
}

TEST_F(ToolMagazineTest, GetToolPosDispatchesByType) {
    ToolMagazine mag;
    ASSERT_EQ(mag.InitToolMagazine(file_), 0);
    EXPECT_EQ(mag.GetToolPos(1), 1);    // type 1 -> cut
    EXPECT_EQ(mag.GetToolPos(0), 31);   // otherwise -> grind
}

TEST_F(ToolMagazineTest, ReplenishAndClearSingleSlot) {
    ToolMagazine mag;
    ASSERT_EQ(mag.InitToolMagazine(file_), 0);
    mag.ClearCutTool(3);
    EXPECT_EQ(readFile()["Tool"]["cut"][2], 0);
    mag.ReplenishCutTool(3);
    EXPECT_EQ(readFile()["Tool"]["cut"][2], 1);
}

TEST_F(ToolMagazineTest, ReplenishAndClearAll) {
    ToolMagazine mag;
    ASSERT_EQ(mag.InitToolMagazine(file_), 0);
    mag.ClearCutTool(0);
    for (int v : readFile()["Tool"]["cut"]) EXPECT_EQ(v, 0);
    mag.ReplenishCutTool(0);
    for (int v : readFile()["Tool"]["cut"]) EXPECT_EQ(v, 1);
}

TEST_F(ToolMagazineTest, OutOfRangePosIgnored) {
    ToolMagazine mag;
    ASSERT_EQ(mag.InitToolMagazine(file_), 0);
    mag.ReplenishGrindTool(31);   // > 30 -> ignored
    EXPECT_EQ(readFile()["Tool"]["grind"].size(), 30u);
}

TEST_F(ToolMagazineTest, ReplenishToolMapsUnifiedRange) {
    ToolMagazine mag;
    ASSERT_EQ(mag.InitToolMagazine(file_), 0);
    mag.ClearTool(30);            // cut slot 30
    mag.ClearTool(31);            // grind slot 1
    EXPECT_EQ(readFile()["Tool"]["cut"][29], 0);
    EXPECT_EQ(readFile()["Tool"]["grind"][0], 0);
    mag.ReplenishTool(30);
    mag.ReplenishTool(31);
    EXPECT_EQ(readFile()["Tool"]["cut"][29], 1);
    EXPECT_EQ(readFile()["Tool"]["grind"][0], 1);
}

TEST_F(ToolMagazineTest, ClearAllSlotsThenGetReturnsZero) {
    ToolMagazine mag;
    ASSERT_EQ(mag.InitToolMagazine(file_), 0);
    mag.ClearCutTool(0);
    EXPECT_EQ(mag.GetCutToolPos(), 0);
}
