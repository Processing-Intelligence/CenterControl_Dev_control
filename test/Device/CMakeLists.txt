# CMake 4.x ?????????????????? apt ??? libgtest-dev??????????????? config ??????
set(GTest_DIR /usr/lib/x86_64-linux-gnu/cmake/GTest CACHE PATH "GTest cmake config dir")
find_package(GTest CONFIG REQUIRED)

add_executable(test_device_register testDeviceRegister.cpp ../../src/Device/device.cpp)
target_include_directories(test_device_register
    PUBLIC
        ../../include/Device
)
target_link_libraries(test_device_register PRIVATE GTest::gtest GTest::gtest_main pthread)

enable_testing()
add_test(NAME test_device_register COMMAND test_device_register)
# ---- ??????????????? + ???????????? UT???Stub????????????????????????----
get_filename_component(COMMON_DIR_DEV "${CMAKE_CURRENT_SOURCE_DIR}/../../../common" ABSOLUTE)
add_executable(device_strategy_tests device_strategy_tests.cpp
    ${COMMON_DIR_DEV}/Event/event_bus.cpp
)
target_include_directories(device_strategy_tests PRIVATE ../../include ../../include/Device ../../include/Method ${COMMON_DIR_DEV})
target_link_libraries(device_strategy_tests PRIVATE GTest::gtest GTest::gtest_main pthread)
add_test(NAME device_strategy_tests COMMAND device_strategy_tests)
# ---- ?????? Stub ?????? + ?????? UT???-DWOLIF_OFFLINE=ON ?????????????????????----
get_filename_component(COMMON_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../../common" ABSOLUTE)
add_executable(offline_strategy_tests offline_strategy_tests.cpp
    ${COMMON_DIR}/Event/event_bus.cpp
)
target_include_directories(offline_strategy_tests PRIVATE
    ../../include
    ../../include/Device
    ../../include/Device/offline
    ../../include/Method
    ${COMMON_DIR}
    ../../../thirdparty/include
    ${CMAKE_CURRENT_BINARY_DIR}/../generated
)
target_link_libraries(offline_strategy_tests PRIVATE GTest::gtest GTest::gtest_main pthread)
add_test(NAME offline_strategy_tests COMMAND offline_strategy_tests)
