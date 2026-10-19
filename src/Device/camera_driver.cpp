/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

#include "Device/camera_driver.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <sys/stat.h>
#include <sys/types.h>

#ifndef WOLIF_OFFLINE
#include "MvCameraControl.h"
#endif

#include "Error/error_manager.h"

namespace wolif {
namespace device {

CameraDriver* CameraDriver::s_instance_ = nullptr;

// ---------------------------------------------------------------------------
// Offline stub helpers (compiled in WOLIF_OFFLINE builds)
// ---------------------------------------------------------------------------
#ifdef WOLIF_OFFLINE
static void PublishOnlineStub() {
    wolif::event::DeviceOnlineEvent ev;
    ev.device = "vision";
    ev.ip = "127.0.0.1";
    wolif::event::EventBus::instance().publish(wolif::event::topic::kDeviceOnline, ev);
}
#endif

// ---------------------------------------------------------------------------
// Construction / destruction
// ---------------------------------------------------------------------------
CameraDriver::CameraDriver() {
    AddStrategy(std::make_shared<SemanticStrategy>());
    s_instance_ = this;
}

CameraDriver::~CameraDriver() {
    Close();
}

// ---------------------------------------------------------------------------
// IDeviceExt
// ---------------------------------------------------------------------------
bool CameraDriver::Open() {
#ifdef WOLIF_OFFLINE
    // Offline stub: pretend camera is online, no SDK calls.
    opened_ = true;
    device_name_ = "hikvision-stub";
    PublishOnlineStub();
    return true;
#else
    // Enumerate GigE + USB3 devices.
    MV_CC_DEVICE_INFO_LIST devList;
    std::memset(&devList, 0, sizeof(devList));
    int nRet = MV_CC_EnumDevices(MV_GIGE_DEVICE | MV_USB_DEVICE, &devList);
    if (nRet != MV_OK) {
        error::ErrorManager::Instance().deviceError(
            "vision", "enum devices failed: 0x" + std::to_string(nRet), 1);
        return false;
    }
    if (devList.nDeviceNum == 0) {
        error::ErrorManager::Instance().commError(
            "vision", "no Hikvision camera found on GigE/USB3", 2);
        return false;
    }

    // Open the first device.
    nRet = MV_CC_CreateHandle(&handle_, devList.pDeviceInfo[0]);
    if (nRet != MV_OK) {
        error::ErrorManager::Instance().deviceError(
            "vision", "CreateHandle failed: 0x" + std::to_string(nRet), 3);
        return false;
    }
    nRet = MV_CC_OpenDevice(handle_);
    if (nRet != MV_OK) {
        error::ErrorManager::Instance().deviceError(
            "vision", "OpenDevice failed: 0x" + std::to_string(nRet), 4);
        MV_CC_DestroyHandle(handle_);
        handle_ = nullptr;
        return false;
    }

    // Continuous grab (free-run) so Capture() can pull a frame on demand.
    MV_CC_SetEnumValue(handle_, "TriggerMode", 0);
    nRet = MV_CC_StartGrabbing(handle_);
    if (nRet != MV_OK) {
        error::ErrorManager::Instance().deviceError(
            "vision", "StartGrabbing failed: 0x" + std::to_string(nRet), 5);
        MV_CC_CloseDevice(handle_);
        MV_CC_DestroyHandle(handle_);
        handle_ = nullptr;
        return false;
    }

    opened_ = true;
    device_name_ = "hikvision-gige";

    wolif::event::DeviceOnlineEvent ev;
    ev.device = "vision";
    ev.ip = "192.168.1.64";  // TODO: read from config
    wolif::event::EventBus::instance().publish(wolif::event::topic::kDeviceOnline, ev);
    return true;
#endif
}

void CameraDriver::Close() {
    if (!opened_) return;

#ifndef WOLIF_OFFLINE
    if (handle_) {
        MV_CC_StopGrabbing(handle_);
        MV_CC_CloseDevice(handle_);
        MV_CC_DestroyHandle(handle_);
        handle_ = nullptr;
    }
#endif

    opened_ = false;
    wolif::event::DeviceOfflineEvent ev;
    ev.device = "vision";
    ev.reason = "user close";
    wolif::event::EventBus::instance().publish(wolif::event::topic::kDeviceOffline, ev);
}

// ---------------------------------------------------------------------------
// Capture
// ---------------------------------------------------------------------------
std::string CameraDriver::Capture(const std::string& save_dir) {
    if (!opened_) return "";

#ifdef WOLIF_OFFLINE
    // Stub: return a fake path, no SDK involved.
    frame_seq_++;
    return save_dir + "/capture_stub_" + std::to_string(frame_seq_) + ".bmp";
#else
    // Ensure output directory exists.
    ::mkdir(save_dir.c_str(), 0755);

    MV_FRAME_OUT frame;
    std::memset(&frame, 0, sizeof(frame));
    int nRet = MV_CC_GetImageBuffer(handle_, &frame, 1000);
    if (nRet != MV_OK) {
        error::ErrorManager::Instance().commError(
            "vision", "GetImageBuffer failed: 0x" + std::to_string(nRet), 10);
        return "";
    }

    // Build save path: <save_dir>/capture_<seq>.bmp
    frame_seq_++;
    std::string path = save_dir + "/capture_" + std::to_string(frame_seq_) + ".bmp";

    MV_CC_IMAGE img;
    std::memset(&img, 0, sizeof(img));
    img.enPixelType = frame.stFrameInfo.enPixelType;
    img.nWidth      = frame.stFrameInfo.nWidth;
    img.nHeight     = frame.stFrameInfo.nHeight;
    img.nImageLen   = frame.stFrameInfo.nFrameLen;
    img.pImageBuf   = frame.pBufAddr;

    MV_CC_SAVE_IMAGE_PARAM params;
    std::memset(&params, 0, sizeof(params));
    params.enImageType  = MV_Image_Bmp;
    params.iMethodValue  = 1;
    params.nQuality      = 99;

    nRet = MV_CC_SaveImageToFileEx2(handle_, &img, &params,
                                    const_cast<char*>(path.c_str()));
    MV_CC_FreeImageBuffer(handle_, &frame);

    if (nRet != MV_OK) {
        error::ErrorManager::Instance().deviceError(
            "vision", "SaveImageToFileEx2 failed: 0x" + std::to_string(nRet), 11);
        return "";
    }
    return path;
#endif
}

// ---------------------------------------------------------------------------
// IMethodProvider: register meta names into MethodRegistry
// ---------------------------------------------------------------------------
std::vector<MethodEntry>& CameraDriver::Methods() {
    static std::vector<MethodEntry> entries = {
        {
            "vision.capture",
            [](meta::MethodRegistry& reg) {
                reg.regist(
                    "vision.capture",
                    std::function<std::string()>([]() -> std::string {
                        auto* self = CameraDriver::Instance();
                        if (!self) return "";
                        return self->Capture("./captures");
                    }));
            }
        },
        {
            "vision.capture_offset",
            [](meta::MethodRegistry& reg) {
                reg.regist(
                    "vision.capture_offset",
                    std::function<bool(double&)>([](double& offset) -> bool {
                        offset = 0.0;
                        return true;
                    }));
            }
        },
    };
    return entries;
}

} // namespace device
} // namespace wolif
