/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

// RecipeManager 单元测试：事务、快照、持久化、并发乐观锁
#include "Recipe/RecipeManager.h"
#include <gtest/gtest.h>
#include <fstream>
#include <iostream>
#include <memory>
#include <cstdio>
#include <cstdlib>
#include <sys/stat.h>

using wolif::recipe::RecipeManager;
using wolif::recipe::ToolType;
using wolif::recipe::Transaction;

namespace {

// 生成一个临时目录（POSIX mkdtemp）
std::string MakeTempDir() {
    std::string tmpl = "/tmp/recipe_ut_XXXXXX";
    char* p = mkdtemp(&tmpl[0]);
    if (!p) throw std::runtime_error("mkdtemp failed");
    return std::string(p);
}

// 写入一个含 30 个刀位的 tool.json（grind/cut 各 30 个，值均为 fill）
void WriteToolJson(const std::string& path, int fill = 1) {
    std::ofstream o(path);
    ASSERT_TRUE(o.is_open()) << "cannot open " << path;
    o << "{\"Tool\":{\"grind\":[";
    for (int i = 0; i < 30; ++i) o << (i ? "," : "") << fill;
    o << "],\"cut\":[";
    for (int i = 0; i < 30; ++i) o << (i ? "," : "") << fill;
    o << "]}}\n";
    o.close();
}

// 便捷：开事务、改一个槽位、提交
bool CommitModify(RecipeManager& rm, ToolType t, int idx, int val) {
    std::unique_ptr<Transaction> tx(rm.Begin());
    if (!tx) return false;
    rm.Edit(tx.get()).racks_.at(t).slots[idx] = val;
    return rm.Commit(tx.get());
}

} // namespace

// 1. 加载 + 读取刀位
TEST(RecipeManagerTest, LoadAndSlots) {
    RecipeManager rm;
    auto dir = MakeTempDir();
    auto file = dir + "/tool.json";
    WriteToolJson(file, 1);

    EXPECT_EQ(rm.Load(file), 0);
    EXPECT_EQ(rm.Slots(ToolType::Grind).size(), 30u);
    EXPECT_EQ(rm.Slots(ToolType::Cut).size(), 30u);
    EXPECT_EQ(rm.Slots(ToolType::Grind)[0], 1);
    EXPECT_EQ(rm.Slots(ToolType::Cut)[29], 1);
    EXPECT_EQ(rm.Version(), 0u);
    std::remove(file.c_str());
    rmdir(dir.c_str());
}

// 2. 事务提交：状态更新 + 版本递增
TEST(RecipeManagerTest, CommitUpdatesStateAndVersion) {
    RecipeManager rm;
    auto dir = MakeTempDir();
    auto file = dir + "/tool.json";
    WriteToolJson(file, 1);
    rm.Load(file);

    EXPECT_TRUE(CommitModify(rm, ToolType::Grind, 0, 0));
    EXPECT_EQ(rm.Version(), 1u);
    EXPECT_EQ(rm.Slots(ToolType::Grind)[0], 0);
    EXPECT_EQ(rm.Slots(ToolType::Grind)[1], 1);   // 其余槽位不受影响

    EXPECT_TRUE(CommitModify(rm, ToolType::Cut, 5, 0));
    EXPECT_EQ(rm.Version(), 2u);
    EXPECT_EQ(rm.Slots(ToolType::Cut)[5], 0);

    std::remove(file.c_str());
    rmdir(dir.c_str());
}

// 3. 无变更提交：提前返回，版本不变
TEST(RecipeManagerTest, CommitNoChangeEarlyReturn) {
    RecipeManager rm;
    auto dir = MakeTempDir();
    auto file = dir + "/tool.json";
    WriteToolJson(file, 1);
    rm.Load(file);

    std::unique_ptr<Transaction> tx(rm.Begin());
    EXPECT_TRUE(rm.Commit(tx.get()));            // 没改任何东西
    EXPECT_EQ(rm.Version(), 0u);
    EXPECT_EQ(rm.Slots(ToolType::Grind)[0], 1);

    std::remove(file.c_str());
    rmdir(dir.c_str());
}

