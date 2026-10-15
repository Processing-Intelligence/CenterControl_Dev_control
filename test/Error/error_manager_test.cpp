/**
 * @file error_manager_test.cpp
 * @brief Unit tests for ErrorManager.
 */
#include <gtest/gtest.h>
#include "Error/error_manager.h"
#include "Event/event_bus.h"
#include "Event/events.h"
#include <atomic>
#include <chrono>
#include <thread>

using namespace wolif::error;
using namespace wolif::event;

TEST(ErrorManagerTest, PublishesErrorEvent) {
    EventBus::instance().start();
    std::atomic<int> count{0};
    SubscriptionHandle h = EventBus::instance().subscribe<ErrorEvent>(
        topic::kErrorRaised,
        [&](const ErrorEvent& e) {
            EXPECT_EQ(e.source, "ut");
            ++count;
        });
    ErrorManager::Instance().deviceError("ut", "test error");
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    EXPECT_GE(count.load(), 1);
    EXPECT_GE(ErrorManager::Instance().errorCount(), 1);
}
