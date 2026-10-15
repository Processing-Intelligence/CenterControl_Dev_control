add_executable(device_test device_test.cpp)
target_link_libraries(device_test PRIVATE gtest gtest_main pthread)
target_include_directories(device_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/include/Process
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/include/Scheduler
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/include/Recipe
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/include/Device
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../common
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../thirdparty/include)
target_sources(device_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Device/device.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../common/Event/event_bus.cpp)
add_test(NAME device_test COMMAND device_test)
