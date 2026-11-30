/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

#include "Device/camera_driver.h"

//#include "config.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <sys/stat.h>
#include <sys/types.h>
#include <arpa/inet.h>

#ifndef WOLIF_OFFLINE
#include "MvCameraControl.h"
#endif

#include "Error/error_manager.h"
#include "cc_log.h"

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
    static bool s_inited = false;
    if(!s_inited){
        if(MV_CC_Initialize() != MV_OK){
            i_ErrorMgr.systemError("vision", "MV_CC_Initialize failed", true);
            return false;
        }
        s_inited = true;
    }
    if(!OpenFirstCamera()) {
        // 相机暂未检测到（未上电 / 未接网线 / GigE 网段不通）：方法已注册，
        // 后台每 2s 重试，插上相机后自动 Open 并启动取帧，无需重启进程。
        reconnect_ = true;
        running_ = true;
        watchdog_ = std::thread(&CameraDriver::WatchdogLoop, this);
        return false;
    }

    running_ = true;
    watchdog_ = std::thread(&CameraDriver::WatchdogLoop, this);
    grab_thread_ = std::thread(&CameraDriver::GrabLoop, this);
    return true;
#endif
}

void CameraDriver::Close() {
    running_ = false;
    if(watchdog_.joinable()) watchdog_.join();
    if(grab_thread_.joinable()) grab_thread_.join();
    if(!opened_) return;
    HandleOffline("user close");
}

// ---------------------------------------------------------------------------
// Capture
// ---------------------------------------------------------------------------
std::string CameraDriver::Capture(const std::string& save_dir) {
    // 设备不在线：运行离线方法（可插拔，默认返回 stub 路径；不返回空串）
    if(!opened_) return CaptureOffline(save_dir);
#ifdef WOLIF_OFFLINE
    return CaptureOffline(save_dir);                 // 离线编译：同样走离线方法
#else
    ::mkdir(save_dir.c_str(), 0755);

    MV_FRAME_OUT frame;
    std::memset(&frame, 0, sizeof(frame));
    int nRet = MV_CC_GetImageBuffer(handle_, &frame, 1000);
    if(nRet != MV_OK){
        i_ErrorMgr.commError("vision", " GetImageBuffer failed: 0x" + std::to_string(nRet), 10);
        return "";
    }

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
    std::memset(&params, 0 ,sizeof(params));
    params.enImageType  = MV_Image_Bmp;
    params.iMethodValue = 1;
    params.nQuality     = 99;

    nRet = MV_CC_SaveImageToFileEx2(handle_, &img, &params, const_cast<char*>(path.c_str()));
    MV_CC_FreeImageBuffer(handle_, &frame);

    if(nRet != MV_OK){
        i_ErrorMgr.deviceError("vision", "SaveImageToFileEx2 failed : 0x" + std::to_string(nRet), 11);
        return "";
    }
    return path;
#endif
}

#ifndef WOLIF_OFFLINE
bool CameraDriver::OpenFirstCamera()
{
    std::lock_guard<std::mutex> lk(sdk_mtx_);
    MV_CC_DEVICE_INFO_LIST devList;
    std::memset(&devList, 0, sizeof(devList));
    int nRet = MV_CC_EnumDevices(MV_GIGE_DEVICE | MV_USB_DEVICE | MV_GENTL_CAMERALINK_DEVICE | MV_GENTL_CXP_DEVICE | MV_GENTL_XOF_DEVICE, &devList);
    if(nRet != MV_OK){
        i_ErrorMgr.deviceError(
            "vision","enum devices failed: 0x" + std::to_string(nRet), 1);
        return false;
    }
    if(devList.nDeviceNum == 0) {
        i_ErrorMgr.deviceError(
            "vision", "no Hikvision camera found on GigE/USB3", 2
        );
        return false;
    }

    nRet = MV_CC_CreateHandle(&handle_, devList.pDeviceInfo[0]);
    if(nRet != MV_OK){
        i_ErrorMgr.deviceError("vision", "CreateHandle failed: 0x" + std::to_string(nRet), 3);
        return false;
    }

    nRet = MV_CC_OpenDevice(handle_);
    if(nRet != MV_OK){
        i_ErrorMgr.deviceError(
            "vision", "OpenDevice failed: 0x" + std::to_string(nRet), 4
        );
        MV_CC_DestroyHandle(handle_);
        handle_ = nullptr;
        return false;
    }

    nRet = MV_CC_RegisterExceptionCallBack(handle_, &CameraDriver::OnException, this);
    if(nRet != MV_OK){
        i_ErrorMgr.deviceError(
            "vision", "RegisterExceptionCallBack failed: 0x" + std::to_string(nRet), 5
        );
    }

    MV_CC_SetEnumValue(handle_, "TriggerMode", 0);

    MV_CC_SetImageNodeNum(handle_, 4);
    MV_CC_SetGrabStrategy(handle_, MV_GrabStrategy_UpcomingImage);

    nRet = MV_CC_StartGrabbing(handle_);
    if(nRet != MV_OK){
        i_ErrorMgr.deviceError(
            "vision", "StartGrabbing failed: 0x" + std::to_string(nRet), 6
        );
        MV_CC_CloseDevice(handle_);
        MV_CC_DestroyHandle(handle_);
        handle_ = nullptr;
        return false;
    }

    opened_ = true;
    reconnect_ = false;
    device_name_ = "hikvision";

    std::string ip;
    if (devList.pDeviceInfo[0]->nTLayerType & MV_GIGE_DEVICE) {
        auto& g = devList.pDeviceInfo[0]->SpecialInfo.stGigEInfo;
        unsigned long host_ip = ntohl(g.nCurrentIp);
        unsigned char* p = reinterpret_cast<unsigned char*>(&host_ip);
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%d.%d.%d.%d",
                      p[0], p[1], p[2], p[3]);
        ip = buf;
    } else {
        ip = "usb3";
    }

    wolif::event::DeviceOnlineEvent ev;
    ev.device = "vision";
    ev.ip = ip;
    i_Event_Bus.publish(wolif::event::topic::kDeviceOnline, ev);
    return true;
}

