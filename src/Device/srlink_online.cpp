/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

#include "srlink_online.h"

#include <algorithm>
#include <cstring>
#include <sstream>

#include "Logging/LogManager.h"

namespace wolif {
namespace device {
namespace {

}  // namespace

int SrOnlineCamera::ParseIp(const std::string& ip, SR7IF_ETHERNET_CONFIG& cfg){
    std::vector<int> seg;
    std::stringstream ss(ip);
    std::string part;
    while(std::getline(ss, part, '.')){
        try{ seg.push_back(std::stoi(part));}
        catch(...){return -1;}
    }
    if (seg.size() != 4 || seg[0] < 0 || seg[0] > 255 || seg[1] < 0 || seg[1] > 255 ||
        seg[2] < 0 || seg[2] > 255 || seg[3] < 0 || seg[3] > 255) return -1;
    cfg.abyIpAddress[0] = (unsigned char)seg[0];
    cfg.abyIpAddress[1] = (unsigned char)seg[1];
    cfg.abyIpAddress[2] = (unsigned char)seg[2];
    cfg.abyIpAddress[3] = (unsigned char)seg[3];
    return 0;
}

SrOnlineCamera& SrOnlineCamera::Instance() {
    static SrOnlineCamera inst;
    return inst;
}

bool SrOnlineCamera::Search(std::vector<std::string> &ips, int timeoutMs)
{
    int nReadNum = 16;
    SR7IF_ETHERNET_CONFIG* pIps = SR7IF_SearchOnline(&nReadNum, timeoutMs);
    if (pIps == nullptr) return false;
    ips.clear();
    for (int i = 0; i < nReadNum; ++i) {
        std::string s;
        for (int j = 0; j < 4; ++j) {
            if (!s.empty()) s += ".";
            s += std::to_string((int)pIps[i].abyIpAddress[j]);
        }
        ips.push_back(std::move(s));
    }
    return true;
}

// ── 单条模式连接管理（与批处理共用 SDK deviceId 0，必须互斥协调）──────
// AcquireSingleLink：幂等。已开启且未关闭 → 复用；批处理连接已存在 → 复用连接
// （相机模式决定 GetSingleProfile 能否成功）；都没有 → 才真正建立连接。
int SrOnlineCamera::AcquireSingleLink(const std::string& ip)
{
    if (singleLink_.load()) return 0;               // 开启过且没有关闭 → 不再开启
    if (opened_.load()) { singleLink_ = true; return 0; }  // 批处理连接已存在 → 复用
    SR7IF_ETHERNET_CONFIG cfg;
    if (ParseIp(ip, cfg) != 0) return SR7IF_ERROR_PARAMETER;
    int ret = SR7IF_EthernetOpenExt(deviceId_, &cfg, 2000, nullptr);
    if (ret != 0) { singleLink_ = false; return ret; }
    singleLink_ = true;
    return 0;
}

void SrOnlineCamera::ReleaseSingleLink()
{
    if (singleLink_.load()) {
        SR7IF_CommClose(deviceId_);
        singleLink_ = false;
    }
}

// ── 强制重开连接：SR7IF_GetSingleProfile 在一条连接上只能成功调用一次 ──
// （第二次调用返回 -983 模式冲突）。单条测量每次先彻底关闭连接（停止测量、
// 关闭通信、释放缓冲），再由调用方重新建立，以重置 SDK/设备会话状态。
int SrOnlineCamera::ResetConnection()
{
    SR7IF_StopMeasure(deviceId_);
    SR7IF_CommClose(deviceId_);
    opened_ = false;
    singleLink_ = false;
    ReleaseBuffer();
    return 0;
}

int SrOnlineCamera::Open(const std::string &ip, unsigned int deviceId, int timeoutMs)
{
    if(opened_.load()) return -2;
    // 转批处理前先释放单条连接（同一 SDK deviceId 0，否则 EthernetOpenExt 报 -987）
    if (singleLink_.load()) ReleaseSingleLink();
    SR7IF_ETHERNET_CONFIG cfg;
    if(ParseIp(ip, cfg) != 0) return SR7IF_ERROR_PARAMETER;
    int ret = SR7IF_EthernetOpenExt(deviceId, &cfg, timeoutMs,[](int devId, int cmd){
        auto& cam = SrOnlineCamera::Instance();
        if(devId != (int)cam.deviceId_) return;
        cam.opened_ = false;
        if(cam.offline_cb_) cam.offline_cb_(devId, cmd);
    });
    deviceId_ = deviceId;
    width_ = SR7IF_ProfileDataWidth(deviceId_, nullptr);
    headCount_ = (SR7IF_GetOnlineCameraB(deviceId_) == 0) ? 2 : 1;
    cameraBOnline_ = (headCount_ == 2);
    opened_ = true;
    stopRequested_ = false;
    return 0;
}

void SrOnlineCamera::Close()
{
    if(opened_.load()){
        SR7IF_StopMeasure(deviceId_);
        SR7IF_CommClose(deviceId_);
    }
    opened_ = false;
    cameraBOnline_ = false;
    singleLink_ = false;    // 显式断开：单条连接一并释放，下次调用自动重开
    ReleaseBuffer();
}

int SrOnlineCamera::Stop()
{
    if(!opened_.load()) return -1;
    stopRequested_ = true;
    int ret = SR7IF_StopMeasure(deviceId_);
    return ret;
}

void SrOnlineCamera::SetOfflineCallback(std::function<void(int deviceId, int cmd)> cb)
{
    offline_cb_ = std::move(cb);
}

int SrOnlineCamera::Configure(unsigned int deviceId)
{
    int target[4] = {0, 0, 0, 0};
    int v1 = 1;
    int v2 = 0;
    int v3 = 0;

    int r1 = SR7IF_SetSetting(deviceId, 2, -1, 0x00, 0x03, target, &v1, 1);
    int r2 = SR7IF_SetSetting(deviceId, 2, -1, 0x00, 0x10, target, &v2, 1);
    int r3 = SR7IF_SetSetting(deviceId, 2, -1, 0x30, 0x00, target, &v3, 1);
    return (r1 == 0 && r2 == 0 && r3 == 0) ? 0 : -1;
}

void SrOnlineCamera::SetBufferRows(int rows)
{
    bufferRows_ = rows;
}

int SrOnlineCamera::StartScan(const ScanParams &p)
{
    return StartScan(p.triggerMode, p.callbackRows, p.scanLines, p.deviceId);
}

int SrOnlineCamera::StartScan(int triggerMode, int callbackRows, int scanLines, int deviceId)
{
    if(!opened_.load() || deviceId != (int)deviceId_) return -1;
    if(callbackRows < 50 || scanLines < 0) return SR7IF_ERROR_PARAMETER;
    int ret = SR7IF_SetBatchRollProfilePoint(deviceId_, nullptr, scanLines);
    if(ret != 0) return ret;

    ret = SR7IF_RollDataCallbackInitalize(deviceId_, RollDataCallback, callbackRows, 30000);
    if(ret != 0) return ret;

    targetRows_ = scanLines;
    stopRequested_ = false;
    receivedRows_ = 0;
    int bufRows = (scanLines == 0) ? ((bufferRows_ > 0) ? bufferRows_ : callbackRows * 10)
                                   : scanLines;
    ret = ResizeBuffer(bufRows);
    if (ret != 0) return ret;

    int startRet = (triggerMode == 0) ? SR7IF_StartMeasure(deviceId_, 0)
                                      : SR7IF_StartIOTriggerMeasure(deviceId_, 0);

    return startRet;
}

double SrOnlineCamera::XPitch() const
{
    return SR7IF_ProfileData_XPitch(deviceId_, nullptr);
}

int SrOnlineCamera::Get16BitScale(float &scale) const
{
    return SR7IF_Get16BitScale(deviceId_, &scale);
}

SrOnlineCamera::~SrOnlineCamera() {
    if(opened_.load()){
        SR7IF_StopMeasure(deviceId_);
        SR7IF_CommClose(deviceId_);
    }
    ReleaseSingleLink();   // 单条连接一并释放
    ReleaseBuffer();
}
void SrOnlineCamera::RollDataCallback(int *pProfileBuffer, unsigned char *pIntensityBuffer, unsigned int *pEncoder, unsigned int dwSize, unsigned int dwCount, int dwRet, unsigned int dwDeviceId)
{
    auto& cam = SrOnlineCamera::Instance();
    if(!cam.opened_.load() || dwDeviceId != cam.deviceId_) return;
    cam.OnRollData(pProfileBuffer, pIntensityBuffer, pEncoder, dwSize, dwCount, dwRet);
}
void SrOnlineCamera::OnRollData(int *pProfileBuffer, unsigned char *pIntensityBuffer, unsigned int *pEncoder, unsigned int dwSize, unsigned int dwCount, int dwRet)
{
    if (dwCount == 0 && dwRet == SR7IF_NORMAL_STOP) return;

    std::lock_guard<std::mutex> lk(cb_mutex_);

    int width = (int)dwSize;
    if (cameraBOnline_.load()) width = (int)dwSize / 2; 
    if (width <= 0 || dwCount == 0 || width != width_) return;

    int rows = (int)dwCount;
    int copyRows = rows;
    int srcStart = 0;
    int physStart = 0;               ///< 本帧物理写入起点（环形）
    int logicStart = receivedRows_;  ///< 本帧逻辑起始行（读侧重组的基准）

    // ① 计算写入计划：本帧拷几行、从源哪行拷、写进物理哪一行
    if (targetRows_ == 0) {
        // 环形滚动（无限行）：环形索引方案，不搬移数据，只推进写指针
        copyRows = std::min(rows, bufferRows_);
        srcStart = rows - copyRows;
        physStart = writeRow_;
    } else {
        // 有限行：顺序写入，不循环（bufferRows_ = targetRows_）
        if (receivedRows_ >= targetRows_) return;
        copyRows = std::min(rows, targetRows_ - receivedRows_);
        physStart = receivedRows_ % bufferRows_;
    }
    if (copyRows <= 0 || bufferRows_ <= 0) return;

    // ② 逐行写入环形缓冲（零搬移：新数据直接写进写指针指向的物理行）
    WriteRollData(pProfileBuffer, pIntensityBuffer, pEncoder, width, copyRows, srcStart, physStart);

    // ③ 推进写指针 / 逻辑行号 / 帧序号
    AdvanceWriteState(copyRows);

    // ④ 组装帧（快照）
    ScanFrame f = BuildFrame(width, copyRows, physStart, logicStart);

    // ⑤ 交付消费者
    DataConsumer consumer;
    {
        std::lock_guard<std::mutex> clk(consumer_mutex_);
        consumer = consumer_;
    }
    if (consumer) consumer(f);
}

void SrOnlineCamera::WriteRollData(int *pProfileBuffer, unsigned char *pIntensityBuffer, unsigned int *pEncoder, int width, int copyRows, int srcStart, int physStart)
{
    for (int i = 0; i < copyRows; ++i) {
        int phys = (physStart + i) % bufferRows_;
        int srcRow = srcStart + i;
        int dstIdx = phys * width;
        int srcA = srcRow * width, srcB = srcRow * width + width;
        if (cameraBOnline_.load()) {
            if (imgBuff_[0] && pProfileBuffer) {
                std::memcpy(&imgBuff_[0][dstIdx], &pProfileBuffer[srcA], width * sizeof(int));
                std::memcpy(&imgBuff_[1][dstIdx], &pProfileBuffer[srcB], width * sizeof(int));
            }
            if (grayBuff_[0] && pIntensityBuffer) {
                std::memcpy(&grayBuff_[0][dstIdx], &pIntensityBuffer[srcA], width);
                std::memcpy(&grayBuff_[1][dstIdx], &pIntensityBuffer[srcB], width);
            }
        } else {
            if (imgBuff_[0] && pProfileBuffer)
                std::memcpy(&imgBuff_[0][dstIdx], &pProfileBuffer[srcA], width * sizeof(int));
            if (grayBuff_[0] && pIntensityBuffer)
                std::memcpy(&grayBuff_[0][dstIdx], &pIntensityBuffer[srcA], width);
        }
        if (encBuff_[0] && pEncoder)
            encBuff_[0][phys] = pEncoder[srcRow];
    }
}

void SrOnlineCamera::AdvanceWriteState(int copyRows)
{
    // 写指针环形推进：writeIdx = (writeIdx + copyRows) % bufferRows_
    writeRow_ = (writeRow_ + copyRows) % bufferRows_;
    receivedRows_ += copyRows;
    seq_.fetch_add(1, std::memory_order_relaxed);   // 帧序号递增
}

ScanFrame SrOnlineCamera::BuildFrame(int width, int copyRows, int physStart, int logicStart)
{
    // 读侧重组公式：缓冲内最旧行物理位置 = (writeRow_ - totalRows + bufferRows_) % bufferRows_，
    // 逻辑行 L(0..totalRows-1) → 物理行 (writeRow_ - totalRows + L + bufferRows_) % bufferRows_。
    // 完全零拷贝升级路径：消费者凭 (physStartRow, rows, totalRows, seq) 在锁外直接读
    // imgBuff_/grayBuff_/encBuff_（配合双缓冲 + 原子序号），本帧 profile 快照可省略。
    // 注意：快照按元素类型指针拷贝（字节指针会算错行长）。
    ScanFrame f;
    f.width = width;
    f.rows = copyRows;
    f.startRow = logicStart;
    f.physStartRow = physStart;
    f.totalRows = (int)std::min<int64_t>(receivedRows_, bufferRows_);
    f.seq = seq_.load(std::memory_order_relaxed);
    f.isLast = (targetRows_ > 0 && receivedRows_ >= targetRows_);

    auto snapshot = [&](auto* src, auto& out, size_t elemsPerRow) {
        for (int i = 0; i < copyRows; ++i) {
            int phys = (physStart + i) % bufferRows_;
            auto* p = src + (size_t)phys * elemsPerRow;
            out.insert(out.end(), p, p + elemsPerRow);
        }
    };
    if (imgBuff_[0]) {
        f.profile.reserve((size_t)width * copyRows);
        snapshot(imgBuff_[0], f.profile, (size_t)width);
    }
    if (grayBuff_[0]) {
        f.intensity.reserve((size_t)width * copyRows);
        snapshot(grayBuff_[0], f.intensity, (size_t)width);
    }
    if (encBuff_[0]) {
        f.encoder.reserve((size_t)copyRows);
        for (int i = 0; i < copyRows; ++i)
            f.encoder.push_back(encBuff_[0][(physStart + i) % bufferRows_]);
    }
    return f;
}
bool SrOnlineCamera::GetLatestRow(std::vector<int>& profile, unsigned int& encoder)
{
    std::lock_guard<std::mutex> lk(cb_mutex_);
    if (!imgBuff_[0] || bufferRows_ <= 0 || receivedRows_ <= 0) return false;
    int phys = (writeRow_ - 1 + bufferRows_) % bufferRows_;   // 最新写入的物理行
    profile.assign(&imgBuff_[0][(size_t)phys * width_],
                   &imgBuff_[0][(size_t)phys * width_] + width_);
    if (encBuff_[0]) encoder = encBuff_[0][phys];
    return true;
}

int SrOnlineCamera::ResizeBuffer(int rows)
{
    std::lock_guard<std::mutex> lk(cb_mutex_);   // 与 SDK 回调线程互斥（勿调带锁的 ReleaseBuffer，会自锁）
    if (rows <= 0 || width_ <= 0) return -1;
    for (int h = 0; h < headCount_; ++h) {       // 释放旧缓冲
        delete[] imgBuff_[h];  imgBuff_[h] = nullptr;
        delete[] grayBuff_[h]; grayBuff_[h] = nullptr;
    }
    delete[] encBuff_[0]; encBuff_[0] = nullptr;
    bufferRows_ = rows;
    size_t elems = (size_t)rows * width_;
    for (int h = 0; h < headCount_; ++h) {
        imgBuff_[h]  = new int[elems];
        grayBuff_[h] = new unsigned char[elems];
    }
    encBuff_[0] = new unsigned int[rows];
    imgBuffElems_ = elems;
    writeRow_ = 0;
    receivedRows_ = 0;
    return 0;
}
void SrOnlineCamera::ReleaseBuffer()
{
    std::lock_guard<std::mutex> lk(cb_mutex_);
    for (int h = 0; h < headCount_; ++h) {
        delete[] imgBuff_[h];  imgBuff_[h] = nullptr;
        delete[] grayBuff_[h]; grayBuff_[h] = nullptr;
    }
    delete[] encBuff_[0]; encBuff_[0] = nullptr;
    imgBuffElems_ = 0;
}
}
}