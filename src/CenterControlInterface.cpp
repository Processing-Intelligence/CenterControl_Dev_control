/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

/*
 * CenterControlInterface.cpp
 *
 *  Created on: 2025��2��25��
 *      Author: HanBing
 */
#include "cc_log.h"
#include "CenterControlInterface.h"
#include "camera.h"
#include "srlink.h"
#include "flexiv.h"
#include "Device/srlink_online.h"
#include "Device/srlink_measure.h"
#include <math.h>
#include "Timer.h"
#include <fstream>
#include <nlohmann/json.hpp>
#include "Event/event_bus.h"
#include "Event/events.h"

// 事件总线安全守卫：保存订阅句柄，避免析构
static wolif::event::SubscriptionHandle g_flexivOfflineSub;
static wolif::event::SubscriptionHandle g_flexivErrorSub;

// 统一急停动作：Flexiv 停止 + Error=4
// 自由函数访问不到成员 dplc，由事件回调（成员函数内的 lambda）显式传入；
// 直接调用 Write* 即强制写入，语义等同 ForceSetPLC，不受 IsRun 影响。
static void FlexivEmergencyStop(plc::PLC& plc_dev, const std::string& reason) {
    CC::Log::Error("[SafetyGuard] Flexiv emergency stop: {}", reason);
    // 发 FlexivTrig=2（打磨/切割停止），Error=4（通讯异常）
    plc_dev.WriteFlexivTrig(2);
    usleep(200000);  // 200ms 等待 PLC 处理
    plc_dev.WriteError(4);
}

#define DIST(act)  \
    {              \
        if (IsRun) \
        {          \
            act;   \
        }          \
    }

#define IMPRES(res) std::get<0>(res)
#define IMPVALUE(res) std::get<1>(res)

#define SleepMs(data)                           \
    do                                          \
    {                                           \
        for (int i = 0; i < data && IsRun; i++) \
        {                                       \
            usleep(1000);                       \
        }                                       \
    } while (0)

#define IsRun (!IsWorkStop())

#define TOS 360000

#define IsTimeOut(timeout) ((std::chrono::duration<double>(std::chrono::high_resolution_clock::now() - starttime).count() > timeout) && timeout)

#define TimeOut(timeout, func)                                      \
    do                                                              \
    {                                                               \
        auto starttime = std::chrono::high_resolution_clock::now(); \
        func if (IsTimeOut(timeout))                                \
        {                                                           \
            CC::Log::Warn("Time out!");                             \
        }                                                           \
    } while (0)

#define IsPLC(signal, value) (dplc.Read##signal() == (value))

#define GetPLC(signal) (dplc.Read##signal())

