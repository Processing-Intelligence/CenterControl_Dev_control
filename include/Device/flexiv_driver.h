/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

/**
 * @file
 * @brief Flexiv driver implementing IDeviceExt + SemanticStrategy.
 */
#ifndef __WOLIF_CENTER_CONTROL_DEVICE_FLEXIV_DRIVER_H__
#define __WOLIF_CENTER_CONTROL_DEVICE_FLEXIV_DRIVER_H__
// ============================================================
// Flexiv?????????????????????????????????????????????????????????
// ????????? flexiv.cpp ????????????????????????????????????SemanticStrategy
// ???????????????flexiv.open / close / get_grind_term / get_cut_term /
//           get_grind_ref / get_cut_ref / get_grid_wear / get_cut_wear / test
// ============================================================
#include <atomic>
#include <string>
#include <tuple>
#include <vector>

#include "flexiv.h"                 // ????????????OpenModbus / Get*TerminationSignal ...
#include "Device/device_strategy.h"
#include "Event/event_bus.h"

namespace wolif {
namespace device {

class FlexivDriver : public IDeviceExt, public IMethodProvider {
public:
    FlexivDriver() {
        AddStrategy(std::make_shared<SemanticStrategy>());
        // 前后端松耦合：UI 发布 flexiv.req，驱动订阅执行后回发 flexiv.resp。
        sub_flexiv_req_ = wolif::event::EventBus::instance().subscribe<wolif::event::FlexivRequestEvent>(
            wolif::event::FlexivRequestEvent::kTopic,
            [this](const wolif::event::FlexivRequestEvent& e) { HandleFlexivRequest(e); });
    }
    ~FlexivDriver() override = default;

    void SetTarget(std::string ip, int port) { ip_ = std::move(ip); port_ = port; }

    // ---- IDeviceExt ----
    bool Open() override { return 0 == OpenModbus(ip_, port_); }
    void Close() override { CloseModbus(); }

    // ---- IMethodProvider ----
    std::vector<MethodEntry>& Methods() override;

private:
    /// @brief 订阅 flexiv.req：UI 操作请求经事件总线到达，执行后回发 flexiv.resp。
    void HandleFlexivRequest(const wolif::event::FlexivRequestEvent& req);

    std::string ip_;
    int port_ = 502;
    wolif::event::SubscriptionHandle sub_flexiv_req_;  ///< flexiv.req 订阅句柄（析构自动退订）
};

}  // namespace device
}  // namespace wolif
#endif