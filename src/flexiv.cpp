/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */


#include <flexiv.h>
#include "Error/error_manager.h"
#include <math.h>
#include <iostream>
#include <vector>
#include <Eigen/Dense>
#include <cmath>
#include <nlohmann/json.hpp>
#include <fstream>
#include <vector>
#include <deque>
#include <cmath>
#include <algorithm>
#include <string>
#include <modbus/modbus.h>
#include <atomic>
#include <ctime>

static std::string _get_time()
{
    std::time_t now = std::time(nullptr);
    
    // 转换为本地时间（结构体 tm 包含年月日时分秒）
    std::tm* local_time = std::localtime(&now);
    if (local_time == nullptr) {
        return "";
    }
    
    // 格式化字符串（例如：2024-10-24 15:30:45）
    char time_str[100];
    std::strftime(time_str, sizeof(time_str), "%Y-%m-%d-%H:%M:%S", local_time);
    
    std::string result(time_str);
    return result;
}

static modbus_t *ctx=NULL;
static std::atomic<bool> is_stop;

class DropDetector {
private:
    double threshold;        // 下降阈值（百分比）
    unsigned int windowSize;          // 滑动窗口大小
    std::deque<double> dataWindow; // 数据滑动窗口
    double lastStableValue;  // 最后一个稳定值（用于基准比较）
    bool initialized;        // 是否已初始化
    
public:
    // 构造函数：设置下降阈值和窗口大小
    DropDetector(double thresholdPercent = 20.0, int windowSize = 5)
        : threshold(thresholdPercent / 100.0), 
          windowSize(windowSize),
          lastStableValue(0.0),
          initialized(false) {}
    
    // 处理新数据点
    bool processDataPoint(double value) {
        // 将新数据点添加到窗口
        dataWindow.push_back(value);
        
        // 如果窗口未满，继续收集数据
        if (dataWindow.size() < windowSize) {
            if (!initialized && dataWindow.size() == 1) {
                lastStableValue = value;
                initialized = true;
            }
            return false;
        }
        
        // 如果窗口已满，移除最旧的数据点
        if (dataWindow.size() > windowSize) {
            dataWindow.pop_front();
        }
        
        // 计算窗口内的统计数据
        double currentAvg = calculateAverage();
        double currentDev = calculateStandardDeviation();
        
        // 检测大幅下降
        bool isDropDetected = detectSignificantDrop(value, currentAvg, currentDev);
        
        // 更新最后一个稳定值（如果当前值稳定）
        if (!isDropDetected) {
            lastStableValue = value;
        }
        
        return isDropDetected;
    }
    
    // 计算窗口内数据的平均值
    double calculateAverage() const {
        double sum = 0.0;
        for (double val : dataWindow) {
            sum += val;
        }
        return sum / dataWindow.size();
    }
    
    // 计算窗口内数据的标准差
    double calculateStandardDeviation() const {
        double avg = calculateAverage();
        double variance = 0.0;
        
        for (double val : dataWindow) {
            variance += std::pow(val - avg, 2);
        }
        
        variance /= dataWindow.size();
        return std::sqrt(variance);
    }
    
    // 检测是否有显著下降
    bool detectSignificantDrop(double currentValue, double windowAvg, double windowDev) const {
        // 方法1：与最后一个稳定值比较
        bool dropFromStable = (lastStableValue > 0) && 
                             (currentValue < lastStableValue * (1 - threshold));
        
        // 方法2：与窗口平均值比较
        bool dropFromAvg = (windowAvg > 0) && 
                         (currentValue < windowAvg * (1 - threshold));
        
        // 方法3：基于标准差的异常检测
        bool isAnomaly = (windowDev > 0) && 
                        (currentValue < windowAvg - 3 * windowDev);
        
        // 满足任一条件即认为是大幅下降
        return dropFromStable || dropFromAvg || isAnomaly;
    }
    
    // 获取当前窗口数据
    std::vector<double> getCurrentWindow() const {
        return std::vector<double>(dataWindow.begin(), dataWindow.end());
    }
    
    // 获取最后一个稳定值
    double getLastStableValue() const {
        return lastStableValue;
    }
};


// 三维点结构
struct Point3D {
    double x, y, z;
    Point3D(double x = 0, double y = 0, double z = 0) : x(x), y(y), z(z) {}
};