// 4. 回滚：状态与版本都不变
TEST(RecipeManagerTest, RollbackKeepsState) {
    RecipeManager rm;
    auto dir = MakeTempDir();
    auto file = dir + "/tool.json";
    WriteToolJson(file, 1);
    rm.Load(file);

    std::unique_ptr<Transaction> tx(rm.Begin());
    rm.Edit(tx.get()).racks_.at(ToolType::Grind).slots[0] = 0;
    rm.Rollback(tx.get());

    EXPECT_EQ(rm.Version(), 0u);
    EXPECT_EQ(rm.Slots(ToolType::Grind)[0], 1);  // 修改被丢弃

    std::remove(file.c_str());
    rmdir(dir.c_str());
}

// 5. 便捷 API：取刀位 / 补刀 / 清刀
TEST(RecipeManagerTest, TakeSlotReplenishClear) {
    RecipeManager rm;
    auto dir = MakeTempDir();
    auto file = dir + "/tool.json";
    WriteToolJson(file, 1);
    rm.Load(file);

    EXPECT_EQ(rm.TakeSlot(ToolType::Grind), 1u);   // 取 1 号位
    EXPECT_EQ(rm.Slots(ToolType::Grind)[0], 0);
    EXPECT_EQ(rm.TakeSlot(ToolType::Grind), 2u);   // 再取 2 号位
    EXPECT_EQ(rm.Slots(ToolType::Grind)[1], 0);

    rm.Replenish(ToolType::Grind, 1);              // 补 1 号位
    EXPECT_EQ(rm.Slots(ToolType::Grind)[0], 1);
    rm.Clear(ToolType::Grind, 1);                  // 清 1 号位
    EXPECT_EQ(rm.Slots(ToolType::Grind)[0], 0);

    rm.Clear(ToolType::Grind, 0);                  // 全清
    EXPECT_EQ(rm.TakeSlot(ToolType::Grind), 0u);   // 无刀可取
    rm.Replenish(ToolType::Grind, 0);              // 全补
    EXPECT_EQ(rm.TakeSlot(ToolType::Grind), 1u);

    std::remove(file.c_str());
    rmdir(dir.c_str());
}

// 6. 提交即持久化：重新 Load 后内容一致
TEST(RecipeManagerTest, CommitPersistsToDisk) {
    RecipeManager rm;
    auto dir = MakeTempDir();
    auto file = dir + "/tool.json";
    WriteToolJson(file, 1);
    rm.Load(file);

    ASSERT_TRUE(CommitModify(rm, ToolType::Grind, 0, 0));
    ASSERT_TRUE(CommitModify(rm, ToolType::Cut, 3, 0));

    RecipeManager rm2;                             // 模拟重启后重新加载
    EXPECT_EQ(rm2.Load(file), 0);
    EXPECT_EQ(rm2.Slots(ToolType::Grind)[0], 0);
    EXPECT_EQ(rm2.Slots(ToolType::Cut)[3], 0);
    EXPECT_EQ(rm2.Slots(ToolType::Grind)[1], 1);

    std::remove(file.c_str());
    rmdir(dir.c_str());
}

// 7. 落盘失败：内存保持旧版本，可安全重试（Commit 新语义核心）
TEST(RecipeManagerTest, PersistFailureLeavesMemoryUnchanged) {
    RecipeManager rm;
    auto dir = MakeTempDir();
    auto file = dir + "/tool.json";
    WriteToolJson(file, 1);
    rm.Load(file);

    // 把目录改成只读，令 .tmp 无法创建 → Save 失败
    ASSERT_EQ(chmod(dir.c_str(), 0500), 0);
    uint64_t ver_before = rm.Version();
    int v_before = rm.Slots(ToolType::Grind)[0];

    std::unique_ptr<Transaction> tx(rm.Begin());
    rm.Edit(tx.get()).racks_.at(ToolType::Grind).slots[0] = 0;
    EXPECT_FALSE(rm.Commit(tx.get()));             // 提交失败
    EXPECT_EQ(rm.Version(), ver_before);           // 版本没动
    EXPECT_EQ(rm.Slots(ToolType::Grind)[0], v_before);  // 内存没动

    // 恢复可写后重试成功
    ASSERT_EQ(chmod(dir.c_str(), 0700), 0);
    EXPECT_TRUE(CommitModify(rm, ToolType::Grind, 0, 0));
    EXPECT_EQ(rm.Slots(ToolType::Grind)[0], 0);

    std::remove(file.c_str());
    rmdir(dir.c_str());
}