void CameraDriver::HandleOffline(const std::string &reason)
{
    {
        std::lock_guard<std::mutex> lk(sdk_mtx_);
        if(handle_){
            MV_CC_StopGrabbing(handle_);
            MV_CC_CloseDevice(handle_);
            MV_CC_DestroyHandle(handle_);
            handle_ = nullptr;
        }
    }
    opened_ = false;
    wolif::event::DeviceOfflineEvent ev;
    ev.device = "vision";
    ev.reason = reason;
    i_Event_Bus.publish(wolif::event::topic::kDeviceOffline, ev);
    if(running_) reconnect_ = true;
}

void CameraDriver::WatchdogLoop()
{
    using namespace std::chrono_literals;
    while(running_) {
        std::this_thread::sleep_for(2s);
        if (!running_) break;
        if (reconnect_ && !opened_) {
            // 设备重新插上了？尝试打开（内部会重发 Online 事件）
            if (OpenFirstCamera()) {
                CC::Log::Info("[camera] reconnected successfully");
                // 初始 Open 失败（无取帧线程）时，重连成功后要补上取帧线程
                if (!grab_thread_.joinable()) {
                    grab_thread_ = std::thread(&CameraDriver::GrabLoop, this);
                }
            }
        }
    }
}

void CameraDriver::GrabLoop()
{
    using namespace std::chrono_literals;
    while(running_) {
        if(!opened_) { std::this_thread::sleep_for(50ms); continue; }

        MV_FRAME_OUT frame;
        std::memset(&frame, 0, sizeof(frame));
        int nRet;
        uint32_t w = 0, h = 0, pt = 0, len = 0;
        std::shared_ptr<std::vector<uint8_t>> buf;
        {
            std::lock_guard<std::mutex> lk(sdk_mtx_);
            if(!opened_ || !handle_) continue;   // reconnect in progress
            nRet = MV_CC_GetImageBuffer(handle_, &frame, 500);
            if(nRet != MV_OK) {
                std::this_thread::sleep_for(10ms);   // timeout / transient: retry
                continue;
            }
            w   = frame.stFrameInfo.nWidth;
            h   = frame.stFrameInfo.nHeight;
            pt  = frame.stFrameInfo.enPixelType;
            len = frame.stFrameInfo.nFrameLen;
            static int dbg_cnt = 0;
            if (++dbg_cnt % 30 == 1) {
                CC::Log::Debug("[GrabLoop] got frame: {}x{} type={} len={}", w, h, pt, len);
            }
            const uint8_t* p = static_cast<const uint8_t*>(frame.pBufAddr);
            // Copy SDK buffer into a shared in-memory payload (no disk IO).
            buf = std::make_shared<std::vector<uint8_t>>(p, p + len);
            MV_CC_FreeImageBuffer(handle_, &frame);
        }

        wolif::event::CameraFrameEvent ev;
        ev.device = "vision";
        ev.seq = ++frame_seq_;
        ev.width = w;
        ev.height = h;
        ev.pixel_type = pt;
        ev.stride = h ? len / h : len;
        ev.data = std::move(buf);
        i_Event_Bus.publish(wolif::event::topic::kCameraFrame, ev);
    }
}

void CameraDriver::OnException(unsigned int nMsgType, void *pUser)
{
    auto* self = static_cast<CameraDriver*>(pUser);
    if(!self) return;
    i_ErrorMgr.deviceError(
        "vision", "camera disconnected, msg=0x" + std::to_string(nMsgType), 20
    );
    self->HandleOffline("disconnected 0x" + std::to_string(nMsgType));
}
#endif
// ---------------------------------------------------------------------------
// Offline capture: runtime fallback when the device is not opened.
// Replaceable via SetOfflineCapture; default returns a stub save path.
// ---------------------------------------------------------------------------
std::string CameraDriver::CaptureOffline(const std::string& save_dir) {
    if (offline_capture_) return offline_capture_(save_dir);   // 可插拔注入
    frame_seq_++;
    std::string path = save_dir + "/capture_offline_" + std::to_string(frame_seq_) + ".bmp";
    CC::Log::Debug("[camera] offline capture (device not opened): {}", path);
    return path;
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
#ifdef WOLIF_INFERENCE
                        // 【改造⑥】预留：接 AsyncVisionPipeline
                        //   1. GetOneFrameTimeout 取一帧
                        //   2. ConvertPixelTypeEx 转 BGR8 → cv::Mat
                        //   3. g_vision->submit(mat); g_vision->try_get(result)
                        //   4. offset = result.offset;
                        offset = 0.0;   // 框架进主工程前，先占位
#else
                        offset = 0.0;   // 未开推理开关：等价 stub / TCP 外部服务器
#endif
                        return true;
                    }));
            }
        },
    };
    return entries;
}


} // namespace device
} // namespace wolif