/**
 * 平面拟合函数
 * @param points 输入的三维离散点集
 * @param a 平面方程参数ax + by + cz + d = 0
 * @param b 平面方程参数
 * @param c 平面方程参数
 * @param d 平面方程参数
 */
void FitPlane(const std::vector<Point3D>& points, double& a, double& b, double& c, double& d) {
    if (points.size() < 3) {
        throw std::invalid_argument("至少需要3个点才能拟合平面");
    }

    // 1. 计算点集的质心（中心点）
    double cx = 0, cy = 0, cz = 0;
    for (const auto& p : points) {
        cx += p.x;
        cy += p.y;
        cz += p.z;
    }
    cx /= points.size();
    cy /= points.size();
    cz /= points.size();

    // 2. 构造中心化矩阵（去质心）
    Eigen::MatrixXd mat(points.size(), 3);
    for (size_t i = 0; i < points.size(); ++i) {
        mat(i, 0) = points[i].x - cx;
        mat(i, 1) = points[i].y - cy;
        mat(i, 2) = points[i].z - cz;
    }

    // 3. 计算协方差矩阵并进行SVD分解
    Eigen::Matrix3d cov = mat.transpose() * mat;  // 协方差矩阵（比例缩放不影响方向）
    Eigen::JacobiSVD<Eigen::Matrix3d> svd(cov, Eigen::ComputeFullV);

    // 4. 最小奇异值对应的特征向量即为平面法向量
    Eigen::Vector3d normal = svd.matrixV().col(2);  // V矩阵的最后一列
    a = normal(0);
    b = normal(1);
    c = normal(2);

    // 5. 计算d值（通过质心满足平面方程：a*cx + b*cy + c*cz + d = 0）
    d = -(a * cx + b * cy + c * cz);

    // 归一化平面方程（可选，使a² + b² + c² = 1）
    double norm = std::sqrt(a*a + b*b + c*c);
    a /= norm;
    b /= norm;
    c /= norm;
    d /= norm;
}

double AverageDistanceToPlane(const std::vector<Point3D>& points, const std::vector<double>& plane, std::vector<double>& dis) {
    if (points.empty()) {
        throw std::invalid_argument("点集不能为空");
    }
    dis.clear();/////////////
    double totalDistance = 0.0;
    // 点到平面的距离公式：|ax + by + cz + d| / sqrt(a² + b² + c²)
    // 由于平面参数已归一化（a² + b² + c² = 1），分母为1
    for (const auto& p : points) {
        double distance = std::fabs(plane[0] * p.x + plane[1] * p.y + plane[2] * p.z + plane[3]);
        dis.push_back(distance);///////////////
        totalDistance += distance;
    }
    dis.push_back(totalDistance / points.size());////////////////
    return totalDistance / points.size();
}

int OpenModbus(std::string ip,int port) {
    if (NULL!=ctx)
    {
        return 0;
    }
    // 创建 Modbus TCP 上下文
    ctx = modbus_new_tcp(ip.c_str(), port);
    if (ctx == nullptr) {
        std::cerr << "Unable to create the libmodbus context\n";
        wolif::error::ErrorManager::Instance().deviceError(
            "flexiv", "unable to create libmodbus context", 1);
        return -1;
    }
    // modbus_set_slave(ctx, 1);
    // 连接服务器
    if (modbus_connect(ctx) == -1) {
        std::string emsg = std::string("modbus connect failed: ") + modbus_strerror(errno);
        std::cerr << emsg << "\n";
        modbus_free(ctx);
        wolif::error::ErrorManager::Instance().deviceError("flexiv", emsg, 2);
        return -2;
    }
    is_stop.store(false);
    return 0;
}

static float ConvertToFloatUsingPointer(uint16_t low, uint16_t high) {
    // 组合两个16位值为32位整数（小端序）
    uint32_t combined = (static_cast<uint32_t>(high) << 16) | low;
    
    // 通过指针重新解释类型（危险但高效）
    return *reinterpret_cast<float*>(&combined);
}

