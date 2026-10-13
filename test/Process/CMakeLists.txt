cmake_minimum_required(VERSION 3.16)
project(process_unit_tests CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ---------- GoogleTest?????????? libgtest-dev?----------
find_package(GTest REQUIRED)

# ---------- ??????? control/src/Process ?????????----------
get_filename_component(PROCESS_SRC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../src/Process" ABSOLUTE)
get_filename_component(PROCESS_INC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../include/Process" ABSOLUTE)
# common/Event ?? event_bus.h / events.h?ProcessUnit ??? publish ProcessStateEvent?
get_filename_component(COMMON_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../../common" ABSOLUTE)

add_executable(process_unit_tests
    test_main.cpp
    TestProcess.cpp
    grind_cut_test.cpp
    rotate_toolchange_inspection_test.cpp
    localization_test.cpp

    ${PROCESS_SRC_DIR}/process_node.cpp
    ${PROCESS_SRC_DIR}/process_unit.cpp
    ${PROCESS_SRC_DIR}/process_unit_factory.cpp
    ${PROCESS_SRC_DIR}/grind_unit.cpp
    ${PROCESS_SRC_DIR}/cut_unit.cpp
    ${PROCESS_SRC_DIR}/rotate_unit.cpp
    ${PROCESS_SRC_DIR}/tool_change_unit.cpp
    ${PROCESS_SRC_DIR}/tool_inspection_unit.cpp
    ${PROCESS_SRC_DIR}/coarse_localization_unit.cpp
    ${PROCESS_SRC_DIR}/precision_localization_unit.cpp

    ${COMMON_DIR}/Event/event_bus.cpp

    ${CMAKE_CURRENT_SOURCE_DIR}/../../src/Scheduler/device_loader.cpp
)

target_include_directories(process_unit_tests PRIVATE ${PROCESS_INC_DIR} ${COMMON_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/../../include)
# test_main.cpp ?? main????? GTest::gtest??? gtest_main??? main ???
target_link_libraries(process_unit_tests PRIVATE GTest::gtest pthread)

enable_testing()
add_test(NAME process_unit_tests COMMAND process_unit_tests)
