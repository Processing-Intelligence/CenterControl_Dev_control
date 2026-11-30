/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

#ifndef __WOLIF_CENTER_CONTROL_DEVICE_SRLINK_ONLINE_H__
#define __WOLIF_CENTER_CONTROL_DEVICE_SRLINK_ONLINE_H__
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include <SR7Link.h>

namespace wolif {
namespace device {
struct ScanFrame {
    int width = 0;
    int rows = 0;
    int startRow = 0;          ///< 本帧起始逻辑行号（读侧重组的基准）
    int physStartRow = 0;      ///< 本帧起始物理行号（环形缓冲，取值 0..totalRows-1）
    int totalRows = 0;         ///< 缓冲内当前有效行数（读侧重组的范围依据）
    uint64_t seq = 0;          ///< 帧序号（原子递增，消费者可判断新旧/乱序）
    bool isLast = false;
    std::vector<int> profile;
    std::vector<unsigned char> intensity;
    std::vector<unsigned int> encoder;
};

class SrOnlineCamera {
public:
    static SrOnlineCamera& Instance();
    using DataConsumer = std::function<void(const ScanFrame&)>;
    static bool Search(std::vector<std::string>& ips, int timeoutMs = 5000);
    /// 点分 IP → SDK 以太网配置（abyIpAddress[4]）；失败返回非 0。
    static int ParseIp(const std::string& ip, SR7IF_ETHERNET_CONFIG& cfg);
    int Open(const std::string& ip, unsigned int deviceId = 0, int timeoutMs = 5000);
    void Close();
    int Stop();
    bool IsOpened() const {return opened_.load();}
    bool IsCameraBOnline() const {return cameraBOnline_.load();}
    /// 当前连接使用的 SDK 设备 ID（Open/AcquireSingleLink 实际打开的那个）
    unsigned int DeviceId() const {return deviceId_;}

    /// 单条连接管理（SDK 同一 deviceId 0，单条/批处理互斥协调）：
    /// AcquireSingleLink 幂等：已开启且未关闭 → 直接复用；批处理连接已存在 → 复用；
    /// 否则才真正 EthernetOpenExt。ReleaseSingleLink 关闭并复位单条连接状态。
    /// ResetConnection 彻底关闭当前连接（停止测量 + 关闭通信 + 释放缓冲），
    /// 供单条测量每次重开连接（GetSingleProfile 一条连接只能成功调用一次）。
    bool IsSingleLinkOpen() const {return singleLink_.load();}
    int AcquireSingleLink(const std::string& ip);
    void ReleaseSingleLink();
    int ResetConnection();

    void SetOfflineCallback(std::function<void(int deviceId, int cmd)> cb);
    struct ScanParams{
        int triggerMode = 0;
        int callbackRows = 1000;
        int scanLines = 0;
        int deviceId = 0;
        bool dualHead = false;
    };
    int Configure(unsigned int deviceId = 0);
    void SetBufferRows(int rows);
    int StartScan(const ScanParams& p);
    int StartScan(int triggerMode, int callbackRows, int scanLines, int deviceId = 0);
    int ProfileWidth() const {return width_;}
    double XPitch() const;
    int Get16BitScale(float& scale) const;
    void SetDataConsumer(DataConsumer cb){
        std::lock_guard<std::mutex> lk(consumer_mutex_);
        consumer_ = std::move(cb);
    }
    /// 同步取最新一行（供旧式单条测量复用：等价 GetSingleProfile 的一次取行）。
    /// 从环形缓冲锁内拷贝最新写入的一行 profile（A 头）+ 对应 encoder 值。
    bool GetLatestRow(std::vector<int>& profile, unsigned int& encoder);
    static constexpr int InvalidData = -1000000000;
private:
    SrOnlineCamera() = default;
    ~SrOnlineCamera();
    SrOnlineCamera(const SrOnlineCamera&) = delete;
    SrOnlineCamera& operator=(const SrOnlineCamera&) = delete;

    /// SDK 静态回调入口 → 单实例直接转成员函数。
    static void RollDataCallback(int* pProfileBuffer, unsigned char* pIntensityBuffer,
                                 unsigned int* pEncoder, unsigned int dwSize,
                                 unsigned int dwCount, int dwRet, unsigned int dwDeviceId);
    void OnRollData(int* pProfileBuffer, unsigned char* pIntensityBuffer,
                    unsigned int* pEncoder, unsigned int dwSize,
                    unsigned int dwCount, int dwRet);

    /// 回调处理流水线（①计算→②写入→③推进→④组装→⑤交付），每步一个私有方法。
    void WriteRollData(int* pProfileBuffer, unsigned char* pIntensityBuffer,
                       unsigned int* pEncoder, int width,
                       int copyRows, int srcStart, int physStart);  ///< ② 逐行写入环形缓冲
    void AdvanceWriteState(int copyRows);                            ///< ③ 推进写指针/逻辑行号/帧序号
    ScanFrame BuildFrame(int width, int copyRows,
                         int physStart, int logicStart);              ///< ④ 组装帧（快照）

    /// 内存/滚动窗口管理（环形索引方案：写入侧不搬移数据，只推进写指针）。
    int  ResizeBuffer(int rows);
    void ReleaseBuffer();

    std::mutex      cb_mutex_;     ///< SDK 回调线程与消费者之间的缓冲保护
    std::mutex      consumer_mutex_;
    DataConsumer    consumer_;

    std::atomic<bool> opened_{false};
    std::atomic<bool> cameraBOnline_{false};
    std::atomic<bool> stopRequested_{false};
    std::atomic<bool> singleLink_{false}; ///< 单条模式连接是否已开启且未关闭
    std::atomic<uint64_t> seq_{0};    ///< 帧序号（原子，消费者新旧判定）

    unsigned int deviceId_ = 0;
    int  width_ = 0;          ///< 单头行宽
    int  bufferRows_ = 0;     ///< 环形缓冲行数
    int  targetRows_ = 0;     ///< 有限行目标（0=无限）
    int  receivedRows_ = 0;   ///< 累计逻辑行号（读侧重组的逻辑基准，只增不减）
    int  writeRow_ = 0;       ///< 环形物理写指针（0..bufferRows_-1，下一行写入位置）
    int  headCount_ = 1;      ///< 1 或 2

    int*  imgBuff_[2] = {nullptr, nullptr};
    unsigned char* grayBuff_[2] = {nullptr, nullptr};
    unsigned int*  encBuff_[2]  = {nullptr, nullptr};
    size_t imgBuffElems_ = 0;

    std::function<void(int, int)> offline_cb_;
};
}
}

#endif