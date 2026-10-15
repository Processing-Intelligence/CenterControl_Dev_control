/**
 * @file process_unit_factory_test.cpp
 * @brief Unit tests for ProcessUnitFactory: registration (explicit and
 *        templated), creation, listing and instance -> id lookup.
 */
#include <memory>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "Process/process_unit_factory.h"
#include "Process/process_unit.h"

using namespace wolif::process;

namespace {

class TestUnit : public ProcessUnit {
public:
    static const char* StaticId() { return "77"; }
    static const char* StaticName() { return "test_unit"; }
    TestUnit() : ProcessUnit(StaticId(), StaticName()) {}
};

std::shared_ptr<ProcessUnit> makeRawUnit() {
    return std::make_shared<ProcessUnit>("66", "raw");
}

}  // namespace

TEST(ProcessUnitFactoryTest, RegisterWithFunctionAndCreate) {
    auto& factory = ProcessUnitFactory::Instance();
    factory.Register("66", "raw", makeRawUnit);
    EXPECT_TRUE(factory.Has("66"));
    auto u = factory.Create("66");
    ASSERT_NE(u, nullptr);
    EXPECT_STREQ(u->GetId(), "66");
    EXPECT_STREQ(u->GetName(), "raw");
}

TEST(ProcessUnitFactoryTest, TemplatedRegisterAndTypeLookup) {
    auto& factory = ProcessUnitFactory::Instance();
    factory.Register<TestUnit>("77", "test_unit");
    EXPECT_TRUE(factory.Has("77"));
    auto u = factory.Create("77");
    ASSERT_NE(u, nullptr);
    EXPECT_EQ(factory.GetIdByInstance(u.get()), "77");
}

TEST(ProcessUnitFactoryTest, CreateUnknownReturnsNull) {
    auto& factory = ProcessUnitFactory::Instance();
    EXPECT_EQ(factory.Create("no_such_id"), nullptr);
}

TEST(ProcessUnitFactoryTest, ListAllContainsRegistered) {
    auto& factory = ProcessUnitFactory::Instance();
    auto all = factory.ListAll();
    bool found_raw = false, found_typed = false;
    for (const auto& [id, name] : all) {
        if (id == "66" && name == "raw") found_raw = true;
        if (id == "77" && name == "test_unit") found_typed = true;
    }
    EXPECT_TRUE(found_raw);
    EXPECT_TRUE(found_typed);
}

TEST(ProcessUnitFactoryTest, GetIdByInstanceNullReturnsEmpty) {
    auto& factory = ProcessUnitFactory::Instance();
    EXPECT_EQ(factory.GetIdByInstance(nullptr), "");
}
