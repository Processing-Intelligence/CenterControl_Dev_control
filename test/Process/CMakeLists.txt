add_executable(process_node_test process_node_test.cpp)
target_link_libraries(process_node_test PRIVATE gtest gtest_main pthread)
target_include_directories(process_node_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/include/Process
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/include/Scheduler
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/include/Recipe
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/include/Device
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../common
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../thirdparty/include)
target_sources(process_node_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Process/process_node.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Logging/Logging.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Logging/cc_log.cpp)
add_test(NAME process_node_test COMMAND process_node_test)

add_executable(process_unit_test process_unit_test.cpp)
target_link_libraries(process_unit_test PRIVATE gtest gtest_main pthread)
target_include_directories(process_unit_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/include/Process
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/include/Scheduler
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/include/Recipe
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/include/Device
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../common
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../thirdparty/include)
target_sources(process_unit_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Process/process_unit.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Process/process_node.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Scheduler/device_loader.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../common/Event/event_bus.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../common/Error/error_manager.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Logging/Logging.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Logging/cc_log.cpp)
add_test(NAME process_unit_test COMMAND process_unit_test)

add_executable(process_unit_factory_test process_unit_factory_test.cpp)
target_link_libraries(process_unit_factory_test PRIVATE gtest gtest_main pthread)
target_include_directories(process_unit_factory_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/include/Process
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/include/Scheduler
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/include/Recipe
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/include/Device
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../common
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../thirdparty/include)
target_sources(process_unit_factory_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Process/process_unit_factory.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Process/process_unit.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Process/process_node.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Scheduler/device_loader.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../common/Event/event_bus.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../common/Error/error_manager.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Logging/Logging.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Logging/cc_log.cpp)
add_test(NAME process_unit_factory_test COMMAND process_unit_factory_test)

add_executable(process_units_test process_units_test.cpp)
target_link_libraries(process_units_test PRIVATE gtest gtest_main pthread)
target_include_directories(process_units_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/include/Process
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/include/Scheduler
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/include/Recipe
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/include/Device
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../common
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../thirdparty/include)
target_sources(process_units_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Process/process_unit.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Process/process_node.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Process/process_unit_factory.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Process/grind_unit.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Process/cut_unit.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Process/rotate_unit.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Process/tool_change_unit.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Process/tool_inspection_unit.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Process/coarse_localization_unit.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Process/precision_localization_unit.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Process/flip_workpiece_unit.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Process/finish_workpiece_unit.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Scheduler/device_loader.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../common/Event/event_bus.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../common/Error/error_manager.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Logging/Logging.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Logging/cc_log.cpp)
add_test(NAME process_units_test COMMAND process_units_test)
