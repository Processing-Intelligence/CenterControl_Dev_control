/**
 * @file device_test.cpp
 * @brief Unit tests for the Device component: DeviceManager lifecycle,
 *        PointTableStrategy / SemanticStrategy registration, the offline
 *        StubPlcDriver, and the callback-based PLCDevice.
 */
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "Device/device.h"
#include "Device/device_manager.h"
#include "Device/device_strategy.h"
#include "Device/offline/stub_plc_driver.h"
#include "Method/method_register.h"
#include "Method/meta.h"
#include "Event/event_bus.h"
#include "Event/events.h"

using namespace wolif::device;
using namespace wolif::device_abstraction;
using namespace wolif::meta;
using namespace wolif::event;
namespace meta = wolif::meta;

namespace {

class CountingStrategy : public IRegisterStrategy {
public:
    CountingStrategy(int* reg, int* unreg, std::string domain)
        : reg_(reg), unreg_(unreg), domain_(std::move(domain)) {}
    void Register(IDeviceExt*) override { ++*reg_; }
    void Unregister(IDeviceExt*) override { ++*unreg_; }
    std::string Domain() const override { return domain_; }
private:
    int* reg_;
    int* unreg_;
    std::string domain_;
};

class FakeDevice : public IDeviceExt {
public:
    explicit FakeDevice(bool open_ok = true, std::string domain = "fake")
        : open_ok_(open_ok) {
        AddStrategy(std::make_shared<CountingStrategy>(
            &reg_count_, &unreg_count_, std::move(domain)));
    }
    bool Open() override { ++open_calls_; return open_ok_; }
    void Close() override { ++close_calls_; }
    int open_calls() const { return open_calls_; }
    int close_calls() const { return close_calls_; }
    int reg_count() const { return reg_count_; }
    int unreg_count() const { return unreg_count_; }
private:
    bool open_ok_;
    int open_calls_ = 0, close_calls_ = 0, reg_count_ = 0, unreg_count_ = 0;
};

// A device exposing a point table ("fake.read.function_state",
// "fake.write.rotary_tpos") through the PointTableStrategy.
class PointDevice : public IDeviceExt {
public:
    PointDevice() {
        AddStrategy(std::make_shared<PointTableStrategy>("fake"));
    }
    bool Open() override { return true; }
    void Close() override {}
    const std::vector<DataPoint>& DataPoints() const override {
        static const std::vector<DataPoint> table = {
            {"function_state", Access::READ,  1, 0, 1, DataType::U8,  "fs"},
            {"rotary_tpos",    Access::WRITE, 2, 0, 4, DataType::I32, "rt"},
        };
        return table;
    }
    bool Read(const std::string& id, void* out, int) override {
        reads.push_back(id);
        *static_cast<uint8_t*>(out) = 6;
        return true;
    }
    bool Write(const std::string& id, const void*, int) override {
        writes.push_back(id);
        return true;
    }
    std::vector<std::string> reads;
    std::vector<std::string> writes;
};

// A device that registers arbitrary methods via SemanticStrategy.
class ProviderDevice : public IDeviceExt, public IMethodProvider {
public:
    ProviderDevice() { AddStrategy(std::make_shared<SemanticStrategy>()); }
    bool Open() override { return true; }
    void Close() override {}
    std::vector<MethodEntry> entries;
    std::vector<MethodEntry>& Methods() override { return entries; }
};

}  // namespace

// ================= DeviceManager =================

TEST(DeviceManagerTest, InitAllOpensAndRegisters) {
    auto& mgr = DeviceManager::instance();
    auto* dev = mgr.Add<FakeDevice>();
    EXPECT_TRUE(mgr.InitAll());
    EXPECT_EQ(dev->open_calls(), 1);
    EXPECT_EQ(dev->reg_count(), 1);
    EXPECT_EQ(mgr.LastFailed(), nullptr);
    mgr.Shutdown();
    EXPECT_EQ(dev->close_calls(), 1);
    EXPECT_EQ(dev->unreg_count(), 1);
}