uint8_t GetGrindTerminationSignal(const std::vector<double> PzRef,double gtc,std::atomic<int> &stop_state)
{
    if (NULL==ctx||is_stop.load()){return 3;}
    std::vector<Point3D> Pz;
    double dis_max=100000000;
    int count=0;

    ////////////////
    nlohmann::ordered_json tmp_data;
    std::vector<std::vector<double>> tmp_data2;
    int tmp_count=0;
    ////////////////

    while (!is_stop.load()&&(0==stop_state.load()||2==stop_state.load()))
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        uint16_t flag=0;
        if (modbus_read_registers(ctx, 168, 1, &flag) == -1) 
        {
            std::cerr << "Read failed: " << modbus_strerror(errno) << "\n";
            return 3;
        }
        Pz.clear();
        while ((0x0001&flag)&&!is_stop.load()&&(0==stop_state.load()||2==stop_state.load()))
        {
            auto start_time = std::chrono::steady_clock::now();
            Point3D p;
            uint16_t data[6]={0,0,0,0,0,0};
            // if (modbus_read_registers(ctx, 84, 2, data) == -1) {
            //     std::cerr << "Read failed: " << modbus_strerror(errno) << "\n";
            //     return 3;
            // }
            // p.x=ConvertToFloatUsingPointer(data[0], data[1]);

            // data[0]=0;data[1]=0;
            // if (modbus_read_registers(ctx, 86, 2, data) == -1) {
            //     std::cerr << "Read failed: " << modbus_strerror(errno) << "\n";
            //     return 3;
            // }
            // p.y=ConvertToFloatUsingPointer(data[0], data[1]);

            // data[0]=0;data[1]=0;
            // if (modbus_read_registers(ctx, 88, 2, data) == -1) {
            //     std::cerr << "Read failed: " << modbus_strerror(errno) << "\n";
            //     return 3;
            // }
            // p.z=ConvertToFloatUsingPointer(data[0], data[1]);

            if (modbus_read_registers(ctx, 84, 6, data) == -1) {
                std::cerr << "Read failed: " << modbus_strerror(errno) << "\n";
                return 3;
            }
            p.x=ConvertToFloatUsingPointer(data[0], data[1]);
            p.y=ConvertToFloatUsingPointer(data[2], data[3]);
            p.z=ConvertToFloatUsingPointer(data[4], data[5]);

            Pz.push_back(p);
            if (modbus_read_registers(ctx, 168, 1, &flag) == -1) 
            {
                std::cerr << "Read failed: " << modbus_strerror(errno) << "\n";
                return 3;
            }
            if (0==(0x0001&flag))
            {
                break;
            }
            auto elapsed = std::chrono::steady_clock::now() - start_time;
            auto sleep_time = std::chrono::milliseconds(20) - elapsed;
            if (sleep_time > std::chrono::milliseconds(0))
                std::this_thread::sleep_for(sleep_time);
            else
                std::this_thread::yield(); // 任务执行时间超出间隔，放弃时间片   
        }

        if (Pz.size()>0)
        {
            std::vector<double> tmp;
            double d=AverageDistanceToPlane(Pz, PzRef,tmp);
            tmp_data[std::to_string(tmp_count++)]=tmp;//////////
            tmp_data2.push_back(tmp);
            if (d<gtc)
            {
                break;
            }
            if (d<=dis_max)
            {
                dis_max=d;
                count=0;
            }
            else
            {
                count++;
            }
            if (count>3)
            {
                return 3;
            }
        }
    }

    /////////////////////////////////////
    if (!tmp_data.empty())
    {
        std::string tm=_get_time();
        std::string name="./tmp/GrindTmpData_"+tm+".json";
        std::ofstream outputFile(name);
        if (outputFile.is_open()) 
        {
                outputFile << tmp_data.dump(); // 缩进2个空格
                outputFile.close();
        }

        std::string name2="./tmp/GrindTmpData_"+tm+".csv";
        std::ofstream outputFile2(name2);
        if (outputFile2.is_open()) 
        {
            for (const auto& row : tmp_data2) 
            {
                for (size_t i = 0; i < row.size(); ++i) 
                {
                    outputFile2 << row[i];
                    if (i != row.size() - 1)
                    {
                        outputFile2 << ",";
                    }
                        
                }
                outputFile2 << "\n";
            }
            outputFile2.close();
        }

    }
    ////////////////////////////////
    return 2;
}

