add_executable(recipe_test recipe_test.cpp)
target_link_libraries(recipe_test PRIVATE gtest gtest_main pthread)
target_include_directories(recipe_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/include/Process
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/include/Scheduler
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/include/Recipe
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/include/Device
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../common
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../thirdparty/include)
target_sources(recipe_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Recipe/RecipeManager.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Recipe/SessionGuard.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Logging/Logging.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../control/src/Logging/cc_log.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../common/Event/event_bus.cpp)
add_test(NAME recipe_test COMMAND recipe_test)
