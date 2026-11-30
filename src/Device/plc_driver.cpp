/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

#include "Device/plc_driver.h"

#include "Method/meta.h"

namespace wolif {
namespace device {

PlcDriver::PlcDriver() {
    AddStrategy(std::make_shared<PointTableStrategy>("plc"));
    AddStrategy(std::make_shared<SemanticStrategy>());
}

bool PlcDriver::Open(const std::string& ip, int rack, int slot) {
    if (0 == plc_.ConnectTo(ip.c_str(), rack, slot)) {
        error_.store(false);
        return true;
    }
    error_.store(true);
    return false;
}

void PlcDriver::Close() {
    plc_.Disconnect();
}

const std::vector<device_abstraction::DataPoint>& PlcDriver::DataPoints() const {
    // 复用 device.cpp 中 PLCDevice 的点表（同一张地址表，单一事实来源）
    static const auto& table = device_abstraction::PLCDevice().DataPoints();
    return table;
}

bool PlcDriver::Read(const std::string& id, void* out, int size) {
    if (error_.load()) return false;
    for (const auto& dp : DataPoints()) {
        if (dp.access == device_abstraction::Access::READ
            && dp.size == size && IdEqual(dp.id, id)) {
            if (0 != plc_.DBRead(dp.db, dp.start, dp.size, out)) {
                error_.store(true);
                return false;
            }
            return true;
        }
    }
    return false;
}

bool PlcDriver::Write(const std::string& id, const void* value, int size) {
    if (error_.load()) return false;
    for (const auto& dp : DataPoints()) {
        if (dp.access == device_abstraction::Access::WRITE
            && dp.size == size && IdEqual(dp.id, id)) {
            if (0 != plc_.DBWrite(dp.db, dp.start, dp.size,
                                  const_cast<void*>(value))) {
                error_.store(true);
                return false;
            }
            return true;
        }
    }
    return false;
}

bool PlcDriver::IdEqual(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i]))
            != std::tolower(static_cast<unsigned char>(b[i]))) return false;
    }
    return true;
}

std::vector<MethodEntry>& PlcDriver::Methods() {
    static std::vector<MethodEntry> ret = {
        {meta::kPlcOpen, [this](meta::MethodRegistry& reg) {
            reg.regist(meta::kPlcOpen, std::function<bool(std::string, int, int)>(
                [this](std::string ip, int r, int s) { return Open(ip, r, s); }));
        }},
        {meta::kPlcClose, [this](meta::MethodRegistry& reg) {
            reg.regist(meta::kPlcClose, std::function<void()>(
                [this] { Close(); }));
        }},
    };
    return ret;
}

}  // namespace device
}  // namespace wolif