TEST(DeviceManagerTest, LastFailedRecordsFailingDevice) {
    auto& mgr = DeviceManager::instance();
    auto* good = mgr.Add<FakeDevice>(true);
    auto* bad  = mgr.Add<FakeDevice>(false);
    EXPECT_FALSE(mgr.InitAll());
    EXPECT_EQ(mgr.LastFailed(), bad);
    EXPECT_EQ(good->open_calls(), 1);
    EXPECT_EQ(bad->open_calls(), 1);
    // DeviceManager registers methods regardless of Open() result so the
    // method tree / UI stays available while a device is offline.
    EXPECT_EQ(good->reg_count(), 1);
    EXPECT_EQ(bad->reg_count(), 1);
    mgr.Shutdown();
}

TEST(DeviceManagerTest, ShutdownWithNoDevicesIsSafe) {
    auto& mgr = DeviceManager::instance();
    mgr.Shutdown();
    SUCCEED();
}

TEST(DeviceManagerTest, OnDeviceLostPurgesMethodsAndPublishes) {
    auto& mgr = DeviceManager::instance();
    auto* dev = mgr.Add<PointDevice>();
    mgr.InitAll();
    EXPECT_TRUE(MethodRegistry::instance().has("fake.read.function_state"));
    std::atomic<int> offline{0};
    auto h = EventBus::instance().subscribe<DeviceOfflineEvent>(
        topic::kDeviceOffline,
        [&](const DeviceOfflineEvent& ev) {
            EXPECT_EQ(ev.device, "fake");
            ++offline;
        });
    mgr.OnDeviceLost(dev);
    EXPECT_FALSE(MethodRegistry::instance().has("fake.read.function_state"));
    EXPECT_FALSE(MethodRegistry::instance().has("fake.write.rotary_tpos"));
    EXPECT_EQ(offline.load(), 1);
    h.disconnect();
    mgr.Shutdown();
}

TEST(DeviceManagerTest, OnDeviceLostNullIsSafe) {
    auto& mgr = DeviceManager::instance();
    mgr.OnDeviceLost(nullptr);
    SUCCEED();
}

// ================= PointTableStrategy =================

TEST(PointTableStrategyTest, RegistersReadWriteMethods) {
    PointDevice dev;
    dev.RegisterMethods();
    auto read_fn = MethodRegistry::instance().look_up<uint8_t()>("fake.read.function_state");
    ASSERT_TRUE(static_cast<bool>(read_fn));
    EXPECT_EQ(read_fn(), 6);
    ASSERT_EQ(dev.reads.size(), 1u);
    EXPECT_EQ(dev.reads[0], "function_state");
    auto write_fn = MethodRegistry::instance().look_up<void(int32_t)>("fake.write.rotary_tpos");
    ASSERT_TRUE(static_cast<bool>(write_fn));
    write_fn(42);
    ASSERT_EQ(dev.writes.size(), 1u);
    EXPECT_EQ(dev.writes[0], "rotary_tpos");
    dev.UnregisterMethods();
    EXPECT_FALSE(MethodRegistry::instance().has("fake.read.function_state"));
    EXPECT_FALSE(MethodRegistry::instance().has("fake.write.rotary_tpos"));
}

// ================= SemanticStrategy =================

TEST(SemanticStrategyTest, RegistersAndUnregistersProviderMethods) {
    ProviderDevice dev;
    dev.entries.push_back({"flexiv.get.grind_term",
                           [](MethodRegistry& reg) {
                               reg.regist("flexiv.get.grind_term",
                                          std::function<uint8_t()>([] { return 9; }));
                           }});
    dev.RegisterMethods();
    EXPECT_TRUE(MethodRegistry::instance().has("flexiv.get.grind_term"));
    auto fn = MethodRegistry::instance().look_up<uint8_t()>("flexiv.get.grind_term");
    ASSERT_TRUE(static_cast<bool>(fn));
    EXPECT_EQ(fn(), 9);
    dev.UnregisterMethods();
    EXPECT_FALSE(MethodRegistry::instance().has("flexiv.get.grind_term"));
}

// ================= StubPlcDriver =================

TEST(StubPlcDriverTest, DataPointsAndDefaultReads) {
    StubPlcDriver driver;
    EXPECT_GT(driver.DataPoints().size(), 0u);
    uint8_t v = 0;
    ASSERT_TRUE(driver.Read("function_state", &v, 1));
    EXPECT_EQ(v, 6);
    ASSERT_TRUE(driver.Read("tool_pos_state", &v, 1));
    EXPECT_EQ(v, 1);
}