// 8. 并发提交：后提交者被乐观锁拒绝（防丢失更新）
TEST(RecipeManagerTest, ConcurrentCommitSecondRejected) {
    RecipeManager rm;
    auto dir = MakeTempDir();
    auto file = dir + "/tool.json";
    WriteToolJson(file, 1);
    rm.Load(file);

    // 事务1、事务2 基于同一 base 各自修改
    std::unique_ptr<Transaction> t1(rm.Begin());
    rm.Edit(t1.get()).racks_.at(ToolType::Grind).slots[0] = 0;
    std::unique_ptr<Transaction> t2(rm.Begin());    // base == 提交前的 current_
    rm.Edit(t2.get()).racks_.at(ToolType::Grind).slots[1] = 0;

    EXPECT_TRUE(rm.Commit(t1.get()));              // 第一个提交成功
    EXPECT_FALSE(rm.Commit(t2.get()));             // 第二个 base 过期 → 拒绝
    EXPECT_EQ(rm.Version(), 1u);                   // 只提交了一次
    EXPECT_EQ(rm.Slots(ToolType::Grind)[0], 0);    // t1 生效
    EXPECT_EQ(rm.Slots(ToolType::Grind)[1], 1);    // t2 未生效（不丢失 t1 的更新）

    std::remove(file.c_str());
    rmdir(dir.c_str());
}

// 9. 快照恢复（回溯）
TEST(RecipeManagerTest, RestoreSnapshot) {
    RecipeManager rm;
    auto dir = MakeTempDir();
    auto file = dir + "/tool.json";
    WriteToolJson(file, 1);
    rm.Load(file);

    auto snap = rm.GetSnapshot();
    ASSERT_TRUE(CommitModify(rm, ToolType::Grind, 0, 0));
    EXPECT_EQ(rm.Slots(ToolType::Grind)[0], 0);

    EXPECT_TRUE(rm.Restore(snap));                 // 回溯到修改前
    EXPECT_EQ(rm.Slots(ToolType::Grind)[0], 1);
    EXPECT_EQ(rm.Version(), 0u);

    std::remove(file.c_str());
    rmdir(dir.c_str());
}

// 10. 提交后 Edit 抛异常（事务已结束保护）
TEST(RecipeManagerTest, EditAfterCommitThrows) {
    RecipeManager rm;
    auto dir = MakeTempDir();
    auto file = dir + "/tool.json";
    WriteToolJson(file, 1);
    rm.Load(file);

    std::unique_ptr<Transaction> tx(rm.Begin());
    rm.Edit(tx.get()).racks_.at(ToolType::Grind).slots[0] = 0;
    ASSERT_TRUE(rm.Commit(tx.get()));
    EXPECT_THROW(rm.Edit(tx.get()), std::runtime_error);

    std::remove(file.c_str());
    rmdir(dir.c_str());
}

// 11. 空快照落盘防御
TEST(RecipeManagerTest, SaveNullSnapshotReturnsError) {
    RecipeManager rm;
    auto dir = MakeTempDir();
    auto file = dir + "/tool.json";
    WriteToolJson(file, 1);
    rm.Load(file);                                  // filename_ 非空才能走到快照校验

    EXPECT_EQ(rm.Save(wolif::recipe::Snapshot()), -2);

    std::remove(file.c_str());
    rmdir(dir.c_str());
}
