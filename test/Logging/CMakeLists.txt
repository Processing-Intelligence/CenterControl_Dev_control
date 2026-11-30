add_executable(logger_test logger_test.cpp)
target_link_libraries(logger_test PRIVATE gtest gtest_main pthread)
target_include_directories(logger_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../common)
target_sources(logger_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../../src/Logging/Logging.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../src/Logging/cc_log.cpp)
add_test(NAME logger_test COMMAND logger_test)
