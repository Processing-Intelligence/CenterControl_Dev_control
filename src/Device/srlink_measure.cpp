/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

/**
 * @file
 * @brief 线扫测量层实现：在线 ScanFrame → 物理 mm → 测量。
 *
 * 编译档位（见 srlink_measure.h 说明）：
 *   - 未定义 WOLIF_USE_SIMAGEPRO（默认）：自研等价算法，无需厂商库，任何平台可编译；
 *   - 定义 WOLIF_USE_SIMAGEPRO：滤波/统计走 SImagePro 官方算法
 *     （需厂商 Linux 版 libSImagePro.so，头文件置于 thirdparty/include/SImagePro）。
 *
 * 两个档位输出语义一致：均值 = 去 1 最大 1 最小后的前 4/5 顺序均值（原 GetLink 的鲁棒升级）；
 * 谷/台阶检测业务算法（DetectStepValley）两档共用。
 */

#include "srlink_measure.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

#include "Logging/LogManager.h"

#if defined(WOLIF_USE_SIMAGEPRO)
#include "simagepro.h"
#include "scvdefine.h"
#endif

namespace wolif {
namespace device {

namespace {

constexpr double kDefaultXInterval = 0.02;  // X 像素间距 mm（接入时用 SR7IF_ProfileData_XPitch 实测值覆盖）
constexpr double kDefaultZScale    = 1e-5;  // SR 高度 int → mm（1/100000 mm）
constexpr int    kInvalid          = -1000000000;  // == 项目 InvalidData / INVALID_VALUE_MIN

inline double ToMm(int h, double zScale) { return h * zScale; }

// 从 ScanFrame 拷贝高度数据
std::vector<int> FrameToHeight(const ScanFrame& f) {
    std::vector<int> height((size_t)f.width * f.rows, kInvalid);
    if (!f.profile.empty() && f.width > 0 && f.rows > 0) {
        std::memcpy(height.data(), f.profile.data(),
                    (size_t)f.width * f.rows * sizeof(int));
    }
    return height;
}

#if defined(WOLIF_USE_SIMAGEPRO)

// 点云头：height=行数, width=列数, zInterval=1e-5 (mm/单位)
SCV::SPointCloudHead BuildPcHead(int width, int rows) {
    SCV::SPointCloudHead head;
    head.width  = (unsigned int)width;
    head.height = (unsigned int)rows;
    head.xInterval = kDefaultXInterval;
    head.yInterval = kDefaultXInterval;
    head.zInterval = kDefaultZScale;
    return head;
}

// 官方高度阈值滤波：全图滤波（rois=nullptr, RoiNum=0），maxValidDis(mm)、minValidArea(像素)
void FilterSpikes(std::vector<int>& height, int width, int rows,
                  double maxDis, int minValidArea) {
    if (height.empty() || width <= 0 || rows <= 0) return;
    std::vector<int> tmp(height.size());
    int ret = SCV::HeightFiltering(height.data(), tmp.data(), BuildPcHead(width, rows),
                                   nullptr, 0, maxDis, minValidArea);
    if (ret == 0) std::memcpy(height.data(), tmp.data(), height.size() * sizeof(int));
    else wolif::logging::LogManager::instance().get("srlink")->warn(
        "SImagePro HeightFiltering ret={}", ret);
}

// 官方去极值均值：filterType=0(去极值) valueType=0(均值) delPara=samPara=1(去1大1小)
double RobustMean(std::vector<double>& mm, size_t* takeCount) {
    std::vector<double> out(mm.size());
    int outSize = 0;
    double outValue = 0.0;
    int ret = SCV::ArrayFilter(mm.data(), (int)mm.size(),
                               0, 0, 1, 1,
                               INVALID_VALUE_MAX, INVALID_VALUE_MIN,
                               outValue, out.data(), outSize);
    if (ret != 0 || outSize <= 0) { *takeCount = 0; return 0.0; }
    // 保留"前 4/5"语义（顺序保持，ArrayFilter 输出已去极值）
    size_t take = std::max<size_t>(1, (size_t)outSize * 4 / 5);
    *takeCount = take;
    double sum = 0.0;
    for (size_t i = 0; i < take; ++i) sum += out[i];
    return sum / take;
}

#else  // !WOLIF_USE_SIMAGEPRO —— 自研等价实现

// 自研滤波（等价官方 HeightFiltering 精简版）：以全局中位数为参考，剔除偏离超过 maxDis(mm) 的毛刺
void FilterSpikes(std::vector<int>& height, int width, int rows,
                  double maxDis, int minValidArea) {
    (void)width; (void)rows; (void)minValidArea;
    std::vector<int> valid;
    for (int h : height) if (h != kInvalid) valid.push_back(h);
    if (valid.empty()) return;
    std::vector<int> sorted = valid;
    std::sort(sorted.begin(), sorted.end());
    double median = ToMm(sorted[sorted.size() / 2], kDefaultZScale);
    for (int& h : height) {
        if (h == kInvalid) continue;
        if (std::fabs(ToMm(h, kDefaultZScale) - median) > maxDis) h = kInvalid;
    }
}

// 自研去极值均值：去掉 1 最大 1 最小后，取前 4/5 顺序均值
double RobustMean(std::vector<double>& mm, size_t* takeCount) {
    if (mm.empty()) { *takeCount = 0; return 0.0; }
    std::vector<double> s = mm;
    std::sort(s.begin(), s.end());
    size_t lo = 0, hi = s.size();
    if (s.size() > 2) { ++lo; --hi; }
    size_t take = std::max<size_t>(1, (hi - lo) * 4 / 5);
    *takeCount = take;
    double sum = 0.0;
    for (size_t i = lo; i < lo + take; ++i) sum += s[i];
    return sum / take;
}

#endif  // WOLIF_USE_SIMAGEPRO

}  // namespace

// ---------------------------------------------------------------------------
// 谷/台阶检测（保留原业务算法，输入 mm 高度；两档共用）
// ---------------------------------------------------------------------------

std::tuple<int, int> DetectStepValley(const std::vector<double>& heightMm,
                                      double stepThreshold) {
    if (heightMm.size() < 3) return std::make_tuple(-1, -1);

    // 滑动平均（window=5，等价原 smooth）
    const int window = 5, half = window / 2;
    std::vector<double> sm(heightMm.size());
    for (size_t i = 0; i < heightMm.size(); ++i) {
        int s = (int)std::max<size_t>(0, i - half);
        int e = (int)std::min(heightMm.size() - 1, i + half);
        double sum = 0.0;
        for (int j = s; j <= e; ++j) sum += heightMm[j];
        sm[i] = sum / (e - s + 1);
    }

    std::vector<int> falling, rising;
    for (size_t i = 0; i + 1 < sm.size(); ++i) {
        double d = sm[i + 1] - sm[i];
        if (d < -stepThreshold) falling.push_back((int)i);
        else if (d > stepThreshold) rising.push_back((int)i);
    }
    if (falling.empty() || rising.empty()) return std::make_tuple(-1, -1);

    // 取平均高度最低的谷段（等价原"取最低谷"）
    double minMean = 1e9;
    std::tuple<int, int> best = std::make_tuple(-1, -1);
    for (int f : falling) {
        auto ri = std::find_if(rising.begin(), rising.end(), [&](int r) { return r > f; });
        if (ri == rising.end()) continue;
        int r = *ri;
        double sum = 0.0;
        for (int i = f; i <= r && i < (int)sm.size(); ++i) sum += sm[i];
        double mean = sum / (r - f + 1);
        if (mean < minMean) { minMean = mean; best = std::make_tuple(f, r); }
    }
    return best;
}

// ---------------------------------------------------------------------------
// 与旧 GetLink 三方法兼容的测量入口
// ---------------------------------------------------------------------------

std::tuple<int, int> MeasurePosition(const ScanFrame& f,
                                     double mapcoeff, double mapcoeffinit,
                                     std::vector<int>& data, std::vector<int>& usedata) {
    data.clear();
    usedata.clear();

    std::vector<int> height = FrameToHeight(f);
    if (height.empty() || f.width <= 0 || f.rows <= 0) return std::make_tuple(-1, 0);
    FilterSpikes(height, f.width, f.rows, 5.0, 200);

    std::vector<double> mm;
    for (int h : height) {
        if (h == kInvalid) continue;
        data.push_back(h);
        mm.push_back(ToMm(h, kDefaultZScale));
    }
    if (mm.empty()) return std::make_tuple(-3, 0);

    size_t take = 0;
    double mean = RobustMean(mm, &take);
    if (take == 0) return std::make_tuple(-4, 0);

    // usedata = 前 take 个有效高度原值（顺序保持，兼容旧调用方）
    for (size_t i = 0; i < take && i < data.size(); ++i) usedata.push_back(data[i]);

    int outPos = (int)(mapcoeff * (mean - mapcoeffinit));  // 标定语义保留
    return std::make_tuple(0, outPos);
}

std::tuple<int, std::vector<double>> MeasureErrorCorrection(const ScanFrame& f,
                                                            std::vector<int>& data,
                                                            std::vector<int>& usedata) {
    data.clear();
    usedata.clear();
    std::vector<double> outPos(6, 0.0);

    std::vector<int> height = FrameToHeight(f);
    if (height.empty() || f.width <= 0 || f.rows <= 0) return std::make_tuple(-1, outPos);
    FilterSpikes(height, f.width, f.rows, 5.0, 200);

    // 沿扫描行方向取一条轮廓（首行），转 mm 后做谷检测
    std::vector<double> lineMm;
    for (int x = 0; x < f.width && x < (int)height.size(); ++x) {
        if (height[x] == kInvalid) continue;
        data.push_back(height[x]);
        lineMm.push_back(ToMm(height[x], kDefaultZScale));
    }
    auto pos = DetectStepValley(lineMm, 0.2);
    if (std::get<0>(pos) < 0 || std::get<1>(pos) < 0) return std::make_tuple(-3, outPos);

    int fIdx = std::get<0>(pos), rIdx = std::get<1>(pos);
    if (fIdx >= (int)data.size() || rIdx >= (int)data.size()) return std::make_tuple(-4, outPos);
    for (int i = fIdx; i <= rIdx; ++i) usedata.push_back(data[i]);

    // 台阶两侧边缘 → 真实 3D 物理坐标（弃 6 个占位零）
    // x 物理 = idx*XInterval；y 取行中心；z = 高度*zInterval
    auto toPoint = [&](int idx) -> std::tuple<double, double, double> {
        return std::make_tuple(idx * kDefaultXInterval,
                               f.rows * kDefaultXInterval / 2.0,
                               lineMm[idx]);
    };
    auto p1 = toPoint(fIdx);
    auto p2 = toPoint(rIdx);
    outPos[0] = std::get<0>(p1); outPos[1] = std::get<1>(p1); outPos[2] = std::get<2>(p1);
    outPos[3] = std::get<0>(p2); outPos[4] = std::get<1>(p2); outPos[5] = std::get<2>(p2);
    return std::make_tuple(0, outPos);
}

std::tuple<int, double> MeasureHigh(const ScanFrame& f,
                                    std::vector<int>& data, std::vector<int>& usedata) {
    data.clear();
    usedata.clear();

    std::vector<int> height = FrameToHeight(f);
    if (height.empty() || f.width <= 0 || f.rows <= 0) return std::make_tuple(-1, 0.0);
    FilterSpikes(height, f.width, f.rows, 5.0, 200);

    std::vector<double> lineMm;
    for (int x = 0; x < f.width && x < (int)height.size(); ++x) {
        if (height[x] == kInvalid) continue;
        data.push_back(height[x]);
        lineMm.push_back(ToMm(height[x], kDefaultZScale));
    }
    auto pos = DetectStepValley(lineMm, 0.2);
    if (std::get<0>(pos) < 0 || std::get<1>(pos) < 0) return std::make_tuple(-3, 0.0);

    int fIdx = std::get<0>(pos), rIdx = std::get<1>(pos);
    if (fIdx >= (int)data.size() || rIdx >= (int)data.size()) return std::make_tuple(-4, 0.0);
    for (int i = fIdx; i <= rIdx; ++i) usedata.push_back(data[i]);

    // 谷内参考高度（均值；官方模式可换 SCV::ArrayFilter 中值）
    double innerSum = 0.0;
    int n = 0;
    for (int i = fIdx + 1; i < rIdx; ++i) { innerSum += lineMm[i]; ++n; }
    if (n == 0) return std::make_tuple(-5, 0.0);
    double innerMean = innerSum / n;

    // 台阶高度 = min(谷缘与参考面的距离)，物理 mm（等价原"两侧高差取正小者"）
    double high = std::min(std::fabs(lineMm[fIdx] - innerMean),
                           std::fabs(lineMm[rIdx] - innerMean));
    return std::make_tuple(0, high);
}

}  // namespace device
}  // namespace wolif
