# ---- 事件总线 UT ----
# CMake 4.x 自动探测不到 apt 的 libgtest-dev，显式指定 config 目录
set(GTest_DIR /usr/lib/x86_64-linux-gnu/cmake/GTest CACHE PATH "GTest cmake config dir")
find_package(GTest CONFIG REQUIRED)

add_executable(event_bus_tests event_bus_tests.cpp ../../../common/Event/event_bus.cpp)
target_include_directories(event_bus_tests PRIVATE

    ../../../common
)
target_link_libraries(event_bus_tests PRIVATE GTest::gtest GTest::gtest_main pthread)
add_executable(device_publish_tests device_publish_tests.cpp ../../../common/Event/event_bus.cpp)
target_include_directories(device_publish_tests PRIVATE
    ../../../common
)
target_link_libraries(device_publish_tests PRIVATE GTest::gtest GTest::gtest_main pthread)
add_test(NAME device_publish_tests COMMAND device_publish_tests)

add_test(NAME event_bus_tests COMMAND event_bus_tests)
