add_executable(app_config_test app_config_test.cpp)
target_link_libraries(app_config_test PRIVATE gtest gtest_main pthread)
target_include_directories(app_config_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../common
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../thirdparty/include)
target_sources(app_config_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Config/AppConfig.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Logging/Logging.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Logging/cc_log.cpp)
add_test(NAME app_config_test COMMAND app_config_test)
