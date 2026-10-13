/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

/**
 * @file
 * @brief PLC driver implementing IDeviceExt + PointTableStrategy.
 */
#ifndef __WOLIF_CENTER_CONTROL_DEVICE_PLC_DRIVER_H__
#define __WOLIF_CENTER_CONTROL_DEVICE_PLC_DRIVER_H__
#include <atomic>
#include <string>

#include "snap7/snap7.h"
#include "Device/device_strategy.h"

namespace wolif {
namespace device {

class PlcDriver : public IDeviceExt, public IMethodProvider {
public:
    PlcDriver();
    ~PlcDriver() override = default;

    void SetTarget(std::string ip, int rack, int slot) {
        ip_ = std::move(ip); rack_ = rack; slot_ = slot;
    }

    bool Open() override { return Open(ip_, rack_, slot_); }
    bool Open(const std::string& ip, int rack, int slot);
    void Close() override;

    const std::vector<device_abstraction::DataPoint>& DataPoints() const override;
    bool Read(const std::string& id, void* out, int size) override;
    bool Write(const std::string& id, const void* value, int size) override;
    bool IsError() const { return error_.load(); }

    std::vector<MethodEntry>& Methods() override;

private:
    static bool IdEqual(const std::string& a, const std::string& b);  // ??????????????????
    TS7Client plc_;
    std::string ip_;
    int rack_ = 0;
    int slot_ = 0;
    std::atomic<bool> error_{false};
};

}  // namespace device
}  // namespace wolif
#endif