std::vector<double> GetGrindReferenceTrajectory(std::atomic<int> &stop_state)
{
    std::vector<double> Pz;
    Pz.clear();
    std::vector<Point3D> pos;
    pos.clear();
    if (NULL==ctx||is_stop.load()){return Pz;}

    ////////////////
    nlohmann::ordered_json tmp_data;
    std::vector<double> tmp_x;
    std::vector<double> tmp_y;
    std::vector<double> tmp_z;
    tmp_x.clear();tmp_y.clear();tmp_z.clear();
    std::vector<std::vector<double>> tmp_data2;
    ////////////////

    while (!is_stop.load()&&(0==stop_state.load()||2==stop_state.load()))
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        uint16_t flag=0;
        if (modbus_read_registers(ctx, 168, 1, &flag) == -1) 
        {
            std::cerr << "Read failed: " << modbus_strerror(errno) << "\n";
            Pz.clear();
            return Pz;
        }
        Pz.clear();
        pos.clear();
        while ((0x0001&flag)&&!is_stop.load()&&(0==stop_state.load()||2==stop_state.load()))
        {
            auto start_time = std::chrono::steady_clock::now();
            Point3D p;
            uint16_t data[6]={0,0,0,0,0,0};
            // if (modbus_read_registers(ctx, 84, 2, data) == -1) {
            //     std::cerr << "Read failed: " << modbus_strerror(errno) << "\n";
            //     Pz.clear();
            //     return Pz;
            // }
            // p.x=ConvertToFloatUsingPointer(data[0], data[1]);

            // data[0]=0;data[1]=0;
            // if (modbus_read_registers(ctx, 86, 2, data) == -1) {
            //     std::cerr << "Read failed: " << modbus_strerror(errno) << "\n";
            //     Pz.clear();
            //     return Pz;
            // }
            // p.y=ConvertToFloatUsingPointer(data[0], data[1]);

            // data[0]=0;data[1]=0;
            // if (modbus_read_registers(ctx, 88, 2, data) == -1) {
            //     std::cerr << "Read failed: " << modbus_strerror(errno) << "\n";
            //     Pz.clear();
            //     return Pz;
            // }
            // p.z=ConvertToFloatUsingPointer(data[0], data[1]);



            if (modbus_read_registers(ctx, 84, 6, data) == -1) {
                Pz.clear();
                return Pz;
            }
            p.x=ConvertToFloatUsingPointer(data[0], data[1]);
            p.y=ConvertToFloatUsingPointer(data[2], data[3]);
            p.z=ConvertToFloatUsingPointer(data[4], data[5]);

            ////////////////
            tmp_x.push_back(p.x);
            tmp_y.push_back(p.y);
            tmp_z.push_back(p.z);
            ////////////////

            pos.push_back(p);
            if (modbus_read_registers(ctx, 168, 1, &flag) == -1) 
            {
                std::cerr << "Read failed: " << modbus_strerror(errno) << "\n";
                Pz.clear();
                return Pz;
            }

            auto elapsed = std::chrono::steady_clock::now() - start_time;
            auto sleep_time = std::chrono::milliseconds(20) - elapsed;
            if (sleep_time > std::chrono::milliseconds(0))
                std::this_thread::sleep_for(sleep_time);
            else
                std::this_thread::yield(); // 任务执行时间超出间隔，放弃时间片
            
            
        }

        if (pos.size()>0)
        {
            /////////////////////////////////////
            tmp_data["x"]=tmp_x;
            tmp_data["y"]=tmp_y;
            tmp_data["z"]=tmp_z;
            tmp_data2.push_back(tmp_x);
            tmp_data2.push_back(tmp_y);
            tmp_data2.push_back(tmp_z);
            /////////////////////////////////////

            double a=0; double b=0; double c=0; double d=0;
            FitPlane(pos, a, b, c, d);
            Pz.push_back(a);
            Pz.push_back(b);
            Pz.push_back(c);
            Pz.push_back(d);
            break;
        }
    }
    /////////////////////////////////////
    if (!tmp_data.empty())
    {
        std::string tm=_get_time();
        std::string name="./tmp/GrindReferenceTrajectoryTmpData_"+tm+".json";
        std::ofstream outputFile(name);
        if (outputFile.is_open()) 
        {
                outputFile << tmp_data.dump(); // 缩进2个空格
                outputFile.close();
        }

        std::string name2="./tmp/GrindReferenceTrajectoryTmpData_"+tm+".csv";
        std::ofstream outputFile2(name2);
        if (outputFile2.is_open()) 
        {
            for (const auto& row : tmp_data2) 
            {
                for (size_t i = 0; i < row.size(); ++i) 
                {
                    outputFile2 << row[i];
                    if (i != row.size() - 1)
                    {
                        outputFile2 << ",";
                    }
                        
                }
                outputFile2 << "\n";
            }
            outputFile2.close();
        }


    }
    ////////////////////////////////
    return Pz;
}

