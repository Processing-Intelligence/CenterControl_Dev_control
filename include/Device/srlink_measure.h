/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

/**
 * @file
 * @brief 线扫测量层（扬弃升级）：原 GetLink 业务语义保留，实现分两档：
 *
 *   [模式 A - 默认] WOLIF_USE_SIMAGEPRO 未定义：
 *       不依赖 SImagePro 库，内部用升级版自研算法（官方算法的手写等价版），
 *       任何平台可直接编译运行 —— 即"扬"的基线。
 *   [模式 B] 定义 WOLIF_USE_SIMAGEPRO（需厂商 Linux 版 libSImagePro.so）：
 *       滤波/统计/几何改用 SImagePro 官方算法库。
 *
 * 扬（保留）：三个方法的签名与 meta 绑定不变（工序调用处无需改动）；
 *           谷/台阶检测业务算法（find_lowest_step_valley）保留；
 *           mapcoeff 线性标定保留。
 * 弃（升级）：每次开关连接 → 长连接在线取数；手写滑动平均 → 官方/等价滤波；
 *           手写 sum/sum_n 均值 → 去极值鲁棒均值；
 *           ×1.0 伪物理换算 → zInterval=1e-5 真实 mm 换算；
 *           6 维占位零 → 真实 3D 坐标（边缘点物理坐标）；
 *           delete 未配对 delete[]、sleep(1)、printf → 修正 + LogManager。
 */

#pragma once

#include <tuple>
#include <vector>

#include "srlink_online.h"          // ScanFrame

namespace wolif {
namespace device {

/**
 * @brief 谷/台阶检测（保留原业务算法语义，输入 mm 高度）。
 * @return (下降沿索引, 上升沿索引)；无谷返回 (-1,-1)。
 */
std::tuple<int, int> DetectStepValley(const std::vector<double>& heightMm,
                                      double stepThreshold = 0.2);

// ---------------------------------------------------------------------------
// 与旧 GetLink 三方法签名兼容的测量入口（meta 绑定不变）
// ---------------------------------------------------------------------------

/**
 * @brief 位置测量（兼容 GetLink）：鲁棒均值（去极值）后，mapcoeff 线性标定。
 * @param f        在线扫描帧（头 A；双头场景可先拆分再调用）
 * @return (0, out_pos) 成功；(<0, 0) 失败
 */
std::tuple<int, int> MeasurePosition(const ScanFrame& f,
                                     double mapcoeff, double mapcoeffinit,
                                     std::vector<int>& data, std::vector<int>& usedata);

/**
 * @brief 误差校正（兼容 GetLinkForErrorCorrection）：输出台阶两侧边缘两点的
 *        真实 3D 物理坐标（x1,y1,z1,x2,y2,z2），取代原 6 个占位零。
 */
std::tuple<int, std::vector<double>> MeasureErrorCorrection(const ScanFrame& f,
                                                            std::vector<int>& data,
                                                            std::vector<int>& usedata);

/**
 * @brief 台阶高度（兼容 GetLinkForHigh）：滤波后，谷缘点与谷内参考高度之差，
 *        物理单位 mm。
 */
std::tuple<int, double> MeasureHigh(const ScanFrame& f,
                                    std::vector<int>& data, std::vector<int>& usedata);

}  // namespace device
}  // namespace wolif
