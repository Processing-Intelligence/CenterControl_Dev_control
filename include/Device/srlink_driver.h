/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

/**
 * @file
 * @brief SRLink line-scan driver implementing IDeviceExt + SemanticStrategy.
 */
#ifndef __WOLIF_CENTER_CONTROL_DEVICE_SRLINK_DRIVER_H__
#define __WOLIF_CENTER_CONTROL_DEVICE_SRLINK_DRIVER_H__
// ============================================================
// SRLink????????????????????????????????????????????????????????????????????????
// ????????? srlink.cpp ?????????????????????????????????SemanticStrategy
// ???????????????srlink.get_link / get_link_error_correction / get_link_high
// ============================================================
#include <string>
#include <tuple>
#include <vector>

#include "srlink_online.h"                 // ????????????GetLink / GetLinkForErrorCorrection ...
#include "Device/device_strategy.h"
#include "Event/event_bus.h"

namespace wolif {
namespace device {

class SrlinkDriver : public IDeviceExt, public IMethodProvider {
public:
    /// @param ip 线扫控制器 IP；为空时取 AppConfig(Srlink.ip)，默认 192.168.0.10
    explicit SrlinkDriver(std::string ip = "");
    ~SrlinkDriver() override = default;

    // ---- IDeviceExt：生命周期与在线相机联动 ----
    // Open() 真打开：应用类开启（DeviceManager::InitAll）时即调用 EnsureOnline(ip_)
    // 建立连接，成功广播 online；失败返回 false 记录 last_failed_，方法仍可用
    // （测量走离线回退，后续调用 EnsureOnline 幂等重试）。实现见 srlink_driver.cpp。
    bool Open() override;
    void Close() override;                  // 实现见 srlink_driver.cpp：联动关闭 + 广播 offline

    // ---- IMethodProvider ----
    std::vector<MethodEntry>& Methods() override;

private:
    /// @brief 订阅 srlink.req：UI 操作请求经事件总线到达，执行后回发 srlink.resp。
    void HandleSrlRequest(const wolif::event::SrlRequestEvent& req);

    std::string ip_;                        ///< 线扫控制器 IP（显式传入或来自 AppConfig）
    wolif::event::SubscriptionHandle sub_srl_req_;  ///< srlink.req 订阅句柄（析构自动退订）
};

}  // namespace device
}  // namespace wolif
#endif