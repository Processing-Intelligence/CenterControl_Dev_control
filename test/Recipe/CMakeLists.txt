# ---- RecipeManager ??????/??????/????????? UT ----
# CMake 4.x ?????????????????? apt ??? libgtest-dev??????????????? config ??????
set(GTest_DIR /usr/lib/x86_64-linux-gnu/cmake/GTest CACHE PATH "GTest cmake config dir")
find_package(GTest CONFIG REQUIRED)

get_filename_component(COMMON_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../../common" ABSOLUTE)
add_executable(recipe_manager_tests recipe_manager_tests.cpp
    ../../src/Recipe/RecipeManager.cpp
    ${COMMON_DIR}/Event/event_bus.cpp
)
target_include_directories(recipe_manager_tests PRIVATE
    ../../include
    ../../include/Recipe
    ../../include/Method
    ../../include/Device
    ${COMMON_DIR}
    ../../../thirdparty/include
)
target_link_libraries(recipe_manager_tests PRIVATE GTest::gtest GTest::gtest_main pthread)
add_test(NAME recipe_manager_tests COMMAND recipe_manager_tests)
