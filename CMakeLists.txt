cmake_minimum_required(VERSION 3.16)
project(Control)

# C++17 (structured bindings, std::filesystem, fold expressions)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Offline simulation build switch (stub device drivers, no real hardware):
#   cmake -S control -B build_offline -DWOLIF_OFFLINE=ON
option(WOLIF_OFFLINE "Offline simulation build (use stub device drivers)" OFF)
configure_file(cmake/config.h.in ${CMAKE_CURRENT_BINARY_DIR}/generated/config.h)

# Sources - explicitly list what we need
# Hardware files (camera/srlink/PLC/flexiv etc.) are only compiled when online
set(DIR_SRCS "")

# Third-party hardware sources - only when online
if(NOT WOLIF_OFFLINE)
    aux_source_directory(../thirdparty/src DIR_THIRD_SRCS)
    # Also add hardware sources from src/ when online
    list(APPEND DIR_SRCS
        src/camera.cpp
        src/srlink.cpp
        src/PLC.cpp
        src/flexiv.cpp
        src/image_processing.cpp
        src/CenterControlInterface.cpp
        src/Configure.cpp
        src/ToolMagazine.cpp
        src/Device/camera_driver.cpp
        src/Device/plc_driver.cpp
        src/Device/flexiv_driver.cpp
        src/Device/srlink_driver.cpp
        src/Device/srlink_online.cpp
        src/Device/srlink_measure.cpp
        src/Device/device.cpp
    )
else()
    set(DIR_THIRD_SRCS "")
endif()

# Event bus implementation: templates live in the header, the non-template
# parts (ThreadMailbox / collect / unsubscribe) live in event_bus.cpp.
list(APPEND DIR_SRCS "${CMAKE_CURRENT_SOURCE_DIR}/../common/Event/event_bus.cpp")
list(APPEND DIR_SRCS "${CMAKE_CURRENT_SOURCE_DIR}/../common/Error/error_manager.cpp")
list(APPEND DIR_SRCS "${CMAKE_CURRENT_SOURCE_DIR}/../common/Application/application_base.cpp")
list(APPEND DIR_SRCS "${CMAKE_CURRENT_SOURCE_DIR}/src/Application/console_application.cpp")
list(APPEND DIR_SRCS
    src/Scheduler/scheduler.cpp
    src/Scheduler/command.cpp
    src/Scheduler/rule_engine.cpp
    src/Scheduler/unit_proxy.cpp
    src/Scheduler/unit_registry.cpp
    src/Scheduler/device_loader.cpp
    src/Process/process_node.cpp
    src/Process/process_unit.cpp
    src/Process/process_unit_factory.cpp
    src/Process/grind_unit.cpp
    src/Process/cut_unit.cpp
    src/Process/rotate_unit.cpp
    src/Process/tool_change_unit.cpp
    src/Process/tool_inspection_unit.cpp
    src/Process/coarse_localization_unit.cpp
    src/Process/precision_localization_unit.cpp
    src/Process/flip_workpiece_unit.cpp
    src/Process/finish_workpiece_unit.cpp
    src/Config/AppConfig.cpp
    src/Logging/Logging.cpp
    src/Logging/cc_log.cpp
    src/vision/inference_engine.cpp
    src/vision/detector.cpp
    src/vision/detection_service.cpp
    # 物料/版控：刀库配方管理 + 线扫轮廓版控（均与硬件解耦，离线/在线都编译）
    src/Recipe/RecipeManager.cpp
    src/Recipe/SessionGuard.cpp
    src/Recipe/ProfileMaterial.cpp
)

# ============================================================
# ONNX Runtime / OpenCV for vision inference (object detection)
# ============================================================
set(ONNXRUNTIME_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../thirdparty/onnxruntime)
find_package(OpenCV REQUIRED)

# Static library
add_library(CenterControl STATIC ${DIR_SRCS} ${DIR_THIRD_SRCS})

# Public include directories for dependents
target_include_directories(CenterControl
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}/include/Recipe
        ../common
        ${CMAKE_CURRENT_SOURCE_DIR}/include/Device
        ${CMAKE_CURRENT_SOURCE_DIR}/include/Process
        ${CMAKE_CURRENT_BINARY_DIR}/generated
        ../thirdparty/include
        ../thirdparty/include/camera
        ../thirdparty/include/SRLink
        ../thirdparty/include/eigen-3.4.0
        ${ONNXRUNTIME_ROOT}/include
        ${OpenCV_INCLUDE_DIRS}
)

# Third-party dynamic libraries
# NOTE: must be an absolute path so consumers of the static lib (root `cc`
# target) can also resolve the SDK .so files at link time.
target_link_directories(CenterControl PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/../thirdparty/lib
    ${ONNXRUNTIME_ROOT}/lib
)

target_link_libraries(CenterControl
    PUBLIC
        m
        pthread
        rt
        dl
        onnxruntime
        ${OpenCV_LIBS}
)

# Set rpath so the binary finds libonnxruntime.so at runtime
set_target_properties(CenterControl PROPERTIES
    BUILD_RPATH   "${ONNXRUNTIME_ROOT}/lib"
    INSTALL_RPATH "${ONNXRUNTIME_ROOT}/lib")

# Hardware device libraries (only when online)
if(NOT WOLIF_OFFLINE)
    target_link_libraries(CenterControl PUBLIC MvCameraControl SR7Link snap7 modbus)
endif()