//ctc:0~100
uint8_t GetCutTerminationSignal(double ctc,std::atomic<int> &stop_state)
{
    if (NULL==ctx||is_stop.load()){return -1;}
    DropDetector detector(ctc, 20);
    bool dflag=false;

    //////////////////
    nlohmann::ordered_json tmp_data;
    std::vector<double> tmp;
    tmp.clear();
    std::vector<std::vector<double>> tmp_data2;
    //////////////////

    while (!is_stop.load()&&(0==stop_state.load()||2==stop_state.load()))
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        uint16_t flag=0;
        if (modbus_read_registers(ctx, 168, 1, &flag) == -1) 
        {
            std::cerr << "Read failed: " << modbus_strerror(errno) << "\n";
            return 3;
        }

        while ((0x0001&flag)&&!is_stop.load()&&(0==stop_state.load()||2==stop_state.load()))
        {
            auto start_time = std::chrono::steady_clock::now();

            uint16_t data[6]={0,0,0,0,0,0};
            // if (modbus_read_registers(ctx, 108, 2, data) == -1) {
            //     std::cerr << "Read failed: " << modbus_strerror(errno) << "\n";
            //     return 3;
            // }
            // double x=ConvertToFloatUsingPointer(data[0], data[1]);
            // data[0]=0;data[1]=0;
            // if (modbus_read_registers(ctx, 110, 2, data) == -1) {
            //     std::cerr << "Read failed: " << modbus_strerror(errno) << "\n";
            //     return 3;
            // }
            // double y=ConvertToFloatUsingPointer(data[0], data[1]);
            // data[0]=0;data[1]=0;
            // if (modbus_read_registers(ctx, 112, 2, data) == -1) {
            //     std::cerr << "Read failed: " << modbus_strerror(errno) << "\n";
            //     return 3;
            // }
            // double z=ConvertToFloatUsingPointer(data[0], data[1]);

            if (modbus_read_registers(ctx, 108, 6, data) == -1) {
                return 3;
            }
            double x=ConvertToFloatUsingPointer(data[0], data[1]);
            double y=ConvertToFloatUsingPointer(data[2], data[3]);
            double z=ConvertToFloatUsingPointer(data[4], data[5]);

            //判断是否存在向下阶跃
            dflag=dflag||detector.processDataPoint(sqrt(x*x+y*y+z*z));
            tmp.push_back(sqrt(x*x+y*y+z*z));////////
            tmp_data2.push_back(tmp);
            if (modbus_read_registers(ctx, 168, 1, &flag) == -1) 
            {
                std::cerr << "Read failed: " << modbus_strerror(errno) << "\n";
                return 3;
            }
            // if (0==(0x0001&flag)&&dflag)
            // {
            //     break;
            // }
            auto elapsed = std::chrono::steady_clock::now() - start_time;
            auto sleep_time = std::chrono::milliseconds(20) - elapsed;
            if (sleep_time > std::chrono::milliseconds(0))
                std::this_thread::sleep_for(sleep_time);
            else
                std::this_thread::yield(); // 任务执行时间超出间隔，放弃时间片    
        }
        if (dflag)
        {
            break;
        }
    }


    /////////////////////////////////////
    if (!tmp_data.empty())
    {
        std::string tm=_get_time();
        std::string name="./tmp/CutTmpData_"+tm+".json";
        tmp_data["1"]=tmp;
        std::ofstream outputFile(name);
        if (outputFile.is_open())
        {
            outputFile << tmp_data.dump(); // 缩进2个空格
            outputFile.close();
        }

        std::string name2="./tmp/CutTmpData_"+tm+".csv";
        std::ofstream outputFile2(name2);
        if (outputFile2.is_open()) 
        {
            for (const auto& row : tmp_data2) 
            {
                for (size_t i = 0; i < row.size(); ++i) 
                {
                    outputFile2 << row[i];
                    if (i != row.size() - 1)
                    {
                        outputFile2 << ",";
                    }
                        
                }
                outputFile2 << "\n";
            }
            outputFile2.close();
        }


    }
    ////////////////////////////////

    return 2;
}

