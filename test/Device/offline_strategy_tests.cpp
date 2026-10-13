/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

// ============================================================
// 离线 Stub 设备 + 设备工厂 UT
// 覆盖：
//   - StubPlcDriver   元名对照（全部 kPlcRead*/kPlcWrite*/kPlcOpen/kPlcClose）
//   - StubPlcDriver   Read/Write 模拟行为
//   - StubFlexivDriver 9 个 flexiv.* 元名 + 模拟返回值
//   - StubSrlinkDriver 3 个 srlink.* 元名 + 模拟返回值
//   - Domains 收集（点表域 / 语义域为空）
//   - DeviceFactory   WOLIF_OFFLINE=1 时 AddDefaultDevices 注册全部 Stub 元名
// 编译：find_package(GTest) 老方案；离线分支需 -DWOLIF_OFFLINE=ON
// ============================================================
#include <gtest/gtest.h>

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <tuple>
#include <vector>

#include "Device/offline/stub_plc_driver.h"
#include "Device/offline/stub_flexiv_driver.h"
#include "Device/offline/stub_srlink_driver.h"
#include "Device/device_factory.h"
#include "Device/device_manager.h"
#include "Method/meta.h"
#include "Method/method_register.h"

using namespace wolif;
using device::StubPlcDriver;
using device::StubFlexivDriver;
using device::StubSrlinkDriver;
using device::DeviceManager;
using meta::MethodRegistry;

class OfflineStrategyTest : public ::testing::Test {
protected:
    void SetUp() override { MethodRegistry::instance().clear(); }
    void TearDown() override {
        DeviceManager::instance().Shutdown();
        MethodRegistry::instance().clear();
    }
};

// ============ Stub PLC：元名对照（与 meta.h 常量一一对应） ============
TEST_F(OfflineStrategyTest, StubPlcRegistersAllMetaConstants) {
    StubPlcDriver dev;
    dev.RegisterMethods();
    auto& reg = MethodRegistry::instance();

    EXPECT_TRUE(reg.has(meta::kPlcOpen));
    EXPECT_TRUE(reg.has(meta::kPlcClose));
    EXPECT_TRUE(reg.has(meta::kPlcReadFunctionState));
    EXPECT_TRUE(reg.has(meta::kPlcReadAuboState));
    EXPECT_TRUE(reg.has(meta::kPlcReadFlexivState));
    EXPECT_TRUE(reg.has(meta::kPlcReadErrorState));
    EXPECT_TRUE(reg.has(meta::kPlcReadRotaryState));
    EXPECT_TRUE(reg.has(meta::kPlcReadToolPosState));
    EXPECT_TRUE(reg.has(meta::kPlcReadMotorParams));
    EXPECT_TRUE(reg.has(meta::kPlcReadWorkState));
    EXPECT_TRUE(reg.has(meta::kPlcWriteFunction));
    EXPECT_TRUE(reg.has(meta::kPlcWriteError));
    EXPECT_TRUE(reg.has(meta::kPlcWriteFlexivTrig));
    EXPECT_TRUE(reg.has(meta::kPlcWriteAuboTpos));
    EXPECT_TRUE(reg.has(meta::kPlcWriteRotaryTpos));
    EXPECT_TRUE(reg.has(meta::kPlcWriteRotaryTrig));
    EXPECT_TRUE(reg.has(meta::kPlcWriteWorkTrig));
    EXPECT_TRUE(reg.has(meta::kPlcWriteProgramNum));
    EXPECT_TRUE(reg.has(meta::kPlcWriteProgramPos));
    EXPECT_TRUE(reg.has(meta::kPlcWriteMotorPwmCmd));
}

TEST_F(OfflineStrategyTest, StubPlcReadWrite) {
    StubPlcDriver dev;
    dev.RegisterMethods();
    auto& reg = MethodRegistry::instance();

    auto rd = reg.look_up<uint8_t()>(meta::kPlcReadFunctionState);
    ASSERT_TRUE(rd);
    EXPECT_EQ(rd(), 3);                             // 模拟状态值

    auto wr = reg.look_up<void(uint8_t)>(meta::kPlcWriteFunction);
    ASSERT_TRUE(wr);
    wr(4);
    uint8_t v = 0;
    ASSERT_TRUE(dev.LastWrite("Function", v));     // 写入记录可查询
    EXPECT_EQ(v, 4);
}

