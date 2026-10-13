cmake_minimum_required( VERSION 3.16)
project(my_test CXX)

enable_testing()   # 顶层开启测试注册（Device/Process/Recipe 的 add_test 统一生效）

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 离线仿真开关（与 control 模块一致）：-DWOLIF_OFFLINE=ON
option(WOLIF_OFFLINE "离线仿真构建（Stub 设备）" OFF)
message("${CMAKE_CURRENT_SOURCE_DIR}")
configure_file(${CMAKE_CURRENT_SOURCE_DIR}/../cmake/config.h.in ${CMAKE_CURRENT_SOURCE_DIR}/../include/config.h)

add_subdirectory(Device)
add_subdirectory(Process)
add_subdirectory(Recipe)
add_subdirectory(Event)
