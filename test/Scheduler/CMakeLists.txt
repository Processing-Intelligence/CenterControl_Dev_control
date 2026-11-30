add_executable(scheduler_test scheduler_test.cpp)
target_link_libraries(scheduler_test PRIVATE gtest gtest_main pthread)
target_include_directories(scheduler_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/include/Process
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/include/Scheduler
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/include/Recipe
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/include/Device
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../common
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../thirdparty/include)
target_sources(scheduler_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Scheduler/scheduler.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Scheduler/command.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Scheduler/rule_engine.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Scheduler/unit_registry.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Scheduler/unit_proxy.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Scheduler/device_loader.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Process/process_node.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Process/process_unit.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../common/Event/event_bus.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../common/Error/error_manager.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Logging/Logging.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Logging/cc_log.cpp)
add_test(NAME scheduler_test COMMAND scheduler_test)

add_executable(device_loader_test device_loader_test.cpp)
target_link_libraries(device_loader_test PRIVATE gtest gtest_main pthread)
target_include_directories(device_loader_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/include/Process
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/include/Scheduler
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/include/Recipe
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/include/Device
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../common
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../thirdparty/include)
target_sources(device_loader_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Scheduler/device_loader.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Logging/Logging.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Logging/cc_log.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../common/Event/event_bus.cpp)
add_test(NAME device_loader_test COMMAND device_loader_test)