TEST(StubPlcDriverTest, WriteAndLastWrite) {
    StubPlcDriver driver;
    uint8_t v = 42;
    ASSERT_TRUE(driver.Write("function", &v, 1));
    uint8_t out = 0;
    EXPECT_TRUE(driver.LastWrite("function", out));
    EXPECT_EQ(out, 42);
}

TEST(StubPlcDriverTest, RegisterMethodsInstallsMetaNames) {
    StubPlcDriver driver;
    driver.RegisterMethods();
    EXPECT_TRUE(MethodRegistry::instance().has("plc.read.function_state"));
    EXPECT_TRUE(MethodRegistry::instance().has("plc.write.function"));
    EXPECT_TRUE(MethodRegistry::instance().has(meta::kPlcOpen));
    auto open = MethodRegistry::instance().look_up<bool(std::string, int, int)>(meta::kPlcOpen);
    ASSERT_TRUE(static_cast<bool>(open));
    EXPECT_TRUE(open("127.0.0.1", 0, 0));
    driver.UnregisterMethods();
    EXPECT_FALSE(MethodRegistry::instance().has("plc.read.function_state"));
    EXPECT_FALSE(MethodRegistry::instance().has(meta::kPlcOpen));
}

TEST(StubPlcDriverTest, OpenPublishesOnlineEvent) {
    std::atomic<int> online{0};
    auto h = EventBus::instance().subscribe<DeviceOnlineEvent>(
        topic::kDeviceOnline,
        [&](const DeviceOnlineEvent& ev) {
            EXPECT_EQ(ev.device, "PLC");
            ++online;
        });
    StubPlcDriver driver;
    ASSERT_TRUE(driver.Open());
    EXPECT_EQ(online.load(), 1);
    h.disconnect();
}

// ================= PLCDevice =================

TEST(PLCDeviceTest, DataPointsAndOpen) {
    PLCDevice dev;
    EXPECT_GT(dev.DataPoints().size(), 0u);
    EXPECT_TRUE(dev.Open());
    EXPECT_TRUE(dev.Open("192.168.1.5", 0, 2));
}

TEST(PLCDeviceTest, ReadWithoutCallbacksFails) {
    PLCDevice dev;
    uint8_t v = 0;
    EXPECT_FALSE(dev.Read("function_state", &v, 1));
}

TEST(PLCDeviceTest, ReadRunsCallbackChain) {
    PLCDevice dev;
    int before = 0, after = 0;
    dev.SetBeforeReadCb([&] { ++before; });
    dev.SetReadCb([&] { return true; });
    dev.SetAfterReadCb([&] { ++after; });
    uint8_t v = 0;
    EXPECT_TRUE(dev.Read("function_state", &v, 1));
    EXPECT_EQ(before, 1);
    EXPECT_EQ(after, 1);
}

TEST(PLCDeviceTest, ReadShortCircuitsWhenCallbackFails) {
    PLCDevice dev;
    dev.SetBeforeReadCb([] {});
    dev.SetReadCb([] { return false; });
    dev.SetAfterReadCb([] {});
    uint8_t v = 0;
    EXPECT_FALSE(dev.Read("function_state", &v, 1));
}

TEST(PLCDeviceTest, ReadRejectsWrongSizeAndWritePoints) {
    PLCDevice dev;
    dev.SetBeforeReadCb([] {});
    dev.SetReadCb([] { return true; });
    dev.SetAfterReadCb([] {});
    uint8_t v = 0;
    EXPECT_FALSE(dev.Read("function_state", &v, 4));   // wrong size
    EXPECT_FALSE(dev.Read("function", &v, 1));        // write-only point
    EXPECT_FALSE(dev.Read("no_such_point", &v, 1));   // unknown id
}

TEST(PLCDeviceTest, WriteReturnsCallbackResult) {
    PLCDevice dev;
    dev.SetBeforeWriteCb([] {});
    dev.SetAfterWriteCb([] {});
    dev.SetWriteCb([] { return 1; });
    uint8_t v = 5;
    EXPECT_TRUE(dev.Write("function", &v, 1));
    dev.SetWriteCb([] { return 0; });
    EXPECT_FALSE(dev.Write("function", &v, 1));
}
