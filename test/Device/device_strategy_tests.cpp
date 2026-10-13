/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

// ============================================================
// 设备抽象层 + 元名注册 UT（Stub 版，不依赖 snap7/相机 SDK）
// 覆盖：
//   - MethodRegistry   注册/查询/签名拦截/注销/前缀清理/clear
//   - PointTableStrategy 点表自动注册（驼峰→小写）/ 按域注销
//   - SemanticStrategy 语义清单注册 / 注销
//   - DeviceManager 单例 / InitAll / Domains / OnDeviceLost 自动注销 / Shutdown
// 编译：find_package(GTest) 老方案
// ============================================================
#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "Device/device_strategy.h"
#include "Device/device_manager.h"

using wolif::device_abstraction::Access;
using wolif::device_abstraction::DataType;
using wolif::device_abstraction::DataPoint;
using wolif::device::IDeviceExt;
using wolif::device::IMethodProvider;
using wolif::device::MethodEntry;
using wolif::device::PointTableStrategy;
using wolif::device::SemanticStrategy;
using wolif::device::DeviceManager;
using wolif::meta::MethodRegistry;

// ============ Stub 点表设备（模拟 PLC） ============
class StubPointDevice : public IDeviceExt {
public:
    StubPointDevice() { AddStrategy(std::make_shared<PointTableStrategy>("plc")); }
    bool Open() override { return true; }
    void Close() override {}

    const std::vector<DataPoint>& DataPoints() const override {
        static const std::vector<DataPoint> table = {
            {"Function_state", Access::READ,  1, 0, 1, DataType::U8, "功能状态"},
            {"Aubo_state",     Access::READ,  1, 1, 1, DataType::U8, "Aubo状态"},
            {"Function",       Access::WRITE, 2, 0, 1, DataType::U8, "功能指令"},
            {"Rotary_tpos",    Access::WRITE, 2, 2, 4, DataType::I32, "变位机增量"},
        };
        return table;
    }

    bool Read(const std::string& id, void* out, int size) override {
        (void)id; (void)size;
        *static_cast<uint8_t*>(out) = 3;        // 假数据：功能状态=3
        return true;
    }
    bool Write(const std::string& id, const void* v, int size) override {
        (void)id; (void)size;
        last_write_ = *static_cast<const uint8_t*>(v);
        return true;
    }
    uint8_t LastWrite() const { return last_write_; }

private:
    uint8_t last_write_ = 0;
};

// ============ Stub 语义设备（模拟 Flexiv） ============
class StubSemanticDevice : public IDeviceExt, public IMethodProvider {
public:
    StubSemanticDevice() { AddStrategy(std::make_shared<SemanticStrategy>()); }
    bool Open() override { return true; }
    void Close() override {}

    std::vector<MethodEntry>& Methods() override {
        static std::vector<MethodEntry> ret = {
            {"flexiv.get_grind_term", [](MethodRegistry& reg) {
                reg.regist("flexiv.get_grind_term",
                           std::function<uint8_t()>([] { return 4; }));
            }},
            {"flexiv.get_grind_ref", [](MethodRegistry& reg) {
                reg.regist("flexiv.get_grind_ref",
                           std::function<std::vector<double>()>(
                               [] { return std::vector<double>{1.0, 2.0, 3.0}; }));
            }},
        };
        return ret;
    }
};

// ============ 公共 fixture：隔离全局单例 ============
class DeviceStrategyTest : public ::testing::Test {
protected:
    void SetUp() override {
        MethodRegistry::instance().clear();
    }
    void TearDown() override {
        DeviceManager::instance().Shutdown();   // 清掉单例里登记的设备
        MethodRegistry::instance().clear();
    }
};

// ================= MethodRegistry 核心 =================
TEST_F(DeviceStrategyTest, RegistAndLookUpInvoke) {
    auto& reg = MethodRegistry::instance();
    reg.regist("demo.add", std::function<int(int, int)>(
        [](int a, int b) { return a + b; }));
    auto f = reg.look_up<int(int, int)>("demo.add");
    ASSERT_TRUE(f);
    EXPECT_EQ(f(2, 3), 5);
}

TEST_F(DeviceStrategyTest, LookUpWrongSignatureReturnsEmpty) {
    auto& reg = MethodRegistry::instance();
    reg.regist("demo.add", std::function<int(int, int)>(
        [](int a, int b) { return a + b; }));
    auto bad = reg.look_up<int(int)>("demo.add");   // 签名不匹配 → 空
    EXPECT_FALSE(bad);
}

TEST_F(DeviceStrategyTest, LookUpMissingReturnsEmpty) {
    EXPECT_FALSE(MethodRegistry::instance().look_up<int()>("no.such.key"));
}

TEST_F(DeviceStrategyTest, UnregistAndUnregistPrefix) {
    auto& reg = MethodRegistry::instance();
    reg.regist("plc.read.function_state", std::function<uint8_t()>([] { return 1; }));
    reg.regist("plc.write.function", std::function<void(uint8_t)>([](uint8_t) {}));
    reg.regist("flexiv.get_grind_term", std::function<uint8_t()>([] { return 2; }));

    EXPECT_TRUE(reg.unregist("plc.read.function_state"));
    EXPECT_FALSE(reg.has("plc.read.function_state"));

    EXPECT_EQ(reg.unregist_prefix("plc."), 1u);     // 剩 plc.write.function
    EXPECT_FALSE(reg.has("plc.write.function"));
    EXPECT_TRUE(reg.has("flexiv.get_grind_term"));  // 其他域不受影响

    reg.clear();
    EXPECT_FALSE(reg.has("flexiv.get_grind_term"));
}

