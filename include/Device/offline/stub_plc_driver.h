/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

/**
 * @file
 * @brief Offline stub of PLC driver (same meta names, simulated values).
 */
#ifndef __WOLIF_CENTER_CONTROL_DEVICE_OFFLINE_STUB_PLC_DRIVER_H__
#define __WOLIF_CENTER_CONTROL_DEVICE_OFFLINE_STUB_PLC_DRIVER_H__
// ============================================================
// ???????????? ?? PLC ?????????Stub???header-only???????????? snap7???
// ?????? PlcDriver ??????????????????????????????
//   - PointTableStrategy("plc")???plc.read.* / plc.write.*???????????? id???
//   - SemanticStrategy???plc.open / plc.close
// Read ????????????????????????Write ????????????????????????????????????
// ============================================================
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "Device/device_strategy.h"
#include "Method/meta.h"
#include "Event/events.h"
#include "Event/event_bus.h"

namespace wolif {
namespace device {

class StubPlcDriver : public IDeviceExt, public IMethodProvider {
public:
    StubPlcDriver() {
        AddStrategy(std::make_shared<PointTableStrategy>("plc"));
        AddStrategy(std::make_shared<SemanticStrategy>());
    }

    bool Open() override {
        wolif::event::DeviceOnlineEvent ev;
        ev.device = "PLC";
        ev.ip = "127.0.0.1";
        wolif::event::EventBus::instance().publish(wolif::event::topic::kDeviceOnline, ev);
        return true;
    }
    void Close() override {
        wolif::event::DeviceOfflineEvent ev;
        ev.device = "PLC";
        ev.reason = "stub close";
        wolif::event::EventBus::instance().publish(wolif::event::topic::kDeviceOffline, ev);
    }

    const std::vector<device_abstraction::DataPoint>& DataPoints() const override {
        // ?????? PLC ?????????device.cpp PLCDevice::BuildAddressTable???id ????????????
        static const std::vector<device_abstraction::DataPoint> table = {
            {"Function_state",  device_abstraction::Access::READ, 1, 0,  1, device_abstraction::DataType::U8,  "????????????"},
            {"Aubo_state",      device_abstraction::Access::READ, 1, 1,  1, device_abstraction::DataType::U8,  "Aubo??????"},
            {"Rotary_state",    device_abstraction::Access::READ, 1, 2,  1, device_abstraction::DataType::U8,  "???????????????"},
            {"Work_state",      device_abstraction::Access::READ, 1, 3,  1, device_abstraction::DataType::U8,  "????????????"},
            {"Flexiv_state",    device_abstraction::Access::READ, 1, 4,  1, device_abstraction::DataType::U8,  "????????????"},
            {"Error_state",     device_abstraction::Access::READ, 1, 5,  1, device_abstraction::DataType::U8,  "????????????"},
            {"Tool_pos_state",  device_abstraction::Access::READ, 1, 6,  1, device_abstraction::DataType::U8,  "??????????????????"},
            {"Motor_voltage",   device_abstraction::Access::READ, 1, 8,  2, device_abstraction::DataType::I16, "????????????"},
            {"Motor_current",   device_abstraction::Access::READ, 1, 10, 2, device_abstraction::DataType::I16, "????????????"},
            {"Motor_pwm",       device_abstraction::Access::READ, 1, 12, 2, device_abstraction::DataType::I16, "??????PWM"},
            {"Motor_accuracy",  device_abstraction::Access::READ, 1, 14, 2, device_abstraction::DataType::I16, "????????????"},
            {"Motor_is_true_speed", device_abstraction::Access::READ, 1, 16, 2, device_abstraction::DataType::I16, "??????????????????"},
            {"Motor_speed",     device_abstraction::Access::READ, 1, 18, 2, device_abstraction::DataType::I16, "????????????"},
            {"Motor_temperature", device_abstraction::Access::READ, 1, 20, 2, device_abstraction::DataType::I16, "????????????"},
            {"Motor_params",    device_abstraction::Access::READ, 1, 22, 2, device_abstraction::DataType::I16, "????????????????????? meta::kPlcReadMotorParams???"},

            {"Function",        device_abstraction::Access::WRITE, 2, 0,  1, device_abstraction::DataType::U8,  "????????????"},
            {"Aubo_tpos",       device_abstraction::Access::WRITE, 2, 1,  1, device_abstraction::DataType::U8,  "Aubo????????????"},
            {"Rotary_tpos",     device_abstraction::Access::WRITE, 2, 2,  4, device_abstraction::DataType::I32, "?????????????????????"},
            {"Rotary_trig",     device_abstraction::Access::WRITE, 2, 6,  1, device_abstraction::DataType::U8,  "???????????????"},
            {"Program_num",     device_abstraction::Access::WRITE, 2, 7,  1, device_abstraction::DataType::U8,  "???????????????"},
            {"Flexiv_trig",     device_abstraction::Access::WRITE, 2, 8,  1, device_abstraction::DataType::U8,  "????????????"},
            {"Program_pos",     device_abstraction::Access::WRITE, 2, 9,  1, device_abstraction::DataType::U8,  "??????????????????"},
            {"Work_trig",       device_abstraction::Access::WRITE, 2, 10, 1, device_abstraction::DataType::U8,  "????????????"},
            {"Error",           device_abstraction::Access::WRITE, 2, 11, 1, device_abstraction::DataType::U8,  "????????????"},
            {"Motor_pwm_cmd",   device_abstraction::Access::WRITE, 2, 12, 2, device_abstraction::DataType::I16, "??????PWM??????"},
        };
        return table;
    }

    bool Read(const std::string& id, void* out, int size) override {
        (void)id;
        if (size == 1)      *static_cast<uint8_t*>(out)  = 3;   // ???????????????
        else if (size == 4) *static_cast<int32_t*>(out)  = 0;
        return true;
    }

    bool Write(const std::string& id, const void* v, int size) override {
        const auto* p = static_cast<const uint8_t*>(v);
        writes_[id].assign(p, p + size);                       // ????????????????????????
        return true;
    }

    // ???????????????????????????/?????????
    bool LastWrite(const std::string& id, uint8_t& out) const {
        auto it = writes_.find(id);
        if (it == writes_.end() || it->second.empty()) return false;
        out = it->second[0];
        return true;
    }

    std::vector<MethodEntry>& Methods() override {
        static std::vector<MethodEntry> ret = {
            {meta::kPlcOpen, [](meta::MethodRegistry& reg) {
                reg.regist(meta::kPlcOpen, std::function<bool(std::string, int, int)>(
                    [](std::string ip, int r, int s) {
                        (void)ip; (void)r; (void)s;
                        return true;                              // ????????????????????????
                    }));
            }},
            {meta::kPlcClose, [this](meta::MethodRegistry& reg) {
                reg.regist(meta::kPlcClose, std::function<void()>(
                    [this] { Close(); }));
            }},
        };
        return ret;
    }

private:
    std::map<std::string, std::vector<uint8_t>> writes_;
};

}  // namespace device
}  // namespace wolif
#endif
