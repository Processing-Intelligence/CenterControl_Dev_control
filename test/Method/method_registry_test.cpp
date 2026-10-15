/**
 * @file method_registry_test.cpp
 * @brief Unit tests for the MethodRegistry (meta namespace).
 */
#include <algorithm>
#include <functional>
#include <string>

#include <gtest/gtest.h>

#include "Method/method_register.h"

using namespace wolif::meta;

TEST(MethodRegistryTest, RegistAndLookUp) {
    auto& reg = MethodRegistry::instance();
    reg.regist("plc.read.function_state", std::function<uint8_t()>([] { return 6; }));
    auto f = reg.look_up<uint8_t()>("plc.read.function_state");
    ASSERT_TRUE(static_cast<bool>(f));
    EXPECT_EQ(f(), 6);
    reg.clear();
}

TEST(MethodRegistryTest, LookUpMissingReturnsEmpty) {
    auto& reg = MethodRegistry::instance();
    auto f = reg.look_up<uint8_t()>("no.such.key");
    EXPECT_FALSE(static_cast<bool>(f));
}

TEST(MethodRegistryTest, LookUpWrongSignatureReturnsEmpty) {
    auto& reg = MethodRegistry::instance();
    reg.regist("sig.test", std::function<int()>([] { return 1; }));
    auto f = reg.look_up<uint8_t()>("sig.test");   // type mismatch
    EXPECT_FALSE(static_cast<bool>(f));
    reg.clear();
}

TEST(MethodRegistryTest, OverwriteReplacesCallable) {
    auto& reg = MethodRegistry::instance();
    reg.regist("overwrite.me", std::function<int()>([] { return 1; }));
    reg.regist("overwrite.me", std::function<int()>([] { return 2; }));
    auto f = reg.look_up<int()>("overwrite.me");
    ASSERT_TRUE(static_cast<bool>(f));
    EXPECT_EQ(f(), 2);
    reg.clear();
}

TEST(MethodRegistryTest, HasAndUnregist) {
    auto& reg = MethodRegistry::instance();
    reg.regist("has.test", std::function<void()>([] {}));
    EXPECT_TRUE(reg.has("has.test"));
    EXPECT_TRUE(reg.unregist("has.test"));
    EXPECT_FALSE(reg.has("has.test"));
    EXPECT_FALSE(reg.unregist("has.test"));
}

TEST(MethodRegistryTest, UnregistPrefixRemovesDomain) {
    auto& reg = MethodRegistry::instance();
    reg.regist("plc.read.a", std::function<int()>([] { return 0; }));
    reg.regist("plc.write.b", std::function<int()>([] { return 0; }));
    reg.regist("flexiv.get.c", std::function<int()>([] { return 0; }));
    EXPECT_EQ(reg.unregist_prefix("plc."), 2u);
    EXPECT_FALSE(reg.has("plc.read.a"));
    EXPECT_FALSE(reg.has("plc.write.b"));
    EXPECT_TRUE(reg.has("flexiv.get.c"));
    reg.clear();
}

TEST(MethodRegistryTest, AllMethodsListsKeys) {
    auto& reg = MethodRegistry::instance();
    reg.regist("k1", std::function<int()>([] { return 0; }));
    reg.regist("k2", std::function<int()>([] { return 0; }));
    auto all = reg.all_methods();
    ASSERT_EQ(all.size(), 2u);
    EXPECT_NE(std::find(all.begin(), all.end(), "k1"), all.end());
    EXPECT_NE(std::find(all.begin(), all.end(), "k2"), all.end());
    reg.clear();
}
