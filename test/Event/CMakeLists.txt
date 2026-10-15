add_executable(event_bus_test event_bus_test.cpp)
target_link_libraries(event_bus_test PRIVATE gtest gtest_main pthread)
target_include_directories(event_bus_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../common)
target_sources(event_bus_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../common/Event/event_bus.cpp)
add_test(NAME event_bus_test COMMAND event_bus_test)
