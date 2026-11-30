/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

#include "Device/srlink_driver.h"

#include <atomic>
#include <chrono>
#include <iostream>
#include <thread>
#include <tuple>
#include <vector>

#include "Method/meta.h"
#include "Device/srlink_online.h"
#include "Device/srlink_measure.h"
#include "Event/events.h"
#include "Event/event_bus.h"
#include "Error/error_manager.h"
#include "Config/AppConfig.h"
// 分层约束：驱动只见 error_manager 与事件总线，不引用物料层（Recipe/*）。
// 物料层通过订阅 srlink.profile.read 事件完成事务提交。

namespace wolif {
namespace device {
namespace {

// ── 相机 IP 解析：显式传入优先；否则取 AppConfig(Srlink.ip)；缺省为深视默认 ──
std::string ResolveSrlIp(const std::string& explicit_ip)
{
    if (!explicit_ip.empty()) return explicit_ip;
    try {
        auto snap = wolif::config::AppConfig::Instance().snapshot();
        if (!snap.srlink.ip.empty()) return snap.srlink.ip;
    } catch (...) {
        // AppConfig 未加载/无配置：走深视默认 IP
    }
    return "192.168.0.10";
}

// ── 事件广播（对齐 camera_driver 风格：设备 online/offline + 状态迁移）──
void PublishSrlOnline(const std::string& ip)
{
    wolif::event::DeviceOnlineEvent ev;
    ev.device = "srlink";
    ev.ip = ip;
    wolif::event::EventBus::instance().publish(wolif::event::topic::kDeviceOnline, ev);
}
void PublishSrlOffline(const std::string& reason)
{
    wolif::event::DeviceOfflineEvent ev;
    ev.device = "srlink";
    ev.reason = reason;
    wolif::event::EventBus::instance().publish(wolif::event::topic::kDeviceOffline, ev);
}
void PublishSrlState(const std::string& state, const std::string& detail = "")
{
    wolif::event::DeviceStateEvent ev;
    ev.device = "srlink";
    ev.state = state;
    ev.detail = detail;
    wolif::event::EventBus::instance().publish(wolif::event::topic::kDeviceState, ev);
}

// 确保在线相机已就绪（懒初始化：首次调用时打开 + 无限模式 StartScan）。
// 返回 0=就绪，-1=打开失败，-2=启动失败。成功广播 online，失败走异常管理。
int EnsureOnline(const std::string& ip)
{
    auto& cam = SrOnlineCamera::Instance();
    if (cam.IsOpened()) return 0;
    if (cam.Open(ip, 0, 2000) != 0) {
        i_ErrorMgr.deviceError("srlink", "Open failed: " + ip, 30);
        PublishSrlState("error", "open failed " + ip);
        return -1;
    }
    SrOnlineCamera::ScanParams p;
    p.triggerMode = 0;       // 连续测量
    p.callbackRows = 1000;   // 单次回调行数
    p.scanLines = 0;         // 0 = 无限行
    p.deviceId = 0;
    if (cam.StartScan(p) != 0) {
        i_ErrorMgr.deviceError("srlink", "StartScan failed", 31);
        PublishSrlState("error", "start scan failed");
        return -2;
    }
    PublishSrlOnline(ip);
    PublishSrlState("online", ip);
    return 0;
}

// 取最新一行 → 构造单行 ScanFrame（保持旧 GetLink 单条轮廓语义）。
bool FetchLatestFrame(ScanFrame& f)
{
    std::vector<int> row;
    unsigned int enc = 0;
    if (!SrOnlineCamera::Instance().GetLatestRow(row, enc)) return false;
    f.width = (int)row.size();
    f.rows = 1;
    f.profile = std::move(row);
    f.encoder.push_back(enc);
    return true;
}

// ── 离线测量回退（设备不在线时运行；语义与 StubSrlinkDriver 一致，可插拔）──
std::tuple<int, int> OfflineMeasurePosition(std::vector<int>& data, std::vector<int>& usedata)
{
    data.clear(); usedata.clear();
    data.push_back(100); usedata.push_back(100);          // 模拟数据
    return std::make_tuple(0, 1);                          // 0=成功, 位置=1
}std::tuple<int, std::vector<double>> OfflineMeasureErrorCorrection(std::vector<int>& data, std::vector<int>& usedata)
{
    data.clear(); usedata.clear();
    data.push_back(100); usedata.push_back(100);
    std::vector<double> pos{0.0, 0.0, 0.0, 1.0, 1.0, 1.0};
    return std::make_tuple(0, std::move(pos));
}
std::tuple<int, double> OfflineMeasureHigh(std::vector<int>& data, std::vector<int>& usedata)
{
    data.clear(); usedata.clear();
    data.push_back(100); usedata.push_back(100);
    return std::make_tuple(0, 0.0);
}

// ── 单条模式离线回退：设备不在线时返回模拟原始轮廓 ──
// 与在线路径同一返回值形状（0, 原始 heightdata），无后处理。
std::tuple<int, std::vector<int>> OfflineMeasureProfile(std::vector<int>& data, std::vector<int>& usedata)
{
    data.clear(); usedata.clear();
    const int width = 256;   // 模拟 256 列
    std::vector<int> hd((size_t)width, SrOnlineCamera::InvalidData);
    for (int i = 0; i < width; ++i) hd[(size_t)i] = 1000 + (int)(50.0 * std::sin(i * 0.05));  // 模拟正弦轮廓
    data = hd;
    return std::make_tuple(0, std::move(hd));
}

// ── 单条模式测量（srlink.get.single）────────────────────────────
// 连接保持复用（由 SrOnlineCamera::AcquireSingleLink 统一协调单条/批处理）：
// 开启过且未关闭 → 不重复开启；开启后下线（断开类错误码）→ 复位并重新开启。
// 与批处理模式互斥（-983）；相机在 EdgeImaging 设为 2.5D/单条模式时批处理
// 不可用，此接口可用。

// 断开类错误码：开启后下线了才需要重新开启
bool SingleLinkDown(int ret)
{
    return ret == SR7IF_ERROR_CLOSED ||          // 接口关闭不可用
           ret == SR7IF_ERROR_CAMERA_NOT_ONLINE || // 相机（传感头）不在线
           ret == SR7IF_ERROR_ABORT;             // 连接被终止/中断
}

// ── 单条模式测量（srlink.get.single）────────────────────────────
// 连接保持复用（由 SrOnlineCamera::AcquireSingleLink 统一协调单条/批处理）：
// 开启过且未关闭 → 不重复开启；开启后下线（断开类错误码）→ 复位并重新开启。
// 与批处理模式互斥（-983）；相机在 EdgeImaging 设为 2.5D/单条模式时批处理
// 不可用，此接口可用。
//
// 数据链（无后处理，机制/流程分层）：
//   读到原始 heightdata（含 InvalidData，是什么存什么）
//   -> 发布 SrlProfileReadEvent（只读共享缓冲；seq 由物料层分配）
// 之后的事务提交（开启会话 → 线程池写 CSV → 提交 → COW 快照）是物料层的事，
// 由 ProfileMaterial 订阅 srlink.profile.read 完成——驱动不感知物料层，只见
// 事件总线与 error_manager。
// 返回 (0, 原始 heightdata)；旧的「有效点收集 + 前 4/5 均值 + out_pos」已按
// 需求删除，mapcoeff/mapcoeffinit 不再参与计算。

std::tuple<int, std::vector<int>> SingleModeMeasure(const std::string& ip,
                                                    double mapcoeff, double mapcoeffinit,
                                                    std::vector<int>& data, std::vector<int>& usedata)
{
    (void)mapcoeff; (void)mapcoeffinit;   // 后处理已删除，标定系数不再使用
    data.clear(); usedata.clear();
    auto& cam = SrOnlineCamera::Instance();
    const unsigned int dev = cam.DeviceId();     // 用实际打开连接的 device id（非硬编码 0）

    // SR7IF_GetSingleProfile 在一条连接上只能成功调用一次：第二次调用返回
    // -983（当前处理函数与设置的批处理模式有冲突）。每次单条测量前彻底
    // 关闭连接（停止测量 + 关闭通信 + 释放缓冲），再重新建立，重置 SDK/
    // 设备会话状态。重开与配置读写之间留就绪时间，避免落在连接建立瞬间。
    cam.ResetConnection();
    std::this_thread::sleep_for(std::chrono::milliseconds(500));

    int ret = cam.AcquireSingleLink(ip);         // 重新建立连接
    if (ret != 0) return std::make_tuple(ret, std::vector<int>());
    std::this_thread::sleep_for(std::chrono::milliseconds(300));   // 连接建立后设备就绪

    // ── 单条取帧（GetSingleProfile 路径，用户实测可连续重复）────────
    // 早期版本尝试读/写「批处理测量开关」（Category 0x00 / Item 0x03）——
    // 实测该地址读值不稳定（256/-255，非 0/1），不是批处理开关，写入反而
    // 破坏配置把设备弄进批处理。删光全部 SetSetting/GetSetting 后，仅「重开
    // 连接 + StopMeasure + GetSingleProfile」即可连续单条（用户实测通过）。
    // 批处理 API 路径（StartMeasure+GetProfileData）实测不可用，已回滚。
    SR7IF_StopMeasure(dev);   // 确保重开后没有批处理程序在跑

    auto fetchOneProfile = [&](std::vector<int>& hd, std::vector<unsigned int>& enc) -> int {
        for (int attempt = 0; attempt < 2; ++attempt) {
            int r = SR7IF_GetSingleProfile(dev, hd.data(), enc.data());
            if (r != 0) {
                if (r == SR7IF_ERROR_MODE && attempt == 0) {
                    std::cout << "[SrlSingle] rc=" << r << " mode conflict -> stop+retry" << std::endl;
                    SR7IF_StopMeasure(dev);
                    std::this_thread::sleep_for(std::chrono::milliseconds(300));
                    continue;
                }
                return r;
            }
            for (size_t i = 0; i < hd.size(); ++i)
                if (hd[i] != SrOnlineCamera::InvalidData) return 0;   // 有有效数据
            return SR7IF_ERROR_MODE;                                  // 全无效 → 模式冲突
        }
        return SR7IF_ERROR_MODE;
    };

    int width = SR7IF_ProfileDataWidth(dev, nullptr);
    if (width <= 0) {
        cam.ReleaseSingleLink();
        return std::make_tuple(SR7IF_ERROR_PARAMETER, std::vector<int>());
    }

    std::vector<int> heightdata((size_t)width, SrOnlineCamera::InvalidData);
    std::vector<unsigned int> encoderdata((size_t)width);
    ret = fetchOneProfile(heightdata, encoderdata);
    if (ret != 0) {
        if (SingleLinkDown(ret)) {
            // 开启后下线：复位状态 → 重新开启 → 重取一帧（自愈）
            cam.ReleaseSingleLink();
            ret = cam.AcquireSingleLink(ip);
            if (ret != 0) return std::make_tuple(ret, std::vector<int>());
            width = SR7IF_ProfileDataWidth(dev, nullptr);
            if (width <= 0) {
                cam.ReleaseSingleLink();
                return std::make_tuple(SR7IF_ERROR_PARAMETER, std::vector<int>());
            }
            heightdata.assign((size_t)width, SrOnlineCamera::InvalidData);
            encoderdata.resize((size_t)width);
            ret = fetchOneProfile(heightdata, encoderdata);
            if (ret != 0) return std::make_tuple(ret, std::vector<int>());
        } else {
            return std::make_tuple(ret, std::vector<int>());   // 非断开类错误（如 -983 模式冲突）原样上报
        }
    }

    // ---- 数据链（机制/流程分层）：驱动只负责 取帧 → 发布数据事件 ----
    // 事务提交（开启会话 → 线程池写 CSV → 提交 → COW 快照）全部由物料层
    // （ProfileMaterial，订阅 srlink.profile.read）通过事件总线完成，驱动
    // 不感知物料层，错误统一走 error_manager / 事件总线。
    {
        const double xPitch = cam.XPitch();      // 每行的间距（X 方向 mm/列）

        // 读到数据 → 发布事件（共享只读缓冲，路径上无拷贝）
        auto raw = std::make_shared<const std::vector<int>>(heightdata);
        // X 坐标（mm，居中对称，与前端画布布局一致）：pitch*i - pitch*width/2
        std::vector<double> xd_vec;
        xd_vec.reserve((size_t)width);
        for (int i = 0; i < width; ++i) {
            xd_vec.push_back(xPitch * (double)i - xPitch * (double)width * 0.5);
        }
        auto xd = std::make_shared<const std::vector<double>>(std::move(xd_vec));
        wolif::event::SrlProfileReadEvent ev;
        ev.device = "srlink";
        ev.width = (uint32_t)width;
        ev.x_pitch = xPitch;
        ev.heightdata = raw;
        ev.xdata = xd;
        wolif::event::EventBus::instance().publish(wolif::event::topic::kSrlProfileRead, ev);
    }

    data = heightdata;                           // 原始轮廓透传调用方（含 InvalidData）
    PublishSrlState("online", "single measure ok");
    // 连接保持复用：不 CommClose，下次直接取帧
    return std::make_tuple(0, std::move(heightdata));
}

}  // namespace

// ── 生命周期 ─────────────────────────────────────────────
// 构造：绑定 SemanticStrategy，解析线扫控制器 IP，订阅 UI 操作请求。
SrlinkDriver::SrlinkDriver(std::string ip)
    : ip_(ResolveSrlIp(std::move(ip)))
{
    AddStrategy(std::make_shared<SemanticStrategy>());

    // 前后端松耦合：UI 不再直接查询 MethodRegistry，而是发布 srlink.req；
    // 驱动在此订阅请求，调用自身注册的方法，再回发 srlink.resp。
    sub_srl_req_ = wolif::event::EventBus::instance().subscribe<wolif::event::SrlRequestEvent>(
        wolif::event::SrlRequestEvent::kTopic,
        [this](const wolif::event::SrlRequestEvent& e) { HandleSrlRequest(e); });
}

// ── srlink.req 请求分发：执行注册方法 → 回发 srlink.resp ──
// 统一走 MethodRegistry（stub 与在线驱动各注册自己的实现），设备语义文案
// （-982/-983/-987 等）由驱动生成，UI 只负责展示，不感知设备细节。
void SrlinkDriver::HandleSrlRequest(const wolif::event::SrlRequestEvent& req)
{
    auto& bus = wolif::event::EventBus::instance();
    auto& reg = wolif::meta::MethodRegistry::instance();

    wolif::event::SrlResponseEvent resp;
    resp.action = req.action;

    if (req.action == "open") {
        auto fn = reg.look_up<int(std::string, int, int)>(meta::kSrlOnlineOpen);
        if (!fn) { resp.message = "srlink.online.open 未注册（设备离线？）"; bus.publish(wolif::event::topic::kSrlResp, resp); return; }
        const int rc = fn(req.ip, req.device_id, req.timeout_ms);
        resp.rc = rc; resp.ok = (rc == 0);
        resp.message = rc == 0 ? "连接成功（已进入连续扫描）"
                               : "连接失败 rc=" + std::to_string(rc);
    } else if (req.action == "start") {
        auto fn = reg.look_up<int(int, int, int, int)>(meta::kSrlOnlineStart);
        if (!fn) { resp.message = "srlink.online.start 未注册（设备离线？）"; bus.publish(wolif::event::topic::kSrlResp, resp); return; }
        const int rc = fn(0 /*连续*/, 1000 /*回调行数*/, 0 /*无限行*/, req.device_id);
        resp.rc = rc; resp.ok = (rc == 0);
        resp.message = rc == 0 ? "已开始扫描" : "开始扫描失败 rc=" + std::to_string(rc);
    } else if (req.action == "stop") {
        auto fn = reg.look_up<int(int)>(meta::kSrlOnlineStop);
        if (!fn) { resp.message = "srlink.online.stop 未注册（设备离线？）"; bus.publish(wolif::event::topic::kSrlResp, resp); return; }
        const int rc = fn(req.device_id);
        resp.rc = rc; resp.ok = (rc == 0);
        resp.message = rc == 0 ? "已停止" : "停止失败 rc=" + std::to_string(rc);
    } else if (req.action == "close") {
        auto fn = reg.look_up<void(int)>(meta::kSrlOnlineClose);
        if (!fn) { resp.message = "srlink.online.close 未注册（设备离线？）"; bus.publish(wolif::event::topic::kSrlResp, resp); return; }
        fn(req.device_id);
        resp.ok = true;
        resp.message = "已断开";
    } else if (req.action == "status") {
        auto fn = reg.look_up<bool(int)>(meta::kSrlOnlineStatus);
        if (!fn) { resp.message = "srlink.online.status 未注册（设备离线？）"; bus.publish(wolif::event::topic::kSrlResp, resp); return; }
        resp.ok = true;
        resp.online = fn(req.device_id);
        resp.message = resp.online ? "相机在线" : "相机离线";
    } else if (req.action == "measure") {
        auto fn = reg.look_up<std::tuple<int, int>(
            std::string, double, double, std::vector<int>&, std::vector<int>&)>(meta::kSrlGetLink);
        if (!fn) { resp.message = "srlink.get.link 未注册（设备离线？）"; bus.publish(wolif::event::topic::kSrlResp, resp); return; }
        std::vector<int> data, usedata;
        auto r = fn(req.ip, req.map_coeff, req.map_coeff_init, data, usedata);
        resp.rc = std::get<0>(r); resp.ok = (resp.rc == 0);
        resp.pos = std::get<1>(r); resp.count = (int)data.size();
        resp.message = resp.ok ? "测量成功：位置=" + std::to_string(resp.pos) +
                                    " 数据点数=" + std::to_string(resp.count)
                               : "测量失败 rc=" + std::to_string(resp.rc);
    } else if (req.action == "single") {
        auto fn = reg.look_up<std::tuple<int, std::vector<int>>(
            std::string, double, double, std::vector<int>&, std::vector<int>&)>(meta::kSrlGetSingle);
        if (!fn) { resp.message = "srlink.get.single 未注册（设备离线？）"; bus.publish(wolif::event::topic::kSrlResp, resp); return; }
        std::vector<int> data, usedata;
        auto r = fn(req.ip, req.map_coeff, req.map_coeff_init, data, usedata);
        resp.rc = std::get<0>(r); resp.ok = (resp.rc == 0);
        resp.count = (int)std::get<1>(r).size();
        if (resp.ok) {
            // 驱动只负责取帧+发布事件（srlink.profile.read）；落盘由物料层异步完成。
            resp.message = "单条测量成功：点数=" + std::to_string(resp.count) +
                           "（原始 heightdata，含无效点）";
        } else if (resp.rc == -983) {
            resp.message = "单条测量失败 rc=-983（相机处于批处理模式：请用「开始扫描 + 测量」，或将相机切为单条/2.5D 模式）";
        } else if (resp.rc == -987) {
            resp.message = "单条测量失败 rc=-987（连接已存在（已复用），请重试）";
        } else if (resp.rc == -982) {
            resp.message = "单条测量失败 rc=-982（相机不在线，检查控制器与相机接线）";
        } else {
            resp.message = "单条测量失败 rc=" + std::to_string(resp.rc) + "（请检查连接与相机状态）";
        }
    } else if (req.action == "switch_program") {
        auto fn = reg.look_up<std::tuple<int, int>(std::string, int)>(meta::kSrlSwitchProgram);
        if (!fn) { resp.message = "srlink.switch_program 未注册（设备离线？）"; bus.publish(wolif::event::topic::kSrlResp, resp); return; }
        auto r = fn(req.ip, req.program);
        resp.rc = std::get<0>(r); resp.ok = (resp.rc == 0);
        resp.program_no = std::get<1>(r);
        if (resp.ok) {
            resp.message = resp.program_no >= 0
                               ? "切换成功：当前配方号=" + std::to_string(resp.program_no)
                               : "切换成功（读取当前配方号失败，未知）";
        } else if (resp.rc == -987) {
            resp.message = "切换配方失败 rc=-987（连接已存在（已复用），请重试）";
        } else if (resp.rc == -982) {
            resp.message = "切换配方失败 rc=-982（相机不在线，检查控制器与相机接线）";
        } else {
            resp.message = "切换配方失败 rc=" + std::to_string(resp.rc) + "（请检查连接与配方号（0-63））";
        }
    } else if (req.action == "probe_program") {
        auto fn = reg.look_up<std::tuple<int, int>(std::string)>(meta::kSrlProbeProgram);
        if (!fn) { resp.message = "srlink.probe_program 未注册（设备离线？）"; bus.publish(wolif::event::topic::kSrlResp, resp); return; }
        auto r = fn(req.ip);
        resp.rc = std::get<0>(r); resp.ok = (resp.rc == 0);
        resp.program_no = std::get<1>(r);
        if (resp.ok) {
            resp.message = "单条可用配方 = " + std::to_string(resp.program_no) +
                           "（已切到该配方，可直接「单条测量」）";
        } else if (resp.rc == -982) {
            resp.message = "探测配方失败 rc=-982（相机不在线，检查控制器与相机接线）";
        } else {
            resp.message = "探测配方失败 rc=" + std::to_string(resp.rc) +
                           "（未找到能出单条数据的配方（确认已连接，且 EdgeImaging 里至少有一个 2.5D 配方））";
        }
    } else {
        resp.message = "未知操作: " + req.action;
    }

    bus.publish(wolif::event::topic::kSrlResp, resp);
}

// IDeviceExt::Open()：应用类开启（DeviceManager::InitAll）时即建立连接。
// 成功广播 DeviceOnline + DeviceState("online")；失败返回 false（记录 last_failed_），
// 方法已注册，测量方法随后会经 EnsureOnline 幂等重试并回退离线测量。
bool SrlinkDriver::Open()
{
    if (EnsureOnline(ip_) != 0) return false;
    return true;
}

std::vector<MethodEntry>& SrlinkDriver::Methods() {
    static std::vector<MethodEntry> ret = {
        // srlink.get.link —— 位置测量（原 GetLink 语义，实现换 srlink_measure）
        {meta::kSrlGetLink, [](meta::MethodRegistry& reg) {
            reg.regist(meta::kSrlGetLink,
                std::function<std::tuple<int, int>(
                    std::string, double, double, std::vector<int>&, std::vector<int>&)>(
                    [](std::string ip, double mc, double mi,
                       std::vector<int>& data, std::vector<int>& usedata) {
                        if (EnsureOnline(ip) != 0) { PublishSrlState("degraded", "offline measurement fallback"); return OfflineMeasurePosition(data, usedata); }  // 设备不在线 → 离线测量
                        ScanFrame f;
                        if (!FetchLatestFrame(f)) { PublishSrlState("degraded", "no frame, offline fallback"); return OfflineMeasurePosition(data, usedata); }
                        auto r = MeasurePosition(f, mc, mi, data, usedata);
                        if (std::get<0>(r) != 0) i_ErrorMgr.deviceError("srlink", "MeasurePosition failed", std::get<0>(r));
                        return r;
                    }));
        }},
        // srlink.get.link_error_correction —— 误差校正（原 GetLinkForErrorCorrection 语义）
        {meta::kSrlGetLinkErrorCorrection, [](meta::MethodRegistry& reg) {
            reg.regist(meta::kSrlGetLinkErrorCorrection,
                std::function<std::tuple<int, std::vector<double>>(
                    std::string, std::vector<int>&, std::vector<int>&)>(
                    [](std::string ip, std::vector<int>& data, std::vector<int>& usedata) {
                        if (EnsureOnline(ip) != 0) { PublishSrlState("degraded", "offline measurement fallback"); return OfflineMeasureErrorCorrection(data, usedata); }  // 设备不在线 → 离线测量
                        ScanFrame f;
                        if (!FetchLatestFrame(f)) { PublishSrlState("degraded", "no frame, offline fallback"); return OfflineMeasureErrorCorrection(data, usedata); }
                        auto r = MeasureErrorCorrection(f, data, usedata);
                        if (std::get<0>(r) != 0) i_ErrorMgr.deviceError("srlink", "MeasureErrorCorrection failed", std::get<0>(r));
                        return r;
                    }));
        }},
        // srlink.get.link_high —— 台阶高度（原 GetLinkForHigh 语义）
        {meta::kSrlGetLinkHigh, [](meta::MethodRegistry& reg) {
            reg.regist(meta::kSrlGetLinkHigh,
                std::function<std::tuple<int, double>(
                    std::string, std::vector<int>&, std::vector<int>&)>(
                    [](std::string ip, std::vector<int>& data, std::vector<int>& usedata) {
                        if (EnsureOnline(ip) != 0) { PublishSrlState("degraded", "offline measurement fallback"); return OfflineMeasureHigh(data, usedata); }  // 设备不在线 → 离线测量
                        ScanFrame f;
                        if (!FetchLatestFrame(f)) { PublishSrlState("degraded", "no frame, offline fallback"); return OfflineMeasureHigh(data, usedata); }
                        auto r = MeasureHigh(f, data, usedata);
                        if (std::get<0>(r) != 0) i_ErrorMgr.deviceError("srlink", "MeasureHigh failed", std::get<0>(r));
                        return r;
                    }));
        }},
        // srlink.get.single —— 单条模式测量（自包含，与批处理互斥；相机 2.5D/单条模式时使用）
        // 返回 {返回码, 原始 heightdata（含 InvalidData，无后处理）}
        {meta::kSrlGetSingle, [](meta::MethodRegistry& reg) {
            reg.regist(meta::kSrlGetSingle,
                std::function<std::tuple<int, std::vector<int>>(
                    std::string, double, double, std::vector<int>&, std::vector<int>&)>(
                    [](std::string ip, double mc, double mi,
                       std::vector<int>& data, std::vector<int>& usedata) {
                        auto r = SingleModeMeasure(ip, mc, mi, data, usedata);
                        const int rc = std::get<0>(r);
                        if (rc != 0) {
                            i_ErrorMgr.deviceError("srlink", "SingleModeMeasure failed", rc);
                            PublishSrlState("degraded", "single measure failed");
                            if (rc == SR7IF_ERROR_MODE) return r;   // 模式冲突：如实上报，不回退模拟值
                            if (rc == -1) return r;                 // 持久化失败：原始数据仍有效，如实上报
                            return OfflineMeasureProfile(data, usedata);  // 连接类失败 → 离线测量回退
                        }
                        PublishSrlState("online", "single measure ok");
                        return r;
                    }));
        }},
        // srlink.switch_program —— 切换相机配方（如切到 2.5D/单条模式配方）。
        // 返回 {返回码, 切换后当前配方号}；重启后配方号不保存（SDK 语义）。
        {meta::kSrlSwitchProgram, [](meta::MethodRegistry& reg) {
            reg.regist(meta::kSrlSwitchProgram,
                std::function<std::tuple<int, int>(std::string, int)>(
                    [](std::string ip, int programNo) {
                        if (programNo < 0 || programNo > 63) return std::make_tuple(SR7IF_ERROR_PARAMETER, -1);
                        auto& cam = SrOnlineCamera::Instance();
                        const unsigned int dev = cam.DeviceId();
                        int ret = cam.AcquireSingleLink(ip);        // 复用连接（未开启才建立）
                        if (ret != 0) return std::make_tuple(ret, -1);
                        ret = SR7IF_SwitchProgram(dev, programNo);
                        if (ret != 0 && SingleLinkDown(ret)) {      // 下线 → 重连再试一次
                            cam.ReleaseSingleLink();
                            ret = cam.AcquireSingleLink(ip);
                            if (ret != 0) return std::make_tuple(ret, -1);
                            ret = SR7IF_SwitchProgram(dev, programNo);
                        }
                        if (ret != 0) {
                            i_ErrorMgr.deviceError("srlink", "SwitchProgram failed", ret);
                            PublishSrlState("degraded", "switch program failed");
                            return std::make_tuple(ret, -1);
                        }
                        int cur = -1;
                        if (SR7IF_GetActivityProgramNo(dev, &cur) != 0) cur = -1;  // 读当前配方号
                        PublishSrlState("online", "program switched to " + std::to_string(cur));
                        return std::make_tuple(0, cur);
                    }));
        }},
        // srlink.probe_program —— 自动探测单条测量可用的配方号。
        // 依次切配方 0-63，用 GetSingleProfile 试取一帧：能取到有效高度数据的
        // 配方即为 2.5D/单条可用配方；找到后停在该配方（可直接单条测量）。
        {meta::kSrlProbeProgram, [](meta::MethodRegistry& reg) {
            reg.regist(meta::kSrlProbeProgram,
                std::function<std::tuple<int, int>(std::string)>(
                    [](std::string ip) {
                        auto& cam = SrOnlineCamera::Instance();
                        const unsigned int dev = cam.DeviceId();
                        int ret = cam.AcquireSingleLink(ip);     // 复用/建立连接
                        if (ret != 0) return std::make_tuple(ret, -1);
                        const int width = SR7IF_ProfileDataWidth(dev, nullptr);
                        if (width <= 0) return std::make_tuple(SR7IF_ERROR_PARAMETER, -1);
                        int startProg = -1;
                        SR7IF_GetActivityProgramNo(dev, &startProg);   // 记录起始配方（失败时恢复）
                        std::vector<int> hd((size_t)width, SrOnlineCamera::InvalidData);
                        std::vector<unsigned int> enc((size_t)width);
                        int switchFail = 0, fetchFail = 0, allInvalid = 0;
                        for (int no = 0; no <= 63; ++no) {
                            ret = SR7IF_SwitchProgram(dev, no);
                            if (ret != 0) { ++switchFail; continue; }          // 未配置/切换失败 → 下一个
                            ret = SR7IF_GetSingleProfile(dev, hd.data(), enc.data());
                            if (ret != 0) { ++fetchFail; continue; }            // 批处理模式等 → 跳过
                            bool any = false;
                            for (size_t i = 0; i < hd.size(); ++i)
                                if (hd[i] != SrOnlineCamera::InvalidData) { any = true; break; }
                            if (!any) { ++allInvalid; continue; }              // 3D 配方：返回 0 但不更新 → 跳过
                            // 找到：停在该配方，直接可单条测量
                            PublishSrlState("online", "probe ok, single profile program = " + std::to_string(no));
                            return std::make_tuple(0, no);
                        }
                        // 没找到：恢复起始配方，避免破坏用户原有工作流
                        if (startProg >= 0) SR7IF_SwitchProgram(dev, startProg);
                        std::cerr << "[srlink.probe] no 2.5D program: switch_fail=" << switchFail
                                  << " fetch_fail=" << fetchFail << " all_invalid=" << allInvalid
                                  << " restore_program=" << startProg << std::endl;
                        PublishSrlState("degraded",
                            "probe: no 2.5D program (switchFail=" + std::to_string(switchFail) +
                            ", fetchFail=" + std::to_string(fetchFail) +
                            ", allInvalid=" + std::to_string(allInvalid) +
                            ", restore=" + std::to_string(startProg) + ")");
                        return std::make_tuple(SR7IF_ERROR_MODE, -1);   // 没找到 → 模式冲突语义
                    }));
        }},
        // ── 在线线扫相机单点设备操作（srlink.online.*）────────────────────
        {meta::kSrlOnlineOpen, [](meta::MethodRegistry& reg) {
            reg.regist(meta::kSrlOnlineOpen,
                std::function<int(std::string, int, int)>(
                    [](std::string ip, int deviceId, int timeoutMs) {
                        auto& cam = SrOnlineCamera::Instance();
                        if (cam.IsOpened()) return 0;
                        int rc = cam.Open(ip, (unsigned int)deviceId, timeoutMs);
                        if (rc != 0) {
                            i_ErrorMgr.deviceError("srlink", "Open failed: " + ip, 30);
                            PublishSrlState("error", "open failed " + ip);
                            return rc;
                        }
                        PublishSrlOnline(ip);
                        PublishSrlState("online", ip);
                        return 0; }));
        }},
        {meta::kSrlOnlineConfig, [](meta::MethodRegistry& reg) {
            reg.regist(meta::kSrlOnlineConfig,
                std::function<int(int)>(
                    [](int deviceId) {
                        auto& cam = SrOnlineCamera::Instance();
                        if (!cam.IsOpened()) return 0;   // 设备不在线：离线 no-op 成功
                        int rc = cam.Configure((unsigned int)deviceId);
                        if (rc != 0) i_ErrorMgr.deviceError("srlink", "Configure failed", 32);
                        return rc; }));
        }},
        {meta::kSrlOnlineStart, [](meta::MethodRegistry& reg) {
            reg.regist(meta::kSrlOnlineStart,
                std::function<int(int, int, int, int)>(
                    [](int triggerMode, int callbackRows, int scanLines, int deviceId) {
                        auto& cam = SrOnlineCamera::Instance();
                        if (!cam.IsOpened()) return 0;   // 设备不在线：离线 no-op 成功
                        int rc = cam.StartScan(
                            triggerMode, callbackRows, scanLines, deviceId);
                        if (rc != 0) {
                            i_ErrorMgr.deviceError("srlink", "StartScan failed", 31);
                            PublishSrlState("error", "start scan failed");
                        } else {
                            PublishSrlState("running", "started");
                        }
                        return rc; }));
        }},
        {meta::kSrlOnlineStop, [](meta::MethodRegistry& reg) {
            reg.regist(meta::kSrlOnlineStop,
                std::function<int(int)>(
                    [](int deviceId) {
                        (void)deviceId;
                        auto& cam = SrOnlineCamera::Instance();
                        if (!cam.IsOpened()) return 0;   // 设备不在线：离线 no-op 成功
                        int rc = cam.Stop();
                        if (rc != 0) {
                            i_ErrorMgr.deviceError("srlink", "Stop failed", 33);
                        } else {
                            PublishSrlState("stopped");
                        }
                        return rc; }));
        }},
        {meta::kSrlOnlineClose, [](meta::MethodRegistry& reg) {
            reg.regist(meta::kSrlOnlineClose,
                std::function<void(int)>(
                    [](int deviceId) {
                        (void)deviceId;
                        auto& cam = SrOnlineCamera::Instance();
                        if (cam.IsOpened()) {
                            cam.Close();
                            PublishSrlOffline("user close");
                            PublishSrlState("offline", "user close");
                        } }));
        }},
        {meta::kSrlOnlineSetConsumer, [](meta::MethodRegistry& reg) {
            reg.regist(meta::kSrlOnlineSetConsumer,
                std::function<void(std::function<void(const ScanFrame&)>)>(
                    [](std::function<void(const ScanFrame&)> cb) {
                        SrOnlineCamera::Instance().SetDataConsumer(std::move(cb)); }));
        }},
        {meta::kSrlOnlineStatus, [](meta::MethodRegistry& reg) {
            reg.regist(meta::kSrlOnlineStatus,
                std::function<bool(int)>(
                    [](int deviceId) {
                        (void)deviceId;
                        return SrOnlineCamera::Instance().IsOpened(); }));
        }},
    };
    return ret;
}

// IDeviceExt 生命周期：联动关闭在线相机并广播 offline。
void SrlinkDriver::Close()
{
    auto& cam = SrOnlineCamera::Instance();
    if (cam.IsOpened()) {
        cam.Close();
        PublishSrlOffline("driver close");
        PublishSrlState("offline", "driver close");
    }
}

}  // namespace device
}  // namespace wolif
