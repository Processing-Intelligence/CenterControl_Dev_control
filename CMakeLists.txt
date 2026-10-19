cmake_minimum_required(VERSION 3.16)
project(Control)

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
        src/CenterControl.cpp
        src/CenterControlInterface.cpp
        src/Configure.cpp
        src/ToolMagazine.cpp
        src/Device/camera_driver.cpp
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
)

# Static library
add_library(CenterControl STATIC ${DIR_SRCS} ${DIR_THIRD_SRCS})

# Public include directories for dependents
target_include_directories(CenterControl
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ../common
        ${CMAKE_CURRENT_SOURCE_DIR}/include/Device
        ${CMAKE_CURRENT_SOURCE_DIR}/include/Process
        ${CMAKE_CURRENT_BINARY_DIR}/generated
        ../thirdparty/include
        ../thirdparty/include/camera
        ../thirdparty/include/SRLink
        ../thirdparty/include/eigen-3.4.0
)

# Third-party dynamic libraries
link_directories(../thirdparty/lib)

target_link_libraries(CenterControl
    PUBLIC
        m
        pthread
        rt
        dl
)

# Hardware device libraries (only when online)
if(NOT WOLIF_OFFLINE)
    target_link_libraries(CenterControl PUBLIC MvCameraControl SR7Link snap7 modbus)
endif()

# Main executable (test bench or standalone)
# Demo executable: Flexiv + stub others

