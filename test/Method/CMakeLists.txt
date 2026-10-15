add_executable(method_registry_test method_registry_test.cpp)
target_link_libraries(method_registry_test PRIVATE gtest gtest_main pthread)
target_include_directories(method_registry_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/include)
add_test(NAME method_registry_test COMMAND method_registry_test)
