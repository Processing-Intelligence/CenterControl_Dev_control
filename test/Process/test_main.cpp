/*
 * Copyright (c) 2026 Wolif
 */

#include <gtest/gtest.h>
#include "Scheduler/device_loader.h"

int main(int argc, char** argv) {
    // In UT mode, mark all device methods as available (stub environment).
    wolif::scheduler::DeviceLoader::instance().loadAll();

    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}