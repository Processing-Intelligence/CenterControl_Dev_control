/*
 * Copyright (c) 2026 Wolif
 */

/**
 * @file
 * @brief Hikvision industrial camera driver implementation.
 */

#include "Device/camera_driver.h"

#ifdef WOLIF_OFFLINE
// Offline mode: no real SDK, all stubs return success
#else
#include "MvCameraControl.h"
#endif

#include <iostream>

namespace wolif {
namespace device {

CameraDriver::CameraDriver() {
    AddStrategy(std::make_shared<SemanticStrategy>());
}

bool CameraDriver::Open() {
#ifdef WOLIF_OFFLINE
    // Offline stub: just publish online event
#else
    // Real SDK: initialize, enumerate, open device
    MV_CC_DEVICE_INFO_LIST stDeviceList;
    memset(&stDeviceList, 0, sizeof(MV_CC_DEVICE_INFO_LIST));
    
    int nRet = MV_CC_Initialize();
    if (MV_OK != nRet) {
        std::cerr << "[Camera] MV_CC_Initialize failed: 0x" << std::hex << nRet << std::endl;
        return false;
    }
    
    nRet = MV_CC_EnumDevices(MV_GIGE_DEVICE | MV_USB_DEVICE, &stDeviceList);
    if (MV_OK != nRet || stDeviceList.nDeviceNum == 0) {
        std::cerr << "[Camera] No devices found" << std::endl;
        return false;
    }
    
    // Open first device
    nRet = MV_CC_CreateHandle(&handle_, stDeviceList.pDeviceInfo[0]);
    if (MV_OK != nRet) {
        std::cerr << "[Camera] CreateHandle failed" << std::endl;
        return false;
    }
    
    nRet = MV_CC_OpenDevice(handle_);
    if (MV_OK != nRet) {
        std::cerr << "[Camera] OpenDevice failed" << std::endl;
        return false;
    }
    
    // Set trigger mode off, exposure
    MV_CC_SetEnumValue(handle_, "TriggerMode", 0);
    MV_CC_SetFloatValue(handle_, "ExposureTime", 28000);
    
    nRet = MV_CC_StartGrabbing(handle_);
    if (MV_OK != nRet) {
        std::cerr << "[Camera] StartGrabbing failed" << std::endl;
        return false;
    }
#endif

    wolif::event::DeviceOnlineEvent ev;
    ev.device = "Vision";
    ev.ip = "127.0.0.1";
    wolif::event::EventBus::instance().publish(wolif::event::topic::kDeviceOnline, ev);
    
    std::cout << "[Camera] Driver opened" << std::endl;
    return true;
}

void CameraDriver::Close() {
#ifndef WOLIF_OFFLINE
    if (handle_) {
        MV_CC_StopGrabbing(handle_);
        MV_CC_CloseDevice(handle_);
        MV_CC_DestroyHandle(handle_);
        handle_ = nullptr;
    }
    MV_CC_Finalize();
#endif

    wolif::event::DeviceOfflineEvent ev;
    ev.device = "Vision";
    ev.reason = "user close";
    wolif::event::EventBus::instance().publish(wolif::event::topic::kDeviceOffline, ev);
    
    std::cout << "[Camera] Driver closed" << std::endl;
}

std::vector<MethodEntry>& CameraDriver::Methods() {
    static std::vector<MethodEntry> ret = {
        {
            "vision.read.capture_offset",
            [](meta::MethodRegistry& reg) {
                reg.regist("vision.read.capture_offset",
                    std::function<bool(double&)>([](double& offset) {
#ifdef WOLIF_OFFLINE
                        // Offline stub: no offset
                        offset = 0.0;
                        return true;
#else
                        // Real: grab image, run vision algorithm
                        MV_FRAME_OUT stImageInfo = {0};
                        int nRet = MV_CC_GetImageBuffer(handle_, &stImageInfo, 20000);
                        if (nRet != MV_OK) {
                            return false;
                        }
                        
                        // TODO: run vision algorithm on stImageInfo to compute offset
                        offset = 0.0;
                        
                        MV_CC_FreeImageBuffer(handle_, &stImageInfo);
                        return true;
#endif
                    }));
            }
        },
        {
            "vision.read.image",
            [](meta::MethodRegistry& reg) {
                reg.regist("vision.read.image",
                    std::function<int()>([]() -> int {
#ifdef WOLIF_OFFLINE
                        return 0;  // stub success
#else
                        // Real: grab and save image
                        MV_FRAME_OUT stImageInfo = {0};
                        int nRet = MV_CC_GetImageBuffer(handle_, &stImageInfo, 20000);
                        if (nRet != MV_OK) {
                            return -1;
                        }
                        
                        // TODO: save image to file
                        
                        MV_CC_FreeImageBuffer(handle_, &stImageInfo);
                        return 0;
#endif
                    }));
            }
        },
    };
    return ret;
}

} // namespace device
} // namespace wolif