std::vector<double> GetCutReferenceTrajectory(std::atomic<int> &stop_state)
{
    std::vector<double> F;
    F.clear();
    if (NULL==ctx||is_stop.load()){return F;}
    while (!is_stop.load()&&(0==stop_state.load()||2==stop_state.load()))
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        uint16_t flag=0;
        if (modbus_read_registers(ctx, 168, 1, &flag) == -1) 
        {
            std::cerr << "Read failed: " << modbus_strerror(errno) << "\n";
            F.clear();
            return F;
        }
        F.clear();
        while ((0x0001&flag)&&!is_stop.load()&&(0==stop_state.load()||2==stop_state.load()))
        {
            auto start_time = std::chrono::steady_clock::now();

            uint16_t data[6]={0,0,0,0,0,0};
            // if (modbus_read_registers(ctx, 108, 2, data) == -1) {
            //     std::cerr << "Read failed: " << modbus_strerror(errno) << "\n";
            //     F.clear();
            //     return F;
            // }
            // double x=ConvertToFloatUsingPointer(data[0], data[1]);
            // data[0]=0;data[1]=0;
            // if (modbus_read_registers(ctx, 110, 2, data) == -1) {
            //     std::cerr << "Read failed: " << modbus_strerror(errno) << "\n";
            //     F.clear();
            //     return F;
            // }
            // double y=ConvertToFloatUsingPointer(data[0], data[1]);
            // data[0]=0;data[1]=0;
            // if (modbus_read_registers(ctx, 112, 2, data) == -1) {
            //     std::cerr << "Read failed: " << modbus_strerror(errno) << "\n";
            //     F.clear();
            //     return F;
            // }
            // double z=ConvertToFloatUsingPointer(data[0], data[1]);

            if (modbus_read_registers(ctx, 108, 6, data) == -1) {
                F.clear();
                return F;
            }
            double x=ConvertToFloatUsingPointer(data[0], data[1]);
            double y=ConvertToFloatUsingPointer(data[2], data[3]);
            double z=ConvertToFloatUsingPointer(data[4], data[5]);
            F.push_back(sqrt(x*x+y*y+z*z));

            if (modbus_read_registers(ctx, 168, 1, &flag) == -1) 
            {
                std::cerr << "Read failed: " << modbus_strerror(errno) << "\n";
                F.clear();
                return F;
            }

            auto elapsed = std::chrono::steady_clock::now() - start_time;
            auto sleep_time = std::chrono::milliseconds(20) - elapsed;
            if (sleep_time > std::chrono::milliseconds(0))
                std::this_thread::sleep_for(sleep_time);
            else
                std::this_thread::yield(); // 任务执行时间超出间隔，放弃时间片   
        }

        if (F.size()>0)
        {
            break;
        }
    }
    return F;
}


std::tuple<int, double> GetGridWear()
{
    if (NULL==ctx||is_stop.load()){return std::make_tuple(-1, 0);}
    uint16_t data[2]={0,0};
    if (modbus_read_registers(ctx, 324, 2, data) == -1) {
        std::cerr << "Read failed: " << modbus_strerror(errno) << "\n";
        return std::make_tuple(-1, 0);
    }
    return std::make_tuple(0,ConvertToFloatUsingPointer(data[0], data[1]));
}

std::tuple<int, double> GetCutWear()
{
    if (NULL==ctx||is_stop.load()){return std::make_tuple(-1, 0);}
    uint16_t data[2]={0,0};
    if (modbus_read_registers(ctx, 326, 2, data) == -1) {
        std::cerr << "Read failed: " << modbus_strerror(errno) << "\n";
        return std::make_tuple(-1, 0);
    }
    return std::make_tuple(0,ConvertToFloatUsingPointer(data[0], data[1]));
}

