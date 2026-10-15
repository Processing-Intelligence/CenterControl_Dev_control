add_executable(error_manager_test error_manager_test.cpp)
target_link_libraries(error_manager_test PRIVATE gtest gtest_main pthread)
target_include_directories(error_manager_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../common)
target_sources(error_manager_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../common/Error/error_manager.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../common/Event/event_bus.cpp)
add_test(NAME error_manager_test COMMAND error_manager_test)
