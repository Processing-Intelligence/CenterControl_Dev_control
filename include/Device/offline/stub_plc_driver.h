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
            {"function_state",  device_abstraction::Access::READ, 1, 0,  1, device_abstraction::DataType::U8,  "????????????"},
            {"aubo_state",      device_abstraction::Access::READ, 1, 1,  1, device_abstraction::DataType::U8,  "Aubo??????"},
            {"rotary_state",    device_abstraction::Access::READ, 1, 2,  1, device_abstraction::DataType::U8,  "???????????????"},
            {"work_state",      device_abstraction::Access::READ, 1, 3,  1, device_abstraction::DataType::U8,  "????????????"},
            {"flexiv_state",    device_abstraction::Access::READ, 1, 4,  1, device_abstraction::DataType::U8,  "????????????"},
            {"error_state",     device_abstraction::Access::READ, 1, 5,  1, device_abstraction::DataType::U8,  "????????????"},
            {"tool_pos_state",  device_abstraction::Access::READ, 1, 1,  1, device_abstraction::DataType::U8,  "??????????????????"},
            {"motor_voltage",   device_abstraction::Access::READ, 1, 8,  2, device_abstraction::DataType::I16, "????????????"},
            {"motor_current",   device_abstraction::Access::READ, 1, 10, 2, device_abstraction::DataType::I16, "????????????"},
            {"motor_pwm",       device_abstraction::Access::READ, 1, 12, 2, device_abstraction::DataType::I16, "??????PWM"},
            {"motor_accuracy",  device_abstraction::Access::READ, 1, 14, 2, device_abstraction::DataType::I16, "????????????"},
            {"motor_is_true_speed", device_abstraction::Access::READ, 1, 16, 2, device_abstraction::DataType::I16, "??????????????????"},
            {"motor_speed",     device_abstraction::Access::READ, 1, 18, 2, device_abstraction::DataType::I16, "????????????"},
            {"motor_temperature", device_abstraction::Access::READ, 1, 20, 2, device_abstraction::DataType::I16, "????????????"},
            {"motor_params",    device_abstraction::Access::READ, 1, 22, 2, device_abstraction::DataType::I16, "????????????????????? meta::kPlcReadMotorParams???"},

            {"function",        device_abstraction::Access::WRITE, 2, 0,  1, device_abstraction::DataType::U8,  "????????????"},
            {"aubo_tpos",       device_abstraction::Access::WRITE, 2, 1,  1, device_abstraction::DataType::U8,  "Aubo????????????"},
            {"rotary_tpos",     device_abstraction::Access::WRITE, 2, 2,  4, device_abstraction::DataType::I32, "?????????????????????"},
            {"rotary_trig",     device_abstraction::Access::WRITE, 2, 6,  1, device_abstraction::DataType::U8,  "???????????????"},
            {"program_num",     device_abstraction::Access::WRITE, 2, 7,  1, device_abstraction::DataType::U8,  "???????????????"},
            {"flexiv_trig",     device_abstraction::Access::WRITE, 2, 8,  1, device_abstraction::DataType::U8,  "????????????"},
            {"program_pos",     device_abstraction::Access::WRITE, 2, 9,  1, device_abstraction::DataType::U8,  "??????????????????"},
            {"work_trig",       device_abstraction::Access::WRITE, 2, 10, 1, device_abstraction::DataType::U8,  "????????????"},
            {"error",           device_abstraction::Access::WRITE, 2, 11, 1, device_abstraction::DataType::U8,  "????????????"},
            {"motor_pwm_cmd",   device_abstraction::Access::WRITE, 2, 12, 2, device_abstraction::DataType::I16, "??????PWM??????"},
        };
        return table;
    }

    bool Read(const std::string& id, void* out, int size) override {
        if (size != 1) {
            if (size == 4) *static_cast<int32_t*>(out) = 0;
            return true;
        }
        uint8_t val = 6;  // default: return 6 so all waitFor succeed
        if (id == "function_state") val = 6;      // PrepareNode waits for 6
        else if (id == "tool_pos_state") val = 1;  // ToolChangeNode waits for 1
        else if (id == "work_state") val = 1;     // running
        else if (id == "flexiv_state") val = 6;    // PostNode waits for 6
        *static_cast<uint8_t*>(out) = val;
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
