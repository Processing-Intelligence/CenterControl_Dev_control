#pragma once
#include <iostream>
#include <thread>
#include <atomic>
#include <chrono>
#include <vector>
#include <cmath>
#include <limits>
#include <iostream>
#include <algorithm>


int OpenModbus(std::string ip,int port);

uint8_t GetGrindTerminationSignal(const std::vector<std::vector<double>> &ref_pos,double gtc,int32_t type,std::vector<double> offset, int posn,std::atomic<int> &stop_state);

uint8_t GetCutTerminationSignal(double ctc,std::atomic<int> &stop_state);

std::tuple<int, double> GetGridWear();

std::tuple<int, double> GetCutWear();

int TestModbus();

void CloseModbus();
// ---- Retained from dev branch: read reference trajectories from robot ----
// (release 版已改用 SRLink 轮廓 + data.json 线段集；此处保留供“轨迹录入/调试”使用)
std::vector<double> GetGrindReferenceTrajectory(std::atomic<int> &stop_state);
std::vector<double> GetCutReferenceTrajectory(std::atomic<int> &stop_state);

// ---- 独立方法：走点位 / 读点位（UI 设备测试页直接调用） ----
int SendTargetPoint(const std::vector<double>& p1, const std::vector<double>& p2);
std::vector<double> ReadCurrentPosition();
// ---- 连接状态检查：0=已连接 -1=未连接/已停止 -2=读寄存器失败 ----
int CheckModbusConnection();
