cmake_minimum_required(VERSION 3.16)
project(centercontrol_test CXX)

enable_testing()
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(GTest REQUIRED)

option(WOLIF_OFFLINE "Offline stub build" ON)

configure_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/../cmake/config.h.in
    ${CMAKE_CURRENT_SOURCE_DIR}/../include/config.h)

add_subdirectory(Event)
add_subdirectory(Config)
add_subdirectory(Error)
add_subdirectory(Method)
add_subdirectory(Scheduler)
add_subdirectory(Process)
add_subdirectory(Recipe)
add_subdirectory(Device)
add_subdirectory(ToolMagazine)
add_subdirectory(Logging)