// ================= PointTableStrategy =================
TEST_F(DeviceStrategyTest, PointTableAutoRegistersLowercaseKeys) {
    StubPointDevice dev;
    dev.RegisterMethods();
    auto& reg = MethodRegistry::instance();
    EXPECT_TRUE(reg.has("plc.read.function_state"));  // 驼峰 → 小写元名
    EXPECT_TRUE(reg.has("plc.read.aubo_state"));
    EXPECT_TRUE(reg.has("plc.write.function"));
    EXPECT_TRUE(reg.has("plc.write.rotary_tpos"));
}

TEST_F(DeviceStrategyTest, PointTableReadWriteThroughStub) {
    StubPointDevice dev;
    dev.RegisterMethods();
    auto& reg = MethodRegistry::instance();

    auto rd = reg.look_up<uint8_t()>("plc.read.function_state");
    ASSERT_TRUE(rd);
    EXPECT_EQ(rd(), 3);                              // Stub Read 假数据

    auto wr = reg.look_up<void(uint8_t)>("plc.write.function");
    ASSERT_TRUE(wr);
    wr(7);
    EXPECT_EQ(dev.LastWrite(), 7);                   // 写入穿透到 Stub
}

TEST_F(DeviceStrategyTest, PointTableUnregisterClearsByDomain) {
    StubPointDevice dev;
    dev.RegisterMethods();
    dev.UnregisterMethods();                         // PointTableStrategy::Unregister
    auto& reg = MethodRegistry::instance();
    EXPECT_FALSE(reg.has("plc.read.function_state"));
    EXPECT_FALSE(reg.has("plc.write.rotary_tpos"));
}

// ================= SemanticStrategy =================
TEST_F(DeviceStrategyTest, SemanticRegistersFromMethods) {
    StubSemanticDevice dev;
    dev.RegisterMethods();
    auto& reg = MethodRegistry::instance();

    auto g = reg.look_up<uint8_t()>("flexiv.get_grind_term");
    ASSERT_TRUE(g);
    EXPECT_EQ(g(), 4);

    auto h = reg.look_up<std::vector<double>()>("flexiv.get_grind_ref");
    ASSERT_TRUE(h);
    auto v = h();
    ASSERT_EQ(v.size(), 3u);
    EXPECT_EQ(v[0], 1.0);
}

TEST_F(DeviceStrategyTest, SemanticUnregistersEntries) {
    StubSemanticDevice dev;
    dev.RegisterMethods();
    dev.UnregisterMethods();                         // SemanticStrategy::Unregister 逐条
    auto& reg = MethodRegistry::instance();
    EXPECT_FALSE(reg.has("flexiv.get_grind_term"));
    EXPECT_FALSE(reg.has("flexiv.get_grind_ref"));
}

// ================= DeviceManager 单例 =================
TEST_F(DeviceStrategyTest, SingletonSameInstance) {
    EXPECT_EQ(&DeviceManager::instance(), &DeviceManager::instance());
}

TEST_F(DeviceStrategyTest, InitAllRegistersAndDomains) {
    auto& dm = DeviceManager::instance();
    auto* dev = dm.Add<StubPointDevice>();
    dm.InitAll();                                   // Open + RegisterMethods
    auto& reg = MethodRegistry::instance();
    EXPECT_TRUE(reg.has("plc.read.aubo_state"));

    auto domains = dev->Domains();                  // 域自动从策略收集
    ASSERT_EQ(domains.size(), 1u);
    EXPECT_EQ(domains[0], "plc");
}

TEST_F(DeviceStrategyTest, OnDeviceLostAutoUnregistersAll) {
    auto& dm = DeviceManager::instance();
    auto* dev = dm.Add<StubPointDevice>();
    dm.InitAll();
    auto& reg = MethodRegistry::instance();
    EXPECT_TRUE(reg.has("plc.read.function_state"));

    dm.OnDeviceLost(dev);                           // 免传前缀，自动注销全部元名
    EXPECT_FALSE(reg.has("plc.read.function_state"));
    EXPECT_FALSE(reg.has("plc.read.aubo_state"));
    EXPECT_FALSE(reg.has("plc.write.function"));
    EXPECT_FALSE(reg.has("plc.write.rotary_tpos"));
}

TEST_F(DeviceStrategyTest, ShutdownClearsAllDevicesAndMeta) {
    auto& dm = DeviceManager::instance();
    dm.Add<StubPointDevice>();
    dm.Add<StubSemanticDevice>();
    dm.InitAll();
    auto& reg = MethodRegistry::instance();
    EXPECT_TRUE(reg.has("plc.read.function_state"));
    EXPECT_TRUE(reg.has("flexiv.get_grind_term"));

    dm.Shutdown();                                  // 注销 + 关闭 + 清空
    EXPECT_FALSE(reg.has("plc.read.function_state"));
    EXPECT_FALSE(reg.has("flexiv.get_grind_term"));
}
