add_executable(tool_magazine_test tool_magazine_test.cpp)
target_link_libraries(tool_magazine_test PRIVATE gtest gtest_main pthread)
target_include_directories(tool_magazine_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../thirdparty/include)
target_sources(tool_magazine_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/ToolMagazine.cpp)
add_test(NAME tool_magazine_test COMMAND tool_magazine_test)
