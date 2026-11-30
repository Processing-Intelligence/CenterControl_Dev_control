/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

/**
 * @file
 * @brief C-style C interface exposed to the Qt UI layer (motor params, recipe, tool magazine, camera, PLC/Flexiv/SRLink wrappers).
 */

/*
 * CenterControlInterface.h
 *
 *  Created on: 2025??????2??????25??????
 *      Author: HanBing
 */

#pragma once
#include <cstddef>
#include <iostream>
#include <string>
#include <unistd.h>
#include <stdint.h>
#include <iostream>
#include <sstream>
#include <thread>
#include <mutex>
#include <vector>
#include <chrono>
#include <atomic>
#include <chrono>
#include <ctime>
#include "image_processing.h"
#include "PLC.h"
#include "Configure.h"
#include "ToolMagazine.h"
#include <thread>
#include <ctime>
#define WaitSleep \
do { \
    for (int i=0;(i<5)&&IsRun;i++) \
    { \
        usleep(100000); \
    }\
}while(0)

class CenterControl {
public:
    CenterControl(){stop_state.store(0);is_init.store(false);process_index=0;state.store(0xFF);error.store(0);};
    ~CenterControl(){};
    bool Init(int log_leve);
    void Close();
    bool IsWorkStop();
    int WaitWorkStart();
    void SetCmd(int cmd);
    int GetCmdState();
    int GetProcessIndex();
    uint8_t GetRunState();
    uint8_t GetError();
    int RunList(int list_pos=0);
    int CoarseLocalizationUnit();
    int PrecisionLocalizationUnit(int32_t data);
    int RotateUnit(int32_t data);
    int GrindUnit(int32_t data);
    int CutUnit(int32_t data);
    int ToolChangUnit(int32_t data);
    int ToolInspectionUnit(int32_t data,bool& is_change_tool);
    int FlipWorkpieceUnit();
    int FinishWorkpieceUnit();
    int ErrorCorrectionUnit(int32_t data);
    int InsertGrindReferenceTrajectoryUnit(int32_t data);
    int DeleteGrindReferenceTrajectoryUnit(int32_t data);
    int GetGrindPos(uint16_t &data);
    int GetCutPos(uint16_t &data);
    int GetGrindToolNum(std::vector<int>& data);
    int GetCutToolNum(std::vector<int>& data);
    int ReplenishTool(int32_t data);
    int ClearTool(int32_t data);
    int FlexivTest();
    int ProcessListTest();
    int ToolMagazineTest();
    int GetMotorParams(std::map<std::string, double>& params);
    int SetAutoMotorPWM(int16_t pwm);
    int WriteManualMotorPWM(int16_t pwm);
    int UpdateToolMagazine();

    int TaskRun(int type,int param=0);

    // ---- SRLink 线扫相机测试（UI 测试页入口；复用在线相机同一套实现）----
    /// 连接相机并进入无限扫描。返回 0 成功；<0 失败。
    int  SrlTestOpen(const std::string& ip, int deviceId = 0, int timeoutMs = 2000);
    /// 在线状态。1=在线 0=离线。
    int  SrlTestStatus();
    /// 取最新一行做位置测量（兼容 GetLink 语义）。返回 0 成功；<0 失败。
    int  SrlTestMeasure(double mapcoeff, double mapcoeffinit,
                        std::vector<int>& data, std::vector<int>& usedata);
    /// 停止扫描。返回 0 成功；<0 失败。
    int  SrlTestStop();
    /// 断开连接。
    void SrlTestClose();

    Config::SystemConfig* GetSystemConfig();

private:
    Config::SystemConfig cdata;
    plc::PLC dplc;
    std::atomic<int> stop_state; //0:run  ;1:stop; 2:suspend; 3: abnormal stop
    std::atomic<uint8_t> state;
    std::atomic<uint8_t> error;
    std::atomic<bool> is_init;
    uint32_t process_index;
    Tool::ToolMagazine tool;
    std::thread th_handle;
    std::string get_system_time();
    int16_t auto_motor_pwm = -1000;

    void poll_error();
};
