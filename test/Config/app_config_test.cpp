/**
 * @file app_config_test.cpp
 * @brief Unit tests for AppConfig (thread-safe JSON snapshot).
 */
#include <gtest/gtest.h>
#include "Config/AppConfig.h"
#include <cstdio>
#include <filesystem>

using namespace wolif::config;

TEST(AppConfigTest, SnapshotRoundTrip) {
    auto& cfg = AppConfig::Instance();
    auto s1 = cfg.snapshot();
    auto plc = s1.plc;
    EXPECT_FALSE(plc.ip.empty());
    EXPECT_GT(plc.port, 0);
}

TEST(AppConfigTest, UpdateConfigBumpsVersion) {
    auto& cfg = AppConfig::Instance();
    auto before = cfg.Version();
    auto s = cfg.snapshot();
    s.plc.port = 9999;
    cfg.UpdateConfig(s.plc, s.flexiv, s.srlink, s.vision, s.localization,
                    s.grind, s.cut, s.safe_limit, s.capacity, s.termination);
    EXPECT_GE(cfg.Version(), before + 1);
    EXPECT_EQ(cfg.plc().port, 9999);
}