TEST_F(OfflineStrategyTest, StubPlcDomainsCollected) {
    StubPlcDriver dev;
    auto domains = dev.Domains();
    ASSERT_EQ(domains.size(), 1u);
    EXPECT_EQ(domains[0], "plc");                  // 点表策略域
}

// ============ Stub Flexiv：9 个元名 + 模拟值 ============
TEST_F(OfflineStrategyTest, StubFlexivRegistersAndReturns) {
    StubFlexivDriver dev;
    dev.RegisterMethods();
    auto& reg = MethodRegistry::instance();

    EXPECT_TRUE(reg.has(meta::kFlexivOpen));
    EXPECT_TRUE(reg.has(meta::kFlexivClose));
    EXPECT_TRUE(reg.has(meta::kFlexivGetGrindTerm));
    EXPECT_TRUE(reg.has(meta::kFlexivGetCutTerm));
    EXPECT_TRUE(reg.has(meta::kFlexivGetGrindRef));
    EXPECT_TRUE(reg.has(meta::kFlexivGetCutRef));
    EXPECT_TRUE(reg.has(meta::kFlexivGetGridWear));
    EXPECT_TRUE(reg.has(meta::kFlexivGetCutWear));
    EXPECT_TRUE(reg.has(meta::kFlexivTest));

    // 签名与真驱动一致：uint8_t(vector<double>, double, atomic<int>&)
    auto g = reg.look_up<uint8_t(std::vector<double>, double, std::atomic<int>&)>(
        meta::kFlexivGetGrindTerm);
    ASSERT_TRUE(g);
    std::atomic<int> ss{0};
    EXPECT_EQ(g({0, 0, 0}, 1.0, ss), 4);           // 模拟终止信号

    auto w = reg.look_up<std::tuple<int, double>()>(meta::kFlexivGetGridWear);
    ASSERT_TRUE(w);
    auto [code, wear] = w();
    EXPECT_EQ(code, 0);
    EXPECT_EQ(wear, 0.0);                          // 模拟磨损=0
}

TEST_F(OfflineStrategyTest, StubFlexivSemanticHasNoDomain) {
    StubFlexivDriver dev;
    EXPECT_TRUE(dev.Domains().empty());            // 语义策略无域（注销走逐条）
}

// ============ Stub SRlink：3 个元名 + 模拟值 ============
TEST_F(OfflineStrategyTest, StubSrlinkRegistersAndReturns) {
    StubSrlinkDriver dev;
    dev.RegisterMethods();
    auto& reg = MethodRegistry::instance();

    EXPECT_TRUE(reg.has(meta::kSrlGetLink));
    EXPECT_TRUE(reg.has(meta::kSrlGetLinkErrorCorrection));
    EXPECT_TRUE(reg.has(meta::kSrlGetLinkHigh));

    auto l = reg.look_up<std::tuple<int, int>(
        std::string, double, double, std::vector<int>&, std::vector<int>&)>(
        meta::kSrlGetLink);
    ASSERT_TRUE(l);
    std::vector<int> data, used;
    auto [res, n] = l("127.0.0.1", 0.0, 0.0, data, used);
    EXPECT_EQ(res, 0);                             // 模拟成功
    EXPECT_EQ(n, 1);
    EXPECT_EQ(data.size(), 1u);
}

// ============ DeviceFactory（离线宏分支） ============
TEST_F(OfflineStrategyTest, FactoryRegistersAllStubDevices) {
#if WOLIF_OFFLINE == 1
    device::AddDefaultDevices();
    auto& dm = DeviceManager::instance();
    dm.InitAll();                                  // Open + RegisterMethods（Stub 全成功）
    auto& reg = MethodRegistry::instance();

    EXPECT_TRUE(reg.has(meta::kPlcReadFunctionState));
    EXPECT_TRUE(reg.has(meta::kPlcWriteFunction));
    EXPECT_TRUE(reg.has(meta::kFlexivGetGrindTerm));
    EXPECT_TRUE(reg.has(meta::kSrlGetLink));

    dm.Shutdown();                                 // 注销 + 关闭 + 清空
    EXPECT_FALSE(reg.has(meta::kPlcReadFunctionState));
    EXPECT_FALSE(reg.has(meta::kFlexivGetGrindTerm));
    EXPECT_FALSE(reg.has(meta::kSrlGetLink));
#else
    // 真机分支：工厂编译通过即可（Add 不 Open，本用例仅离线模式断言）
    EXPECT_TRUE(true);
#endif
}
