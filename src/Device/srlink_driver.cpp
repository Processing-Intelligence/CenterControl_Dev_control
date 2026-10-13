/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

#include "Device/srlink_driver.h"

#include "Method/meta.h"

namespace wolif {
namespace device {

std::vector<MethodEntry>& SrlinkDriver::Methods() {
    std::vector<MethodEntry> ret = {
        {meta::kSrlGetLink, [](meta::MethodRegistry& reg) {
            reg.regist(meta::kSrlGetLink,
                std::function<std::tuple<int, int>(
                    std::string, double, double, std::vector<int>&, std::vector<int>&)>(
                    [](std::string ip, double mc, double mi,
                       std::vector<int>& data, std::vector<int>& usedata) {
                        return GetLink(ip, mc, mi, data, usedata); }));
        }},
        {meta::kSrlGetLinkErrorCorrection, [](meta::MethodRegistry& reg) {
            reg.regist(meta::kSrlGetLinkErrorCorrection,
                std::function<std::tuple<int, std::vector<double>>(
                    std::string, std::vector<int>&, std::vector<int>&)>(
                    [](std::string ip, std::vector<int>& data, std::vector<int>& usedata) {
                        return GetLinkForErrorCorrection(ip, data, usedata); }));
        }},
        {meta::kSrlGetLinkHigh, [](meta::MethodRegistry& reg) {
            reg.regist(meta::kSrlGetLinkHigh,
                std::function<std::tuple<int, double>(
                    std::string, std::vector<int>&, std::vector<int>&)>(
                    [](std::string ip, std::vector<int>& data, std::vector<int>& usedata) {
                        return GetLinkForHigh(ip, data, usedata); }));
        }}
    };
    return ret;
}

}  // namespace device
}  // namespace wolif
