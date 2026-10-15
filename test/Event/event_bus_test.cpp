/**
 * @file event_bus_test.cpp
 * @brief Unit tests for the in-process EventBus.
 */
#include <gtest/gtest.h>
#include "Event/event_bus.h"
#include "Event/events.h"
#include <thread>
#include <atomic>
#include <chrono>

using namespace wolif::event;

TEST(EventBusTest, SubscribeAndReceive) {
    auto& bus = EventBus::instance();
    bus.start();
    int received = 0;
    SubscriptionHandle h = bus.subscribe<SysLogEvent>(
        "test.syslog",
        [&](const SysLogEvent& e) {
            EXPECT_EQ(e.message, "hello");
            ++received;
        });
    SysLogEvent ev;
    ev.level = "INFO"; ev.source = "test"; ev.message = "hello";
    bus.publish("test.syslog", ev);
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    EXPECT_EQ(received, 1);
}

TEST(EventBusTest, UnsubscribeStopsDelivery) {
    auto& bus = EventBus::instance();
    int received = 0;
    {
        SubscriptionHandle h = bus.subscribe<SysLogEvent>(
            "test.unsub",
            [&](const SysLogEvent&) { ++received; });
        SysLogEvent ev; ev.message = "x";
        bus.publish("test.unsub", ev);
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }
    // h goes out of scope -> unsubscribed
    SysLogEvent ev; ev.message = "y";
    bus.publish("test.unsub", ev);
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    EXPECT_EQ(received, 1);
}

TEST(EventBusTest, ExactTopicDelivery) {
    auto& bus = EventBus::instance();
    int received = 0;
    SubscriptionHandle h = bus.subscribe<SysLogEvent>("process.abc",
        [&](const SysLogEvent&) { ++received; });
    SysLogEvent ev; ev.message = "z";
    bus.publish("process.abc", ev);
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    EXPECT_EQ(received, 1);
}
