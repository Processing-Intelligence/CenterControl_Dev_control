/**
 * @file device_loader_test.cpp
 * @brief Unit tests for DeviceLoader: meta-name resolution, dependency
 *        registration / availability gating, load / unload.
 */
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "Scheduler/device_loader.h"

using namespace wolif::scheduler;

TEST(DeviceLoaderTest, ResolveMetaNameMapsSetToWriteAndWaitToRead) {
    EXPECT_EQ(DeviceLoader::resolveMetaName("grind.plc.set.function"),
              "plc.write.function");
    EXPECT_EQ(DeviceLoader::resolveMetaName("grind.plc.wait.function_state"),
              "plc.read.function_state");
    EXPECT_EQ(DeviceLoader::resolveMetaName("tool_change.plc.get.tool_pos"),
              "plc.get.tool_pos");
    EXPECT_EQ(DeviceLoader::resolveMetaName("coarse.vision.read.capture_offset"),
              "vision.read.capture_offset");
    EXPECT_EQ(DeviceLoader::resolveMetaName("plain"), "plain");
}

TEST(DeviceLoaderTest, RegisterDepsGatesAvailabilityUntilLoadAll) {
    auto& loader = DeviceLoader::instance();
    loader.registerDeps({"unit_x", {"ut.dev.method1", "ut.dev.method2"}});
    EXPECT_FALSE(loader.isAvailable("ut.dev.method1"));
    EXPECT_FALSE(loader.isAvailable("ut.dev.method2"));
    loader.loadAll();
    EXPECT_TRUE(loader.isAvailable("ut.dev.method1"));
    EXPECT_TRUE(loader.isAvailable("ut.dev.method2"));
}

TEST(DeviceLoaderTest, UnregisteredMethodIsAvailableByDefault) {
    auto& loader = DeviceLoader::instance();
    EXPECT_TRUE(loader.isAvailable("never.registered.method"));
}

TEST(DeviceLoaderTest, LoadAndUnloadUnknownDeviceIsSafe) {
    auto& loader = DeviceLoader::instance();
    loader.loadDevice("ghost");     // unknown -> marks all deps available
    loader.unloadDevice("ghost");   // unknown -> no-op
    SUCCEED();
}

TEST(DeviceLoaderTest, UnloadUnknownDeviceKeepsAvailability) {
    auto& loader = DeviceLoader::instance();
    loader.registerDeps({"unit_y", {"ut.dev.method3"}});
    loader.loadAll();
    EXPECT_TRUE(loader.isAvailable("ut.dev.method3"));
    loader.unloadDevice("some_device");   // no registered device methods map
    EXPECT_TRUE(loader.isAvailable("ut.dev.method3"));
}