#define WaitPLC(signal, value, timeout) \
    TimeOut(timeout, do { \
    if (dplc.Read##signal()==(value)||IsTimeOut(timeout)) \
    { \
         break; \
    } \
    SleepMs(10); } while (IsRun);)

#define WaitPLC2(signal, value1, value2, timeout) \
    TimeOut(timeout, do { \
    if (dplc.Read##signal()==(value1)||dplc.Read##signal()==(value2)||IsTimeOut(timeout)) \
    { \
         break; \
    } \
    SleepMs(10); } while (IsRun);)

#define SetPLC(signal, value)          \
    do                                 \
    {                                  \
        if (IsRun)                     \
        {                              \
            dplc.Write##signal(value); \
        }                              \
    } while (0)

#define ForceSetPLC(signal, value)     \
    do                                 \
    {                                  \
        {                              \
            dplc.Write##signal(value); \
        }                              \
    } while (0)

bool CenterControl::Init(int log_leve)
{
    struct stat fileInfo;
    // stat 函数获取路径信息，返回 0 表示成功
    if (stat("./log/", &fileInfo) != 0)
    {
        return false; // 路径不存在或无法访问
    }
    CC::Log::InitLog("CenterControl", "./log/");

    CC::Log::SetLevel(spdlog::level::level_enum(log_leve));
    CC::Log::Info("=<Stert CenterControl>=");
    CC::Log::Info("Init:start");

    CC::Log::Info("Init:Initconfig.InitConfig()");
    int ret = cdata.InitConfig();
    if (0 != ret)
    {
        CC::Log::Error("Init:config.InitConfig() filure");
        return false;
    }
    CC::Log::Info("Init:cdata.InitData()");
    ret = cdata.InitData();
    if (0 != ret)
    {
        CC::Log::Error("Init:cdata.InitData() filure");
        return false;
    }
    CC::Log::Info("Init:cdata.InitProcess()");
    ret = cdata.InitProcess();
    if (0 != ret)
    {
        CC::Log::Error("Init:cdata.InitProcess() filure");
        return false;
    }
    CC::Log::Info("Init:tool.InitToolMagazine()");
    ret = tool.InitToolMagazine();
    if (0 != ret)
    {
        CC::Log::Error("Init:tool.InitToolMagazine() filure");
        return false;
    }

    process_index = 0;

    CC::Log::Info("Init: start poll_error()");
    th_handle = std::thread(&CenterControl::poll_error, this);

    // 添加超时：最多等待10秒
    const int MAX_WAIT_SECONDS = 10;
    int waited_seconds = 0;

    while (!is_init.load() && waited_seconds < MAX_WAIT_SECONDS)
    {
        sleep(1);
        waited_seconds++;
        CC::Log::Debug("等待PLC连接... 已等待 {} 秒", waited_seconds);
    }

    if (!is_init.load())
    {
        CC::Log::Warn("PLC连接超时，继续运行（离线模式）");
        // 强制设置为初始化完成
        is_init.store(true);
        error.store(0xFF); // 标记为错误状态
    }
    else
    {
        CC::Log::Info("PLC连接成功");
    }

    CC::Log::Info("Init: subscribe flexiv safety guard events");

    // 订阅 flexiv 设备离线事件 → 统一急停
    g_flexivOfflineSub = i_Event_Bus.subscribe<wolif::event::DeviceOfflineEvent>(
        wolif::event::topic::kDeviceOffline,
        [this](const wolif::event::DeviceOfflineEvent& ev) {
            if (ev.device == "flexiv") {
                FlexivEmergencyStop(dplc, "flexiv offline: " + ev.reason);
            }
        });

    // 订阅 flexiv 错误事件（不可恢复）→ 统一急停
    g_flexivErrorSub = i_Event_Bus.subscribe<wolif::event::ErrorEvent>(
        wolif::event::topic::kErrorRaised,
        [this](const wolif::event::ErrorEvent& ev) {
            if (ev.source == "flexiv" && !ev.recoverable) {
                FlexivEmergencyStop(dplc, "flexiv error: " + ev.message);
            }
        });

    CC::Log::Info("Init:finish");
    return true;
}

void CenterControl::Close()
{
    is_init = false;
    if (th_handle.joinable())
    {
        th_handle.join();
    }
    dplc.Close();
}

bool CenterControl::IsWorkStop()
{
    while (2 == GetCmdState())
    {
        usleep(10000);
    }
    return 0 != GetCmdState();
}

int CenterControl::WaitWorkStart()
{
    while (!IsWorkStop())
    {
        if (dplc.ReadWorkState())
        {
            break;
        }
        usleep(10000);
    }
    return GetCmdState();
}

void CenterControl::SetCmd(int cmd)
{
    stop_state.store(cmd);
}

int CenterControl::GetCmdState()
{
    return stop_state.load();
}

int CenterControl::GetProcessIndex()
{
    return process_index;
}

uint8_t CenterControl::GetRunState()
{
    return state.load();
}

uint8_t CenterControl::GetError()
{
    return error.load();
}

int CenterControl::RunList(int list_pos)
{
    if (!is_init)
        return 0;
    DIST(CC::Log::Info("Start RunList()"));
    if (0 != list_pos && (uint32_t)list_pos < cdata.ProcessFlowNum && 3 == cdata.ProcessFlowType(list_pos))
    {
        DIST(CC::Log::Info("RunList: Get All Rotate"));
        int32_t count = 0;
        for (int index = 0; index < list_pos; index++)
        {
            if (3 == cdata.ProcessFlowType(index))
            {
                count += cdata.ProcessFlowTypeData(index);
            }
            if (8 == cdata.ProcessFlowType(index))
            {
                DIST(CC::Log::Info("RunList: SetPLC(Error,9)"));
                SetPLC(Error, 9);
                SleepMs(500);
            }
        }
        DIST(CC::Log::Info("RunList: CoarseLocalizationUnit()"));
        CoarseLocalizationUnit();
        DIST(CC::Log::Info("RunList: PrecisionLocalizationUnit(3)"));
        PrecisionLocalizationUnit(3);
        if (count > 0)
        {
            DIST(CC::Log::Info("RunList: RotateUnit({})", count));
            RotateUnit(count);
        }
    }
    DIST(CC::Log::Info("RunList: Start list from {}", list_pos));
    for (process_index = list_pos; process_index < cdata.ProcessFlowNum && !IsWorkStop(); process_index++)
    {
        DIST(CC::Log::Info("RunList:{}->ProcessFlowType({})", process_index, cdata.ProcessFlowType(process_index)));
        int ret = 0;
        switch (cdata.ProcessFlowType(process_index))
        {
        case 1:
            ret = CoarseLocalizationUnit();
            break;
        case 2:
            ret = PrecisionLocalizationUnit(cdata.ProcessFlowTypeData(process_index));
            break;
        case 3:
            ret = RotateUnit(cdata.ProcessFlowTypeData(process_index));
            break;
        case 4:
            ret = GrindUnit(cdata.ProcessFlowTypeData(process_index));
            break;
        case 5:
            ret = CutUnit(cdata.ProcessFlowTypeData(process_index));
            break;
        case 6:
            ret = ToolChangUnit(cdata.ProcessFlowTypeData(process_index));
            break;
        case 7:
        {
            bool is_change_tool = false;
            ret = ToolInspectionUnit(cdata.ProcessFlowTypeData(process_index), is_change_tool);
            if (is_change_tool && 0 == ret)
            {
                ret = ToolChangUnit(cdata.ProcessFlowTypeData(process_index));
            }
        }
        break;
        case 8:
            ret = FlipWorkpieceUnit();
            break;
        case 9:
            ret = FinishWorkpieceUnit();
            break;
        case 10:
            ret = ErrorCorrectionUnit(cdata.ProcessFlowTypeData(process_index));
            break;
        }
        if (0 != ret)
        {
            break;
        }
    }
    if (process_index == cdata.ProcessFlowNum)
    {
        DIST(CC::Log::Info("End RunList()"));
        process_index = 0;
    }
    else
    {
        DIST(CC::Log::Info("Break RunList()"));
    }

    return GetCmdState();
}

int CenterControl::CoarseLocalizationUnit()
{
    if (!is_init)
        return 0;
    DIST(CC::Log::Info("Start CoarseLocalizationUnit()"));
    DIST(CC::Log::Debug("CoarseLocalization:SetPLC(Function,1)"));
    SetPLC(Function, 1);
    DIST(CC::Log::Debug("CoarseLocalization:WaitPLC(FunctionState,1,TOS)"));
    WaitPLC(FunctionState, 1, TOS);
    DIST(CC::Log::Debug("CoarseLocalization:SetPLC(AuboTpos,2)"));
    SetPLC(AuboTpos, 2);
    DIST(CC::Log::Debug("CoarseLocalization:WaitPLC(AuboState,2,TOS)"));
    WaitPLC(AuboState, 2, TOS);

    while (IsRun)
    {
        DIST(CC::Log::Debug("CoarseLocalization:SetPLC(RotaryTrig,0)"));
        SetPLC(RotaryTrig, 0);
        SleepMs(500);
        DIST(CC::Log::Debug("CoarseLocalization:GetImage()"));
        double coarseaccuracy = cdata.CoarseLocalization("CoarseAccuracy");
        double mapcoeff = cdata.CoarseLocalization("MapCoeff");
        double mapcoeffinit = cdata.CoarseLocalization("MapCoeffInit");
        int coarsesearchcount = cdata.CoarseLocalization("CoarseSearchCount");
        auto ir = GetImage(cdata.ImageProcessing("ip"), cdata.ImageProcessing("port"), mapcoeff, mapcoeffinit, coarsesearchcount);
        if (0 != IMPRES(ir))
        {
            DIST(CC::Log::Debug("CoarseLocalization:GetImage() failure {}", IMPRES(ir)));
            if (-1 == IMPRES(ir))
            {
                DIST(CC::Log::Debug("CoarseLocalization:SetPLC(Error,1)"));
                SetPLC(Error, 1);
            }
            else
            {
                DIST(CC::Log::Debug("CoarseLocalization:SetPLC(Error,3)"));
                SetPLC(Error, 3);
            }
            continue;
        }
        if (abs(IMPVALUE(ir)) < coarseaccuracy)
        {
            DIST(CC::Log::Debug("CoarseLocalization:IMPVALUE({})<coarse_accuracy({})", IMPVALUE(ir), coarseaccuracy));
            break;
        }
        DIST(CC::Log::Debug("CoarseLocalization:SetPLC(RotaryTpos,{})", IMPVALUE(ir)));
        SetPLC(RotaryTpos, IMPVALUE(ir));
        DIST(CC::Log::Debug("CoarseLocalization:SetPLC(RotaryTrig,1)"));
        SetPLC(RotaryTrig, 1);
        DIST(CC::Log::Debug("CoarseLocalization:WaitPLC(RotaryState,1,TOS)"));
        WaitPLC(RotaryState, 1, TOS);
        DIST(CC::Log::Debug("CoarseLocalization:SetPLC(RotaryTpos,0)"));
        SetPLC(RotaryTpos, 0);
    }

    DIST(CC::Log::Debug("CoarseLocalization:SetPLC(AuboTpos,1)"));
    SetPLC(AuboTpos, 1);
    DIST(CC::Log::Debug("CoarseLocalization:WaitPLC(AuboState,1,TOS)"));
    WaitPLC(AuboState, 1, TOS);
    DIST(CC::Log::Debug("CoarseLocalization:SetPLC(Function,0)"));
    SetPLC(Function, 0);
    DIST(CC::Log::Debug("CoarseLocalization:WaitPLC(FunctionState,0,TOS)"));
    WaitPLC(FunctionState, 0, TOS);
    DIST(CC::Log::Info("End CoarseLocalizationUnit()"));
    return GetCmdState();
}

int CenterControl::PrecisionLocalizationUnit(int32_t data)
{
    if (!is_init)
        return 0;
    DIST(CC::Log::Info("Start PrecisionLocalizationUnit()"));
    DIST(CC::Log::Debug("PrecisionLocalization:SetPLC(Function,2)"));
    SetPLC(Function, 2);
    DIST(CC::Log::Debug("PrecisionLocalization:WaitPLC(FunctionState,2,TOS)"));
    WaitPLC(FunctionState, 2, TOS);
    DIST(CC::Log::Debug("PrecisionLocalization:SetPLC(AuboTpos,{})", data));
    SetPLC(AuboTpos, data);
    DIST(CC::Log::Debug("PrecisionLocalization:WaitPLC(AuboState,{},TOS)", data));
    WaitPLC(AuboState, data, TOS);
    //-------------------save data
    CC::Log::Debug("PrecisionLocalization: Save Data define start");
    std::vector<int> tmp;
    std::vector<int> tmp2;
    tmp.clear();
    tmp2.clear();
    int count = 0;
    nlohmann::ordered_json tmp_data;
    std::vector<std::vector<int>> tmp_data2;
    std::vector<std::vector<int>> tmp_data3;
    CC::Log::Debug("PrecisionLocalization: Save Data define end");
    //-------------------
    while (IsRun)
    {
        DIST(CC::Log::Debug("PrecisionLocalization:SetPLC(RotaryTrig,0)"));
        SetPLC(RotaryTrig, 0);
        SleepMs(500);
        DIST(CC::Log::Debug("PrecisionLocalization:GetLink()"));
        double precisionaccuracy = cdata.PrecisionLocalization("PrecisionAccuracy", data);
        double mapcoeff = cdata.PrecisionLocalization("MapCoeff", data);
        double mapcoeffinit = cdata.PrecisionLocalization("MapCoeffInit", data);
        auto ir = GetLink(cdata.LineScanProcessingIP, mapcoeff, mapcoeffinit, tmp, tmp2);
        //-------------------save data
        if (!tmp.empty())
        {
            CC::Log::Debug("PrecisionLocalization: Save Data to json");
            tmp_data["Srlink"][std::to_string(count)] = tmp;
            tmp_data["SrlinkDeal"][std::to_string(count++)] = tmp2;
            tmp_data2.push_back(tmp);
            tmp_data3.push_back(tmp2);
        }
        //-------------------save data
        if (0 != IMPRES(ir))
        {
            DIST(CC::Log::Debug("PrecisionLocalization:GetLink() failure {}", IMPRES(ir)));
            DIST(CC::Log::Debug("PrecisionLocalization:SetPLC(Error,2)"));
            SetPLC(Error, 2);
            continue;
        }
        DIST(CC::Log::Debug("PrecisionLocalization:IMPVALUE({}),precision_accuracy({})", IMPVALUE(ir), precisionaccuracy));
        if (fabs(IMPVALUE(ir)) < precisionaccuracy)
        {
            DIST(CC::Log::Debug("PrecisionLocalization:fabs(IMPVALUE(ir)):{}<precision_accuracy:{}", fabs(IMPVALUE(ir)), precisionaccuracy));
            break;
        }
        int32_t pos = IMPVALUE(ir);
        if (IMPVALUE(ir) > 5000)
            pos = 5000;
        if (IMPVALUE(ir) < -5000)
            pos = -5000;
        DIST(CC::Log::Debug("PrecisionLocalization:SetPLC(RotaryTpos,{})", pos));
        SetPLC(RotaryTpos, pos);
        DIST(CC::Log::Debug("PrecisionLocalization:SetPLC(RotaryTrig,1)"));
        SetPLC(RotaryTrig, 1);
        DIST(CC::Log::Debug("PrecisionLocalization:WaitPLC(RotaryState,1,TOS)"));
        WaitPLC(RotaryState, 1, TOS);
        DIST(CC::Log::Debug("PrecisionLocalization:SetPLC(RotaryTpos,0)"));
        SetPLC(RotaryTpos, 0);
    }
    //-------------------save data
    if (!tmp_data.empty())
    {
        CC::Log::Debug("PrecisionLocalization: Save Data to file");
        std::string tm = get_system_time();
        std::string name = "./tmp/SrlinkData_" + tm + ".json";
        cdata.SaveData(tmp_data, name);
        std::string name2 = "./tmp/SrlinkDataRaw_" + tm + ".csv";
        cdata.SaveData(tmp_data2, name2);
        std::string name3 = "./tmp/SrlinkDataDeal_" + tm + ".csv";
        cdata.SaveData(tmp_data3, name3);
    }

    DIST(CC::Log::Debug("CoarseLocalization:SetPLC(AuboTpos,1)"));
    SetPLC(AuboTpos, 1);
    DIST(CC::Log::Debug("CoarseLocalization:WaitPLC(AuboState,1,TOS)"));
    WaitPLC(AuboState, 1, TOS);
    DIST(CC::Log::Debug("PrecisionLocalization:SetPLC(Function,0)"));
    SetPLC(Function, 0);
    DIST(CC::Log::Debug("CoarseLocalization:WaitPLC(FunctionState,0,TOS)"));
    WaitPLC(FunctionState, 0, TOS);
    DIST(CC::Log::Info("End PrecisionLocalizationUnit()"));
    return GetCmdState();
}

int CenterControl::RotateUnit(int32_t data)
{
    if (!is_init)
        return 0;
    DIST(CC::Log::Info("Start RotateUnit"));
    DIST(CC::Log::Debug("RotateUnit:SetPLC(Function,3)"));
    SetPLC(Function, 3);
    DIST(CC::Log::Debug("RotateUnit:WaitPLC(FunctionState,3,TOS)"));
    WaitPLC(FunctionState, 3, TOS);
    DIST(CC::Log::Debug("RotateUnit:SetPLC(RotaryTpos,{})", data));
    SetPLC(RotaryTpos, data);
    DIST(CC::Log::Debug("RotateUnit:SetPLC(RotaryTrig,0)"));
    SetPLC(RotaryTrig, 0);
    SleepMs(500);
    DIST(CC::Log::Debug("RotateUnit:SetPLC(RotaryTrig,1)"));
    SetPLC(RotaryTrig, 1);
    DIST(CC::Log::Debug("RotateUnit:WaitPLC(RotaryState,1,TOS)"));
    WaitPLC(RotaryState, 1, TOS);
    DIST(CC::Log::Debug("RotateUnit:SetPLC(RotaryTpos,0)"));
    SetPLC(RotaryTpos, 0);
    DIST(CC::Log::Debug("RotateUnit:SetPLC(RotaryTrig,0)"));
    SetPLC(RotaryTrig, 0);
    DIST(CC::Log::Debug("RotateUnit:SetPLC(Function,0)"));
    SetPLC(Function, 0);
    DIST(CC::Log::Debug("RotateUnit:WaitPLC(FunctionState,0,TOS)"));
    WaitPLC(FunctionState, 0, TOS);
    DIST(CC::Log::Info("End RotateUnit"));
    return GetCmdState();
    ;
}
int CenterControl::GrindUnit(int32_t data)
{
    if (!is_init)
        return 0;
    DIST(CC::Log::Info("Start GrindUnit"));
    DIST(CC::Log::Debug("GrindUnit:OpenModbus()"));
    int ret = OpenModbus(cdata.Flexiv("ip"), cdata.Flexiv("port"));
    if (0 != ret)
    {
        DIST(CC::Log::Error("GrindUnit:OpenModbus failure ({})", ret));
        DIST(CC::Log::Debug("GrindUnit:SetPLC(Error,4)"));
        if (0 == GetPLC(ErrorState)) SetPLC(Error, 4);
        // P0：Modbus 连不上就不发 FlexivTrig=4，避免机器人空跑
        return GetCmdState();
    }
    DIST(CC::Log::Debug("GrindUnit:SetPLC(Function,4)"));
    SetPLC(Function, 4);
    DIST(CC::Log::Debug("GrindUnit:WaitPLC(FunctionState,4,TOS)"));
    WaitPLC(FunctionState, 4, TOS);
    //增加写入PWM设定数值
    DIST(CC::Log::Debug("GrindUnit:SetPLC(MotorPWM,{})", auto_motor_pwm));
    SetPLC(MotorPWM, auto_motor_pwm); 
    DIST(CC::Log::Debug("GrindUnit:SetPLC(ProgramNum,{})", data));
    SetPLC(ProgramNum, data);
    DIST(CC::Log::Debug("GrindUnit:SetPLC(FlexivTrig,0)"));
    SetPLC(FlexivTrig, 0);
    SleepMs(500);
    DIST(CC::Log::Debug("GrindUnit:SetPLC(FlexivTrig,4)"));
    SetPLC(FlexivTrig, 4);
    DIST(CC::Log::Debug("GrindUnit:WaitPLC(FlexivState,4,TOS)"));
    WaitPLC(FlexivState, 4, TOS);
    // flexiv data deal
    DIST(CC::Log::Debug("GrindUnit:GetGrindTerminationSignal()"));
    // release 版签名：GetGrindTerminationSignal(ref_pos, gtc, type, offset, posn, stop_state)
    // ref_pos 为参考轨迹线段点集（每 2 点一条线段，mm），来源 data.json grind_reference_trajectories（按程序号）
    std::vector<std::vector<double>> ref_pos;
    try {
        std::ifstream _f("./config/data.json");
        if (_f.is_open()) {
            auto _dat = nlohmann::json::parse(_f);
            if (_dat.contains("grind_reference_trajectories") &&
                _dat["grind_reference_trajectories"].contains(std::to_string(data))) {
                ref_pos = _dat["grind_reference_trajectories"][std::to_string(data)]
                              .get<std::vector<std::vector<double>>>();
            }
        }
    } catch (...) {}
    uint8_t sig = GetGrindTerminationSignal(ref_pos, cdata.TerminationCondition("Position"), data, {}, data, stop_state);
    DIST(CC::Log::Debug("GrindUnit:CloseModbus()"));
    CloseModbus();
    // P0：FlexivTrig 统一发 2（打磨停止/结束），PLC 和非夕都认识。
    // sig=3（参数错误）/ sig=4（通讯失败/超时/卡死）时 PLC 不认识，必须发 2 让机器人停，再补 Error=4 报警。
    uint8_t trig_value = 2;
    if (sig != 2) {
        DIST(CC::Log::Warn("GrindUnit: abnormal sig={}, force FlexivTrig=2 + Error=4", sig));
        if (0 == GetPLC(ErrorState)) SetPLC(Error, 4);
    }
    if (IsRun)
    {
        DIST(CC::Log::Debug("GrindUnit:SetPLC(FlexivTrig,0)"));
        SetPLC(FlexivTrig, 0);
        SleepMs(500);
        DIST(CC::Log::Debug("GrindUnit:SetPLC(FlexivTrig,{})", trig_value));
        SetPLC(FlexivTrig, trig_value);
    }
    else
    {
        CC::Log::Debug("GrindUnit:ForceSetPLC(FlexivTrig,0)");
        ForceSetPLC(FlexivTrig, 0);
        SleepMs(500);
        CC::Log::Debug("GrindUnit:ForceSetPLC(FlexivTrig,{})", trig_value);
        ForceSetPLC(FlexivTrig, trig_value);
    }

    DIST(CC::Log::Debug("GrindUnit:WaitPLC(FlexivState,0,TOS)"));
    WaitPLC(FlexivState, 0, TOS);
    DIST(CC::Log::Debug("GrindUnit:SetPLC(ProgramNum,0)"));
    SetPLC(ProgramNum, 0);
    DIST(CC::Log::Debug("GrindUnit:SetPLC(Function,0)"));
    SetPLC(Function, 0);
    DIST(CC::Log::Debug("GrindUnit:WaitPLC(FunctionState,0,TOS)"));
    WaitPLC(FunctionState, 0, TOS);
    DIST(CC::Log::Info("End GrindUnit"));
    return GetCmdState();
}
int CenterControl::CutUnit(int32_t data)
{
    if (!is_init)
        return 0;
    DIST(CC::Log::Info("Start CutUnit"));
    DIST(CC::Log::Debug("CutdUnit:OpenModbus()"));
    int ret = OpenModbus(cdata.Flexiv("ip"), cdata.Flexiv("port"));
    if (0 != ret)
    {
        DIST(CC::Log::Error("CutdUnit:OpenModbus failure ({})", ret));
        // P0：OpenModbus 失败直接中断，不发 FlexivTrig=5
        // 急停由事件总线安全守卫统一处理
        SetPLC(Error, 4);
        return GetCmdState();
    }
    DIST(CC::Log::Debug("CutdUnit:SetPLC(Function,5)"));
    SetPLC(Function, 5);
    DIST(CC::Log::Debug("CutdUnit:WaitPLC(FunctionState,5,TOS)"));
    WaitPLC(FunctionState, 5, TOS);
    //增加写入PWM设定数值
    DIST(CC::Log::Debug("CutdUnit:SetPLC(MotorPWM,{})", auto_motor_pwm));
    SetPLC(MotorPWM, auto_motor_pwm);
    DIST(CC::Log::Debug("CutdUnit:SetPLC(ProgramNum,{})", data));
    SetPLC(ProgramNum, data);
    DIST(CC::Log::Debug("CutdUnit:SetPLC(FlexivTrig,0)"));
    SetPLC(FlexivTrig, 0);
    SleepMs(500);
    DIST(CC::Log::Debug("CutdUnit:SetPLC(FlexivTrig,5)"));
    SetPLC(FlexivTrig, 5);
    DIST(CC::Log::Debug("CutdUnit:WaitPLC(FlexivState,5,TOS)"));
    WaitPLC(FlexivState, 5, TOS);
    // flexiv data deal
    DIST(CC::Log::Debug("CutdUnit:GetCutTerminationSignal()"));
    uint8_t sig = GetCutTerminationSignal(cdata.TerminationCondition("Force"), stop_state);
    DIST(CC::Log::Debug("CutdUnit:CloseModbus()"));
    CloseModbus();
    // P0：sig 异常时统一发 FlexivTrig=2 停止（正常完成也是 2）
    if (sig != 2) {
        CC::Log::Error("CutdUnit abnormal termination signal sig={}, force FlexivTrig=2", sig);
    }
    if (IsRun)
    {
        DIST(CC::Log::Debug("CutdUnit:SetPLC(FlexivTrig,0)"));
        SetPLC(FlexivTrig, 0);
        SleepMs(500);
        DIST(CC::Log::Debug("CutdUnit:SetPLC(FlexivTrig,2)"));
        SetPLC(FlexivTrig, 2);
    }
    else
    {
        CC::Log::Debug("CutdUnit:ForceSetPLC(FlexivTrig,0)");
        ForceSetPLC(FlexivTrig, 0);
        SleepMs(500);
        CC::Log::Debug("CutdUnit:ForceSetPLC(FlexivTrig,2)");
        ForceSetPLC(FlexivTrig, 2);
    }
    DIST(CC::Log::Debug("CutdUnit:WaitPLC(FlexivState,0,TOS)"));
    WaitPLC(FlexivState, 0, TOS);
    DIST(CC::Log::Debug("CutdUnit:SetPLC(ProgramNum,0)"));
    SetPLC(ProgramNum, 0);
    DIST(CC::Log::Debug("CutdUnit:SetPLC(Function,0)"));
    SetPLC(Function, 0);
    DIST(CC::Log::Debug("CutdUnit:WaitPLC(FunctionState,0,TOS)"));
    WaitPLC(FunctionState, 0, TOS);
    DIST(CC::Log::Info("End CutUnit"));
    return GetCmdState();
}
int CenterControl::ToolChangUnit(int32_t data)
{
    if (!is_init)
        return 0;
    DIST(CC::Log::Info("Start ToolChangUnit"));
    DIST(CC::Log::Debug("ToolChangUnit:SetPLC(Function,6)"));
    SetPLC(Function, 6);
    DIST(CC::Log::Debug("ToolChangUnit:WaitPLC(FunctionState,6,TOS)"));
    WaitPLC(FunctionState, 6, TOS);
    DIST(CC::Log::Debug("ToolChangUnit:SetPLC(ProgramNum,{})", data));
    SetPLC(ProgramNum, data);

    //
    do
    {
        DIST(CC::Log::Debug("ToolChangUnit:tool.GetToolPos({}))", data));
        uint8_t pos = tool.GetToolPos(data);
        if (0 == pos)
        {
            DIST(CC::Log::Error("ToolChangUnit:tool.GetToolPos()=0)", pos));
            DIST(CC::Log::Debug("ToolChangUnit:SetPLC(Error,8)"));
            SetPLC(Error, 8);
        }
        DIST(CC::Log::Debug("ToolChangUnit:SetPLC(ProgramPos,{})", pos));
        SetPLC(ProgramPos, pos);
        DIST(CC::Log::Debug("ToolChangUnit:SetPLC(FlexivTrig,0)"));
        SetPLC(FlexivTrig, 0);
        SleepMs(500);
        DIST(CC::Log::Debug("ToolChangUnit:SetPLC(FlexivTrig,6)"));
        SetPLC(FlexivTrig, 6);
        SleepMs(500);
        DIST(CC::Log::Debug("ToolChangUnit:WaitPLC2(ToolPosState,1,2,TOS)"));
        WaitPLC2(ToolPosState, 1, 2, TOS);
    } while (IsRun && !IsPLC(ToolPosState, 1));

    DIST(CC::Log::Debug("ToolChangUnit:WaitPLC(FlexivState,6,TOS)"));
    WaitPLC(FlexivState, 6, TOS);
    DIST(CC::Log::Debug("ToolChangUnit:WaitPLC(FlexivState,0,TOS)"));
    WaitPLC(FlexivState, 0, TOS);
    DIST(CC::Log::Debug("ToolChangUnit:SetPLC(ProgramNum,0)"));
    SetPLC(ProgramNum, 0);
    DIST(CC::Log::Debug("ToolChangUnit:SetPLC(ProgramPos,0)"));
    SetPLC(ProgramPos, 0);
    DIST(CC::Log::Debug("ToolChangUnit:SetPLC(Function,0)"));
    SetPLC(Function, 0);
    DIST(CC::Log::Debug("ToolChangUnit:WaitPLC(FunctionState,0,TOS)"));
    WaitPLC(FunctionState, 0, TOS);
    DIST(CC::Log::Info("End ToolChangUnit"));
    return GetCmdState();
}
int CenterControl::ToolInspectionUnit(int32_t data, bool &is_change_tool)
{
    if (!is_init)
        return 0;
    DIST(CC::Log::Info("Start ToolInspectionUnit"));
    DIST(CC::Log::Debug("ToolInspectionUnit:SetPLC(Function,7)"));
    SetPLC(Function, 7);
    DIST(CC::Log::Debug("ToolInspectionUnit:WaitPLC(FunctionState,7,TOS)"));
    WaitPLC(FunctionState, 7, TOS);
    DIST(CC::Log::Debug("ToolInspectionUnit:SetPLC(ProgramNum,{})", data));
    SetPLC(ProgramNum, data);
    DIST(CC::Log::Debug("ToolInspectionUnit:SetPLC(FlexivTrig,0)"));
    SetPLC(FlexivTrig, 0);
    SleepMs(500);
    DIST(CC::Log::Debug("ToolInspectionUnit:SetPLC(FlexivTrig,7)"));
    SetPLC(FlexivTrig, 7);
    DIST(CC::Log::Debug("ToolInspectionUnit:WaitPLC(FlexivState,7,TOS)"));
    WaitPLC(FlexivState, 7, TOS);
    DIST(CC::Log::Debug("ToolInspectionUnit:WaitPLC2(FlexivState,0,1,TOS)"));
    WaitPLC2(FlexivState, 0, 1, TOS);
    if (IsPLC(FlexivState, 0))
    {
        DIST(CC::Log::Debug("ToolInspectionUnit:IsPLC(FlexivState,0)=false"));
        is_change_tool = false;
    }
    else
    {
        DIST(CC::Log::Debug("ToolInspectionUnit:IsPLC(FlexivState,0)=true"));
        is_change_tool = true;
    }
    DIST(CC::Log::Debug("ToolInspectionUnit:SetPLC(ProgramNum,0)"));
    SetPLC(ProgramNum, 0);
    DIST(CC::Log::Debug("ToolInspectionUnit:SetPLC(Function,0)"));
    SetPLC(Function, 0);
    DIST(CC::Log::Debug("ToolInspectionUnit:WaitPLC(FunctionState,0,TOS)"));
    WaitPLC(FunctionState, 0, TOS);
    DIST(CC::Log::Info("End ToolInspectionUnit"));
    return GetCmdState();
}

int CenterControl::FlipWorkpieceUnit()
{
    if (!is_init)
        return 0;
    DIST(CC::Log::Info("Start FlipWorkpieceUnit"));
    DIST(CC::Log::Debug("FlipWorkpieceUnit:SetPLC(Function,8)"));
    SetPLC(Function, 8);
    DIST(CC::Log::Debug("FlipWorkpieceUnit:WaitPLC(FunctionState,8,TOS)"));
    WaitPLC(FunctionState, 8, TOS);
    DIST(CC::Log::Debug("FlipWorkpieceUnit: SetPLC(WorkTrig,8)"));
    SetPLC(WorkTrig, 8);
    DIST(CC::Log::Debug("FlipWorkpieceUnit: WaitPLC(WorkState,0,TOS)"));
    WaitPLC(WorkState, 0, TOS);
    DIST(CC::Log::Debug("FlipWorkpieceUnit:SetPLC(Function,0)"));
    SetPLC(Function, 0);
    DIST(CC::Log::Debug("FlipWorkpieceUnit:WaitPLC(FunctionState,0,TOS)"));
    WaitPLC(FunctionState, 0, TOS);
    DIST(CC::Log::Debug("FlipWorkpieceUnit: WaitPLC(WorkState,1,TOS)"));
    WaitPLC(WorkState, 1, TOS);
    DIST(CC::Log::Info("End FlipWorkpieceUnit"));
    return GetCmdState();
}

int CenterControl::FinishWorkpieceUnit()
{
    if (!is_init)
        return 0;
    DIST(CC::Log::Info("Start FinishWorkpieceUnit"));
    DIST(CC::Log::Debug("FinishWorkpieceUnit:SetPLC(Function,9)"));
    SetPLC(Function, 9);
    DIST(CC::Log::Debug("FinishWorkpieceUnit:WaitPLC(FunctionState,9,TOS)"));
    WaitPLC(FunctionState, 9, TOS);
    DIST(CC::Log::Debug("FinishWorkpieceUnit: SetPLC(WorkTrig,9)"));
    SetPLC(WorkTrig, 9);
    DIST(CC::Log::Debug("FinishWorkpieceUnit: WaitPLC(WorkState,0,TOS)"));
    WaitPLC(WorkState, 0, TOS);
    DIST(CC::Log::Debug("FinishWorkpieceUnit:SetPLC(Function,0)"));
    SetPLC(Function, 0);
    DIST(CC::Log::Debug("FinishWorkpieceUnit:WaitPLC(FunctionState,0,TOS)"));
    WaitPLC(FunctionState, 0, TOS);
    DIST(CC::Log::Info("End FinishWorkpieceUnit"));
    return GetCmdState();
}

int CenterControl::ErrorCorrectionUnit(int32_t data)
{
    if (!is_init)
        return 0;
    DIST(CC::Log::Info("Start ErrorCorrectionUnit()"));
    DIST(CC::Log::Debug("ErrorCorrectionUnit:SetPLC(Function,10)"));
    SetPLC(Function, 10);
    DIST(CC::Log::Debug("ErrorCorrectionUnit:WaitPLC(FunctionState,2,TOS)"));
    WaitPLC(FunctionState, 10, TOS);
    DIST(CC::Log::Debug("ErrorCorrectionUnit:SetPLC(AuboTpos,{})", abs(data)));
    SetPLC(AuboTpos, abs(data));
    DIST(CC::Log::Debug("ErrorCorrectionUnit:WaitPLC(AuboState,{},TOS)", abs(data)));
    WaitPLC(AuboState, abs(data), TOS);
    //-------------------save data
    CC::Log::Debug("ErrorCorrectionUnit: Save Data define start");
    std::vector<int> tmp;
    std::vector<int> tmp2;
    tmp.clear();
    tmp2.clear();
    int count = 0;
    nlohmann::ordered_json tmp_data;
    std::vector<std::vector<int>> tmp_data2;
    std::vector<std::vector<int>> tmp_data3;
    CC::Log::Debug("ErrorCorrectionUnit: Save Data define end");
    //-------------------
    DIST(CC::Log::Debug("ErrorCorrectionUnit:GetLinkForErrorCorrection()"));
    if (data > 0)
    {
        auto ir = GetLinkForErrorCorrection(cdata.LineScanProcessingIP, tmp, tmp2);
        DIST(CC::Log::Debug("ErrorCorrectionUnit:GetLinkForErrorCorrection()={}", IMPRES(ir)));
    }
    else
    {
        auto ir = GetLinkForHigh(cdata.LineScanProcessingIP, tmp, tmp2);
        DIST(CC::Log::Debug("ErrorCorrectionUnit:GetLinkForErrorCorrection()={},{}", IMPRES(ir), IMPVALUE(ir)));
    }

    //-------------------save data
    if (!tmp.empty())
    {
        CC::Log::Debug("ErrorCorrectionUnit: Save Data to json");
        tmp_data["Srlink"][std::to_string(count)] = tmp;
        tmp_data["SrlinkDeal"][std::to_string(count++)] = tmp2;
        tmp_data2.push_back(tmp);
        tmp_data3.push_back(tmp2);

        CC::Log::Debug("ErrorCorrectionUnit: Save Data to file");
        std::string tm = get_system_time();
        std::string name = "./tmp/SrlinkDataEC_" + tm + ".json";
        cdata.SaveData(tmp_data, name);
        std::string name2 = "./tmp/SrlinkDataRawEC_" + tm + ".csv";
        cdata.SaveData(tmp_data2, name2);
        std::string name3 = "./tmp/SrlinkDataDealEc_" + tm + ".csv";
        cdata.SaveData(tmp_data3, name3);
    }

    DIST(CC::Log::Debug("ErrorCorrectionUnit:SetPLC(AuboTpos,1)"));
    SetPLC(AuboTpos, 1);
    DIST(CC::Log::Debug("ErrorCorrectionUnit:WaitPLC(AuboState,1,TOS)"));
    WaitPLC(AuboState, 1, TOS);
    DIST(CC::Log::Debug("PrecisionLocalization:SetPLC(Function,0)"));
    SetPLC(Function, 0);
    DIST(CC::Log::Debug("ErrorCorrectionUnit:WaitPLC(FunctionState,0,TOS)"));
    WaitPLC(FunctionState, 0, TOS);
    DIST(CC::Log::Info("End ErrorCorrectionUnit()"));
    return GetCmdState();
}

int CenterControl::InsertGrindReferenceTrajectoryUnit(int32_t data)
{
    if (!is_init)
        return 0;
    state.store(10);
    DIST(CC::Log::Info("Start InsertGrindReferenceTrajectoryUnit"));
    DIST(CC::Log::Info("InsertGrindReferenceTrajectoryUnit: OpenModbus()"));
    int ret = OpenModbus(cdata.Flexiv("ip"), cdata.Flexiv("port"));
    if (0 != ret)
    {
        DIST(CC::Log::Error("InsertGrindReferenceTrajectoryUnit:OpenModbus failure ({})", ret));
        // P0：OpenModbus 失败直接中断，不发 FlexivTrig=4
        SetPLC(Error, 4);
        return GetCmdState();
    }
    DIST(CC::Log::Debug("InsertGrindReferenceTrajectoryUnit:SetPLC(Function,4)"));
    SetPLC(Function, 4);
    DIST(CC::Log::Debug("InsertGrindReferenceTrajectoryUnit:WaitPLC(FunctionState,4,TOS)"));
    WaitPLC(FunctionState, 4, TOS);
    DIST(CC::Log::Debug("InsertGrindReferenceTrajectoryUnit:SetPLC(ProgramNum,{})", data));
    SetPLC(ProgramNum, data);
    DIST(CC::Log::Debug("InsertGrindReferenceTrajectoryUnit:SetPLC(FlexivTrig,0)"));
    SetPLC(FlexivTrig, 0);
    SleepMs(500);
    DIST(CC::Log::Debug("InsertGrindReferenceTrajectoryUnit:SetPLC(FlexivTrig,4)"));
    SetPLC(FlexivTrig, 4);
    DIST(CC::Log::Debug("InsertGrindReferenceTrajectoryUnit:WaitPLC(FlexivState,4,TOS)"));
    WaitPLC(FlexivState, 4, TOS);
    // flexiv data deal
    DIST(CC::Log::Debug("InsertGrindReferenceTrajectoryUnit:GetCutTerminationSignal()"));
    std::vector<double> pzref = GetGrindReferenceTrajectory(stop_state);
    int sig = 2;
    if (0 != pzref.size())
    {
        DIST(CC::Log::Debug("InsertGrindReferenceTrajectoryUnit:InsertGrindReferenceTrajectory({})", data));
        if (IsRun)
            cdata.InsertGrindReferenceTrajectory(data, pzref);
        sig = 2;
    }
    else
    {
        sig = 3;
        DIST(CC::Log::Debug("InsertGrindReferenceTrajectoryUnit:GetGrindReferenceTrajectory() failure"));
    }
    DIST(CC::Log::Debug("InsertGrindReferenceTrajectoryUnit:CloseModbus()"));
    CloseModbus();
    // P0：sig 异常时统一发 FlexivTrig=2 停止（正常完成也是 2）
    if (sig != 2) {
        CC::Log::Error("InsertGrindReferenceTrajectoryUnit abnormal sig={}, force FlexivTrig=2", sig);
    }
    if (IsRun)
    {
        DIST(CC::Log::Debug("InsertGrindReferenceTrajectoryUnit:SetPLC(FlexivTrig,0)"));
        SetPLC(FlexivTrig, 0);
        SleepMs(500);
        DIST(CC::Log::Debug("InsertGrindReferenceTrajectoryUnit:SetPLC(FlexivTrig,2)"));
        SetPLC(FlexivTrig, 2);
    }
    else
    {
        CC::Log::Debug("InsertGrindReferenceTrajectoryUnit:ForceSetPLC(FlexivTrig,0)");
        ForceSetPLC(FlexivTrig, 0);
        SleepMs(500);
        CC::Log::Debug("InsertGrindReferenceTrajectoryUnit:ForceSetPLC(FlexivTrig,2)");
        ForceSetPLC(FlexivTrig, 2);
    }

    DIST(CC::Log::Debug("InsertGrindReferenceTrajectoryUnit:WaitPLC(FlexivState,0,TOS)"));
    WaitPLC(FlexivState, 0, TOS);
    DIST(CC::Log::Debug("InsertGrindReferenceTrajectoryUnit:SetPLC(ProgramNum,0)"));
    SetPLC(ProgramNum, 0);
    DIST(CC::Log::Debug("InsertGrindReferenceTrajectoryUnit:SetPLC(Function,0)"));
    SetPLC(Function, 0);
    DIST(CC::Log::Debug("InsertGrindReferenceTrajectoryUnit:WaitPLC(FunctionState,0,TOS)"));
    WaitPLC(FunctionState, 0, TOS);
    DIST(CC::Log::Info("End InsertGrindReferenceTrajectoryUnit"));
    state.store(0xFF);
    return GetCmdState();
}

int CenterControl::DeleteGrindReferenceTrajectoryUnit(int32_t data)
{
    if (!is_init)
        return 0;
    DIST(CC::Log::Info("Start InsertGrindReferenceTrajectoryUnit"));
    DIST(CC::Log::Debug("DeleteGrindReferenceTrajectoryUnit:DeleteGrindReferenceTrajectory({})", data));
    cdata.DeleteGrindReferenceTrajectory(data);
    DIST(CC::Log::Info("End InsertGrindReferenceTrajectoryUnit"));
    return 0;
}

int CenterControl::GetGrindPos(uint16_t &data)
{
    if (!is_init)
        return 0;
    DIST(CC::Log::Info("Start GetToolNum"));
    DIST(CC::Log::Debug("GetToolNum:tool.GetToolNum()"));
    int num = tool.GetGrindToolPos();
    DIST(CC::Log::Info("End GetToolNum: num={}", num));
    data = num;
    return 0;
}

int CenterControl::GetCutPos(uint16_t &data)
{
    if (!is_init)
        return 0;
    DIST(CC::Log::Info("Start GetCutPos"));
    DIST(CC::Log::Debug("GetCutPos:tool.GetCutPos()"));
    int num = tool.GetCutToolPos();
    DIST(CC::Log::Info("End GetCutPos: num={}", num));
    data = num;
    return 0;
}

int CenterControl::GetGrindToolNum(std::vector<int> &data)
{
    if (!is_init)
        return 0;
    DIST(CC::Log::Info("Start GetGrindToolNum"));
    DIST(CC::Log::Debug("GetGrindToolNum:tool.GetGrindToolNum()"));
    data = tool.GetGrindTools();
    DIST(CC::Log::Info("End GetGrindToolNum"));
    return 0;
}

int CenterControl::GetCutToolNum(std::vector<int> &data)
{
    if (!is_init)
        return 0;
    DIST(CC::Log::Info("Start GetCutToolNum"));
    DIST(CC::Log::Debug("GetCutToolNum:tool.GetCutToolNum()"));
    data = tool.GetCutTools();
    DIST(CC::Log::Info("End GetCutToolNum"));
    return 0;
}

int CenterControl::ReplenishTool(int32_t data)
{
    if (!is_init)
        return 0;
    DIST(CC::Log::Info("Start ReplenishTool"));

    DIST(CC::Log::Debug("ReplenishTool:tool.ReplenishTool({})", data));
    tool.ReplenishTool((uint16_t)data);
    DIST(CC::Log::Info("End ReplenishTool"));
    return 0;
}

int CenterControl::ClearTool(int32_t data)
{
    if (!is_init)
        return 0;
    DIST(CC::Log::Info("Start ClearTool"));
    DIST(CC::Log::Debug("ClearTool:tool.ClearTool({})", data));
    tool.ClearTool((uint16_t)data);
    DIST(CC::Log::Info("End ClearTool"));
    return 0;
}

int CenterControl::FlexivTest()
{
    if (!is_init)
        return 0;
    DIST(CC::Log::Info("Start FlexivTest"));
    DIST(CC::Log::Debug("FlexivTest:OpenModbus()"));
    int ret = OpenModbus(cdata.Flexiv("ip"), cdata.Flexiv("port"));
    if (0 != ret)
    {
        DIST(CC::Log::Error("FlexivTest:OpenModbus failure ({})", ret));
        return -1;
    }
    DIST(CC::Log::Debug("FlexivTest:TestModbus()"));
    ret = TestModbus();
    DIST(CC::Log::Debug("FlexivTest:TestModbus()={}", ret));
    DIST(CC::Log::Debug("FlexivTest:CloseModbus()"));
    CloseModbus();
    DIST(CC::Log::Info("End FlexivTest"));
    return 0;
}

int CenterControl::ProcessListTest()
{
    if (!is_init)
        return 0;
    DIST(CC::Log::Info("Start ProcessListTest"));
    for (process_index = 0; process_index < cdata.ProcessFlowNum && !IsWorkStop(); process_index++)
    {
        DIST(CC::Log::Info("ProcessListTest:ProcessFlowType({})", cdata.ProcessFlowType(process_index)));
        switch (cdata.ProcessFlowType(process_index))
        {
        case 1:
            DIST(CC::Log::Info("ProcessListTest:data:null"));
            break;
        case 2:
            DIST(CC::Log::Info("ProcessListTest:data:null"));
            break;
        case 3:
            DIST(CC::Log::Info("ProcessListTest:data:{}", cdata.ProcessFlowTypeData(process_index)));
            break;
        case 4:
            DIST(CC::Log::Info("ProcessListTest:data:{}", cdata.ProcessFlowTypeData(process_index)));
            break;
        case 5:
            DIST(CC::Log::Info("ProcessListTest:data:{}", cdata.ProcessFlowTypeData(process_index)));
            break;
        case 6:
            DIST(CC::Log::Info("ProcessListTest:data:{}", cdata.ProcessFlowTypeData(process_index)));
            break;
        case 7:
            DIST(CC::Log::Info("ProcessListTest:data:{}", cdata.ProcessFlowTypeData(process_index)));
            break;
        case 8:
            DIST(CC::Log::Info("ProcessListTest:data:null"));
            break;
        case 9:
            DIST(CC::Log::Info("ProcessListTest:data:null"));
            break;
        }
    }

    DIST(CC::Log::Info("End ProcessListTest"));
    return GetCmdState();
}

int CenterControl::ToolMagazineTest()
{
    if (!is_init)
        return 0;
    DIST(CC::Log::Info("Start ToolMagazineTest"));
    DIST(CC::Log::Info("ToolMagazineTest: tool.GetToolPos(1)"));
    int pos = tool.GetToolPos(1);
    DIST(CC::Log::Info("ToolMagazineTest: tool.GetToolPos(1)={}", pos));

    DIST(CC::Log::Info("ToolMagazineTest: tool.GetToolPos(2)"));
    pos = tool.GetToolPos(2);
    DIST(CC::Log::Info("ToolMagazineTest: tool.GetToolPos(2)={}", pos));

    DIST(CC::Log::Info("End ToolMagazineTest"));
    return 0;
}

int CenterControl::GetMotorParams(std::map<std::string, double> &params)
{
    if (!is_init)
        return -1;
    // 检查dplc状态
    if (dplc.IsError())
    {
        return -1;
    }
    int ret = dplc.ReadMotorParams(params);
    if (0 != ret)
    {
        return ret;
    }
    return 0;
}

int CenterControl::SetAutoMotorPWM(int16_t pwm)
{
    auto_motor_pwm = pwm;
    return 0; 
}

int CenterControl::WriteManualMotorPWM(int16_t pwm)
{
   dplc.WriteMotorPWM(pwm); 
   return 0;
}

int CenterControl::UpdateToolMagazine()
{
    tool.InitToolMagazine();
    return 0;
}

int CenterControl::TaskRun(int type, int param)
{
    if (GetError() || dplc.IsError())
    {
        CC::Log::Warn("TaskRun: Device have error");
        return 0;
    }
    DIST(CC::Log::Info("TaskRun>>>>>start"));
    int ret = 0;
    state.store(type);
    switch (type)
    {
    case 0:
        ret = RunList(param);
        break;
    case 1:
        ret = CoarseLocalizationUnit();
        break;
    case 2:
        ret = PrecisionLocalizationUnit(param);
        break;
    case 3:
        ret = RotateUnit(param);
        break;
    case 4:
        ret = GrindUnit(param);
        break;
    case 5:
        ret = CutUnit(param);
        break;
    case 6:
        ret = ToolChangUnit(param);
        break;
    case 7:
    {
        bool is_change_tool = false;
        ret = ToolInspectionUnit(param, is_change_tool);
        if (is_change_tool && 0 == ret)
        {
            ret = ToolChangUnit(param);
        }
    }
    break;
    case 8:
        ret = FlipWorkpieceUnit();
        break;
    case 9:
        ret = FinishWorkpieceUnit();
        break;
    case 10:
        ret = ErrorCorrectionUnit(param);
        break;
    }
    state.store(0xFF);
    DIST(CC::Log::Info("TaskRun>>>>>end", GetCmdState()));
    return ret;
}

Config::SystemConfig *CenterControl::GetSystemConfig()
{
    return &cdata;
}

// ─────────────────────────────────────────────────────────────────────
// SRLink 线扫相机测试（UI 测试页入口，复用 srlink_online 在线相机实现）
// ─────────────────────────────────────────────────────────────────────
int CenterControl::SrlTestOpen(const std::string& ip, int deviceId, int timeoutMs)
{
    auto& cam = wolif::device::SrOnlineCamera::Instance();
    if (cam.IsOpened()) return 0;                    // 已连接：幂等成功
    int rc = cam.Open(ip, (unsigned int)deviceId, timeoutMs);
    if (rc != 0)
    {
        CC::Log::Error("SrlTestOpen: Open failed ip={} rc={}", ip, rc);
        return rc;
    }
    wolif::device::SrOnlineCamera::ScanParams p;
    p.triggerMode  = 0;       // 连续测量
    p.callbackRows = 1000;    // 单次回调行数
    p.scanLines    = 0;       // 0 = 无限行
    p.deviceId     = (unsigned int)deviceId;
    rc = cam.StartScan(p);
    if (rc != 0) CC::Log::Error("SrlTestOpen: StartScan failed rc={}", rc);
    return rc;
}

int CenterControl::SrlTestStatus()
{
    return wolif::device::SrOnlineCamera::Instance().IsOpened() ? 1 : 0;
}

int CenterControl::SrlTestMeasure(double mapcoeff, double mapcoeffinit,
                                  std::vector<int>& data, std::vector<int>& usedata)
{
    auto& cam = wolif::device::SrOnlineCamera::Instance();
    if (!cam.IsOpened()) return -1;                  // 设备不在线
    std::vector<int> row;
    unsigned int enc = 0;
    if (!cam.GetLatestRow(row, enc)) return -2;      // 尚无数据帧
    wolif::device::ScanFrame f;
    f.width   = (int)row.size();
    f.rows    = 1;
    f.profile = std::move(row);
    f.encoder.push_back(enc);
    auto r = wolif::device::MeasurePosition(f, mapcoeff, mapcoeffinit, data, usedata);
    if (std::get<0>(r) != 0)
        CC::Log::Error("SrlTestMeasure: MeasurePosition failed rc={}", std::get<0>(r));
    return std::get<0>(r);
}

int CenterControl::SrlTestStop()
{
    return wolif::device::SrOnlineCamera::Instance().Stop();
}

void CenterControl::SrlTestClose()
{
    wolif::device::SrOnlineCamera::Instance().Close();
}

void CenterControl::poll_error()
{
    CC::Log::Info("poll_error:dplc.Open()");
    while (true)
    {
        if (!dplc.Open(cdata.PLC("ip"), cdata.PLC("rack"), cdata.PLC("slot")))
        {
            CC::Log::Error("poll_error:dplc.Open() filure");
            sleep(1);
            continue;
        }
        else
        {
            CC::Log::Info("poll_error:dplc.Open() finish");
            CC::Log::Debug("poll_error:SetPLC(Error,0)");
            SetPLC(Error, 0);
            break;
        }
    }

    is_init.store(true);
    while (is_init)
    {
        usleep(200000); // 200ms
        if (dplc.IsError())
        {
            error.store(0xFF);
            dplc.Close();
            if (3 != GetCmdState())
            {
                CC::Log::Info("poll_error:SetCmd(3)");
                SetCmd(3);
            }
            CC::Log::Info("poll_error: wait dplc.Open()");
            while (!dplc.Open(cdata.PLC("ip"), cdata.PLC("rack"), cdata.PLC("slot")) && is_init)
            {
                if (3 != GetCmdState())
                {
                    CC::Log::Info("poll_error:SetCmd(3)");
                    SetCmd(3);
                }
                usleep(100000);
            }
            if (is_init)
            {
                CC::Log::Info("poll_error:dplc.Open() finish");
            }
        }
        else
        {
            uint8_t ret = dplc.ReadErrorState();
            error.store(ret);
            if ((ret >= 1 && ret <= 24) || 41 == ret)
            {
                if (0 != ret)
                {
                    if (3 != GetCmdState())
                    {
                        CC::Log::Info("poll_error:SetCmd(3),error is {}", ret);
                        SetCmd(3);
                        SetPLC(Error, 0);
                    }
                }
            }
        }
    }
}

std::string CenterControl::get_system_time()
{
    std::time_t now = std::time(nullptr);

    // 转换为本地时间（结构体 tm 包含年月日时分秒）
    std::tm *local_time = std::localtime(&now);
    if (local_time == nullptr)
    {
        return "";
    }

    // 格式化字符串（例如：2024-10-24 15:30:45）
    char time_str[100];
    std::strftime(time_str, sizeof(time_str), "%Y-%m-%d-%H:%M:%S", local_time);

    std::string result(time_str);
    return result;
}
