/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

#include "Device/flexiv_driver.h"

#include "Device/device_meta_ext.h"
#include "Method/meta.h"

namespace wolif {
namespace device {

std::vector<MethodEntry>& FlexivDriver::Methods() {
    std::vector<MethodEntry> ret = {
        {meta::kFlexivOpen, [this](meta::MethodRegistry& reg) {
            reg.regist(meta::kFlexivOpen, std::function<int(std::string, int)>(
                [](std::string ip, int port) { return OpenModbus(ip, port); }));
        }},
        {meta::kFlexivClose, [this](meta::MethodRegistry& reg) {
            reg.regist(meta::kFlexivClose, std::function<void()>(
                [] { CloseModbus(); }));
        }},
        {meta::kFlexivGetGrindTerm, [this](meta::MethodRegistry& reg) {
            reg.regist(meta::kFlexivGetGrindTerm,
                std::function<uint8_t(std::vector<double>, double, std::atomic<int>&)>(
                    [](std::vector<double> pz, double gtc, std::atomic<int>& ss) {
                        return GetGrindTerminationSignal(pz, gtc, ss); }));
        }},
        {meta::kFlexivGetCutTerm, [this](meta::MethodRegistry& reg) {
            reg.regist(meta::kFlexivGetCutTerm,
                std::function<uint8_t(double, std::atomic<int>&)>(
                    [](double ctc, std::atomic<int>& ss) {
                        return GetCutTerminationSignal(ctc, ss); }));
        }},
        {meta::kFlexivGetGrindRef, [this](meta::MethodRegistry& reg) {
            reg.regist(meta::kFlexivGetGrindRef,
                std::function<std::vector<double>(std::atomic<int>&)>(
                    [](std::atomic<int>& ss) {
                        return GetGrindReferenceTrajectory(ss); }));
        }},
        {meta::kFlexivGetCutRef, [this](meta::MethodRegistry& reg) {
            reg.regist(meta::kFlexivGetCutRef,
                std::function<std::vector<double>(std::atomic<int>&)>(
                    [](std::atomic<int>& ss) {
                        return GetCutReferenceTrajectory(ss); }));
        }},
        {meta::kFlexivGetGridWear, [this](meta::MethodRegistry& reg) {
            reg.regist(meta::kFlexivGetGridWear,
                std::function<std::tuple<int, double>()>(
                    [] { return GetGridWear(); }));
        }},
        {meta::kFlexivGetCutWear, [this](meta::MethodRegistry& reg) {
            reg.regist(meta::kFlexivGetCutWear,
                std::function<std::tuple<int, double>()>(
                    [] { return GetCutWear(); }));
        }},
        {meta::kFlexivTest, [this](meta::MethodRegistry& reg) {
            reg.regist(meta::kFlexivTest, std::function<int()>(
                [] { return TestModbus(); }));
        }},
    };
    return ret;
}

}  // namespace device
}  // namespace wolif
