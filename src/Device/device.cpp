/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

#include "device.h"
#include <algorithm>
using wolif::device_abstraction::Access;
using wolif::device_abstraction::DataPoint;
using wolif::device_abstraction::DataType;
using wolif::device_abstraction::PLCDevice;
using wolif::device_abstraction::IDevice;

IDevice::~IDevice() = default; 

const std::vector<DataPoint>& PLCDevice::BuildAddressTable(){
    static const std::vector<DataPoint> table = {
        //id rorw db start size type desc
        //read
        {"function_state", Access::READ, 1, 0, 1 ,DataType::U8,"功能状态：0无任务/1粗定位/2精细定位/3外侧位置3打磨/4外侧位置2打磨"},
        {"aubo_state", Access::READ, 1, 1, 1, DataType::U8, "Aubo反馈位置：1初始/2粗定位/3精定位/11/12/13移动中"},
        {"rotary_state", Access::READ, 1, 2, 1, DataType::U8, "变位机状态：1运动完成"},
        {"work_state", Access::READ, 1, 3, 1, DataType::U8, "工件就绪：加工位是否有物料 0/1"},
        {"flexiv_state", Access::READ, 1, 4, 1, DataType::U8, "Flexiv 状态上报"},
        {"error_state", Access::READ, 1 ,5, 1, DataType::U8, "错误状态上报"},
        {"tool_pos_state", Access::READ, 1, 6, 1, DataType::U8, "刀具位置状态上报"},
        {"motor_voltage", Access::READ, 1, 8,  2, DataType::I16, "电机电压（实际值=原始/10）"},
        {"motor_current",Access::READ, 1, 10, 2, DataType::I16, "电机电流（实际值=原始/100）"},
        {"motor_pwm", Access::READ, 1, 12, 2, DataType::I16, "电机PWM（实际值=原始/10）"},
        {"motor_accuracy", Access::READ, 1, 14, 2, DataType::I16, "电机精度（乘 is_true_speed 系数）"},
        {"motor_is_true_speed", Access::READ, 1, 16, 2, DataType::I16, "真实转速标志：1则为1，否则0.1"},
        {"motor_speed", Access::READ, 1, 18, 2, DataType::I16, "电机转速原始值"},
        {"motor_temperature", Access::READ, 1, 20, 2, DataType::I16, "电机温度（实际值=原始/10）"},
        //write
        {"function", Access::WRITE, 2, 0, 1, DataType::U8, "功能指令：0无任务/1粗定位/2精细定位/3外侧位置3打磨/4外侧位置2打磨"},
        {"aubo_tpos", Access::WRITE, 2, 1, 1, DataType::U8, "Aubo目标位置：1初始/2粗定位/3精定位"},
        {"rotary_tpos", Access::WRITE, 2, 2, 4, DataType::I32, "变位机旋转目标增量(count)"},
        {"rotary_trig", Access::WRITE, 2, 6, 1, DataType::U8, "0->1 开始驱动伺服电机"},
        {"program_num", Access::WRITE, 2, 7, 1, DataType::U8, "程序号下发"},
        {"flexiv_trig", Access::WRITE, 2, 8, 1, DataType::U8, "Flexiv 触发"},
        {"program_pos", Access::WRITE, 2, 9, 1, DataType::U8, "程序位置下发"},
        {"work_trig", Access::WRITE, 2, 10, 1, DataType::U8, "工件触发"},
        {"error", Access::WRITE, 2, 11, 1, DataType::U8, "错误写入"},
        {"motor_pwm_cmd", Access::WRITE, 2, 12, 2, DataType::I16, "电机PWM指令"},
    };
    return table;
}
PLCDevice::PLCDevice(): before_read_callback_(nullptr), read_callback_(nullptr), after_read_callback_(nullptr),
  before_write_callback_(nullptr), write_callback_(nullptr), after_write_callback_(nullptr)                          
{}

bool PLCDevice::Open() {return true;}

void PLCDevice::Close() {}

const std::vector<DataPoint>& PLCDevice::DataPoints() const{ return BuildAddressTable();}

bool PLCDevice::Read(const std::string& id, void* out, int size) {
    auto data_point = FindPoint(id);
    if(data_point == nullptr 
        || data_point->access == Access::WRITE 
        || data_point->size != size
        || before_read_callback_ == nullptr
        || read_callback_ == nullptr
        || after_read_callback_ == nullptr) return false;
    before_read_callback_();
    auto ret = read_callback_();
    after_read_callback_();
    return ret;
}

bool PLCDevice::Write(const std::string& id, const void* value, int size) {
    auto data_point = FindPoint(id);
    if(data_point == nullptr 
        || data_point->access == Access::READ 
        || data_point->size != size
        || before_write_callback_ == nullptr
        || write_callback_ == nullptr
        || after_write_callback_ == nullptr) return false;
    before_write_callback_();
    auto ret = write_callback_();
    after_write_callback_();
    return ret;
}


bool PLCDevice::Open(std::string ip, int rack, int slot){
    SetTarget (std::move(ip), rack, slot);
    return true;
}
const DataPoint* PLCDevice::FindPoint(const std::string& id) const{
    auto data_points = DataPoints();
    auto it = std::find_if(data_points.begin(), 
        data_points.end(),
        [&](const DataPoint& dp){return dp.id == id;}
     );
    return it == data_points.end() ? nullptr : &(*it);
}

            