int TestModbus()
{
    if (NULL==ctx||is_stop.load()){return -1;}
    int count=0;
    while (!is_stop.load())
    {
        count++;
        if (count>200) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        auto start_time = std::chrono::steady_clock::now();
        uint16_t flag=0;
        if (modbus_read_registers(ctx, 168, 1, &flag) == -1) 
        {
            std::cerr << "Read failed: " << modbus_strerror(errno) << "\n";
            return -1;
        }
        printf("flexiv===>168(1):%u, ",0x0001&flag);
        uint16_t data[6]={0,0,0,0,0,0};
        if (modbus_read_registers(ctx, 84, 6, data) == -1) {
            std::cerr << "Read failed: " << modbus_strerror(errno) << "\n";
            return -1;
        }
        double px=ConvertToFloatUsingPointer(data[0], data[1]);
        printf("84(2):%f, ",px);
        // data[0]=0;data[1]=0;
        // if (modbus_read_registers(ctx, 86, 2, data) == -1) {
        //     std::cerr << "Read failed: " << modbus_strerror(errno) << "\n";
        //     return -1;
        // }
        double py=ConvertToFloatUsingPointer(data[2], data[3]);
        printf("86(2):%f, ",py);
        // data[0]=0;data[1]=0;
        // if (modbus_read_registers(ctx, 88, 2, data) == -1) {
        //     std::cerr << "Read failed: " << modbus_strerror(errno) << "\n";
        //     return -1;
        // }
        double pz=ConvertToFloatUsingPointer(data[4], data[5]);
        printf("88(2):%f, ",pz);

        printf("84-88:%f, ",sqrt(px*px+py*py+pz*pz));

        auto elapsed1 = std::chrono::steady_clock::now() - start_time;


        data[0]=0;data[1]=0;data[2]=0;data[3]=0;data[4]=0;data[5]=0;
        if (modbus_read_registers(ctx, 108, 6, data) == -1) {
            std::cerr << "Read failed: " << modbus_strerror(errno) << "\n";
            return -1;
        }
        double x=ConvertToFloatUsingPointer(data[0], data[1]);
        printf("108(2):%f, ",x);

        // data[0]=0;data[1]=0;
        // if (modbus_read_registers(ctx, 110, 2, data) == -1) {
        //     std::cerr << "Read failed: " << modbus_strerror(errno) << "\n";
        //     return -1;
        // }
        double y=ConvertToFloatUsingPointer(data[2], data[3]);
        printf("110(2):%f, ",y);

        // data[0]=0;data[1]=0;
        // if (modbus_read_registers(ctx, 112, 2, data) == -1) {
        //     std::cerr << "Read failed: " << modbus_strerror(errno) << "\n";
        //     return -1;
        // }
        double z=ConvertToFloatUsingPointer(data[4], data[5]);
        printf("112(2):%f, ",z);

        printf("108-112:%f, ",sqrt(x*x+y*y+z*z));

        data[0]=0;data[1]=0;
        if (modbus_read_registers(ctx, 324, 2, data) == -1) {
            std::cerr << "Read failed: " << modbus_strerror(errno) << "\n";
            return -1;
        }
        printf("324(2):%f, ",ConvertToFloatUsingPointer(data[0], data[1]));

        data[0]=0;data[1]=0;
        if (modbus_read_registers(ctx, 326, 2, data) == -1) {
            std::cerr << "Read failed: " << modbus_strerror(errno) << "\n";
            return -1;
        }
        printf("326(2):%f\n",ConvertToFloatUsingPointer(data[0], data[1]));
        auto elapsed = std::chrono::steady_clock::now() - start_time;
        auto ms=std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count();
        auto ms1=std::chrono::duration_cast<std::chrono::milliseconds>(elapsed1).count();
        printf("all time:%ld ms; pos time:%ld ms\n",ms,ms1);

    }
    return 0;
}

void CloseModbus()
{
    if (NULL!=ctx && !is_stop.load())
    {
        // 关闭连接
        is_stop.store(true);
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        modbus_close(ctx);
        modbus_free(ctx);
        ctx=NULL;
    }
}