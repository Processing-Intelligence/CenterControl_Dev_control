
#include <flexiv.h>
#include <math.h>
#include <iostream>
#include <vector>
#include <Eigen/Dense>
#include <cmath>
#include <nlohmann/json.hpp>
#include <fstream>
#include <deque>
#include <cmath>
#include <algorithm>
#include <string>
#include <modbus/modbus.h>
#include <atomic>
#include <ctime>
#include <limits>
#include <cstdio>
#include <cstring>
#include <array>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/time.h>
#include "Event/event_bus.h"
#include "Event/events.h"
#include "Error/error_manager.h"

// 便捷宏：发 flexiv 域事件
// 注意：宏参数名不得与宏体内访问的结构体成员（ip/reason/message/recoverable）
// 同名，否则预处理器会把 _ev.ip 中的成员 token 一并替换。
#define PUB_FLEXIV_ONLINE(ip_addr) do { \
    wolif::event::DeviceOnlineEvent _ev; \
    _ev.device = "flexiv"; _ev.ip = (ip_addr); _ev.source = "flexiv"; \
    i_Event_Bus.publish(wolif::event::topic::kDeviceOnline, _ev); \
} while(0)

#define PUB_FLEXIV_OFFLINE(offline_reason) do { \
    wolif::event::DeviceOfflineEvent _ev; \
    _ev.device = "flexiv"; _ev.reason = (offline_reason); _ev.source = "flexiv"; \
    i_Event_Bus.publish(wolif::event::topic::kDeviceOffline, _ev); \
} while(0)

#define PUB_FLEXIV_ERROR(err_msg, err_recoverable) do { \
    wolif::event::ErrorEvent _ev; \
    _ev.code = (int)wolif::error::ErrDomain::Comm + 1; \
    _ev.severity = (int)wolif::event::ErrorSeverity::Error; \
    _ev.source = "flexiv"; _ev.message = (err_msg); _ev.recoverable = (err_recoverable); \
    i_Event_Bus.publish(wolif::event::topic::kErrorRaised, _ev); \
} while(0)

// libmodbus（thirdparty 自带版本）超时设置接口接收 const struct timeval*：
// 响应超时 1s，字节超时 0.5s，保持与原三参数调用一致的语义。
static void SetModbusTimeouts(modbus_t* mctx) {
    struct timeval tv{};
    tv.tv_sec  = 1;
    tv.tv_usec = 0;
    modbus_set_response_timeout(mctx, &tv);
    tv.tv_sec  = 0;
    tv.tv_usec = 500000;
    modbus_set_byte_timeout(mctx, &tv);
}

// 返回 -1 表示脚本执行失败；>=0 表示正常数值
static double run_command(const std::string& cmd) {
    std::array<char, 256> buffer{};
    std::string result;

    FILE* pipe = popen(cmd.c_str(), "r");
    if (!pipe) {
        std::cerr << "run_command: popen failed: " << cmd << "\n";
        return -1.0;
    }

    while (fgets(buffer.data(), buffer.size(), pipe) != nullptr) {
        result += buffer.data();
    }
    int rc = pclose(pipe);

    size_t start_pos = result.find("{");
    size_t end_pos = result.find("}");

    if (start_pos != std::string::npos && end_pos != std::string::npos && end_pos > start_pos) {
        std::string data = result.substr(start_pos + 1, end_pos - start_pos - 1);
        try {
            return std::stod(data);
        } catch (const std::exception& e) {
            std::cerr << "run_command: stod failed on '" << data << "', cmd=" << cmd << "\n";
            return -1.0;
        }
    }
    std::cerr << "run_command: no {..} in output, rc=" << rc << ", out=" << result << ", cmd=" << cmd << "\n";
    return -1.0;
}

static void _save_vector_vector(std::string name,std::vector<std::vector<double>> data)
{
    std::ofstream outputFile2(name);
    if (outputFile2.is_open()) 
    {
        for (const auto& row : data) 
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

static void _save_vector(std::string name,std::vector<double> data)
{
    std::ofstream outputFile2(name);
    if (outputFile2.is_open()) 
    {
        for (size_t i = 0; i < data.size(); ++i) 
        {
            outputFile2 << data[i];
            if (i != data.size() - 1)
            {
                outputFile2 << ",";
            }           
        }
        outputFile2 << "\n";
        outputFile2.close();
    }
}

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

using Vec3 = Eigen::Vector3d;

/* ======================= 数据结构 ======================= */

struct Plane {
    Vec3 point;    // 平面上一点
    Vec3 normal;   // 单位法向
};

struct Line3D {
    Vec3 point;     // 直线上一点
    Vec3 direction; // 单位方向向量
};

inline double clamp(double x, double lo, double hi)
{
    return (x < lo) ? lo : (x > hi) ? hi : x;
}

/* ======================= 工具函数 ======================= */

// ---------- 平面拟合（最小二乘 / PCA） ----------
static Plane fitPlane(const std::vector<Vec3>& points)
{
    Vec3 centroid = Vec3::Zero();
    for (const auto& p : points) centroid += p;
    centroid /= points.size();

    Eigen::MatrixXd A(points.size(), 3);
    for (size_t i = 0; i < points.size(); ++i)
        A.row(i) = (points[i] - centroid).transpose();

    Eigen::JacobiSVD<Eigen::MatrixXd> svd(
        A, Eigen::ComputeThinV);

    Vec3 normal = svd.matrixV().col(2); // 最小奇异值方向

    return { centroid, normal.normalized() };
}

// ---------- 直线拟合（TLS / PCA） ----------
static Line3D fitLinePCA(const std::vector<Vec3>& points)
{
    Vec3 centroid = Vec3::Zero();
    for (const auto& p : points) centroid += p;
    centroid /= points.size();

    Eigen::MatrixXd A(points.size(), 3);
    for (size_t i = 0; i < points.size(); ++i)
        A.row(i) = (points[i] - centroid).transpose();

    Eigen::JacobiSVD<Eigen::MatrixXd> svd(
        A, Eigen::ComputeThinV);

    Vec3 direction = svd.matrixV().col(0); // 最大奇异值方向

    return { centroid, direction.normalized() };
}

// ---------- 点投影到平面 ----------
static Vec3 projectPointToPlane(const Vec3& p, const Plane& plane)
{
    double d = plane.normal.dot(p - plane.point);
    return p - d * plane.normal;
}

// ---------- 直线投影到平面 ----------
static Line3D projectLineToPlane(const Line3D& line, const Plane& plane)
{
    Vec3 p_proj = projectPointToPlane(line.point, plane);

    Vec3 d_proj = line.direction
        - plane.normal * plane.normal.dot(line.direction);

    if (d_proj.norm() < 1e-8) {
        std::cerr << "Warning: line nearly perpendicular to plane." << std::endl;
    }

    return { p_proj, d_proj.normalized() };
}

// ---------- 直线-线段最短距离 ----------
static double distanceLineToSegment(
    const Vec3& l0, const Vec3& l1,
    const Vec3& s0, const Vec3& s1)
{
    Vec3 u = l1 - l0;
    Vec3 v = s1 - s0;
    Vec3 w = l0 - s0;

    double a = u.dot(u);
    double b = u.dot(v);
    double c = v.dot(v);
    double d = u.dot(w);
    double e = v.dot(w);

    double denom = a * c - b * b;
    double sc, tc;

    if (denom < 1e-12) {
        sc = 0.0;
        tc = e / c;
    } else {
        sc = (b * e - c * d) / denom;
        tc = (a * e - b * d) / denom;
    }

    tc = clamp(tc, 0.0, 1.0);

    Vec3 dP = w + sc * u - tc * v;
    return dP.norm();
}



// 记录最近一次连接参数，供 ReconnectModbus 复用
static std::string g_flexiv_ip;
static int g_flexiv_port = 502;

int OpenModbus(std::string ip,int port) {
    g_flexiv_ip = ip;
    g_flexiv_port = port;
    if (NULL!=ctx)
    {
        modbus_close(ctx);
        modbus_free(ctx);
        ctx=NULL;
        is_stop.store(true);
    }
    ctx = modbus_new_tcp(ip.c_str(), port);
    if (ctx == nullptr) {
        std::cerr << "Unable to create the libmodbus context\n";
        PUB_FLEXIV_ERROR("modbus_new_tcp failed", true);
        return -1;
    }
    SetModbusTimeouts(ctx);

    if (modbus_connect(ctx) == -1) {
        std::cerr << "Connection failed: " << modbus_strerror(errno) << "\n";
        modbus_free(ctx);
        ctx = NULL;
        is_stop.store(true);
        PUB_FLEXIV_OFFLINE("connect failed: " + std::string(modbus_strerror(errno)));
        PUB_FLEXIV_ERROR("OpenModbus connect failed: " + std::string(modbus_strerror(errno)), false);
        return -2;
    }

    int sock = modbus_get_socket(ctx);
    if (sock >= 0) {
        int keepalive = 1;
        setsockopt(sock, SOL_SOCKET, SO_KEEPALIVE, &keepalive, sizeof(keepalive));
        int idle = 10;
        int intvl = 5;
        int cnt = 3;
        setsockopt(sock, IPPROTO_TCP, TCP_KEEPIDLE, &idle, sizeof(idle));
        setsockopt(sock, IPPROTO_TCP, TCP_KEEPINTVL, &intvl, sizeof(intvl));
        setsockopt(sock, IPPROTO_TCP, TCP_KEEPCNT, &cnt, sizeof(cnt));
    }

    is_stop.store(false);
    PUB_FLEXIV_ONLINE(ip);
    return 0;
}

// P0：Modbus 通讯失败后自动重连，最多重试 3 次
static bool ReconnectModbus() {
    for (int i = 0; i < 3; i++) {
        std::cerr << "ReconnectModbus attempt " << (i+1) << "/3\n";
        if (NULL != ctx) {
            modbus_close(ctx);
            modbus_free(ctx);
            ctx = NULL;
        }
        ctx = modbus_new_tcp(g_flexiv_ip.c_str(), g_flexiv_port);
        if (ctx == nullptr) { std::this_thread::sleep_for(std::chrono::milliseconds(300)); continue; }
        SetModbusTimeouts(ctx);
        if (modbus_connect(ctx) == 0) {
            int sock = modbus_get_socket(ctx);
            if (sock >= 0) {
                int keepalive = 1;
                setsockopt(sock, SOL_SOCKET, SO_KEEPALIVE, &keepalive, sizeof(keepalive));
            }
            is_stop.store(false);
            std::cerr << "ReconnectModbus OK\n";
            PUB_FLEXIV_ONLINE(g_flexiv_ip);
            return true;
        }
        modbus_free(ctx);
        ctx = NULL;
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }
    std::cerr << "ReconnectModbus FAILED after 3 attempts\n";
    is_stop.store(true);
    PUB_FLEXIV_OFFLINE("reconnect failed after 3 attempts");
    PUB_FLEXIV_ERROR("ReconnectModbus failed, giving up", false);
    return false;
}

static float ConvertToFloatUsingPointer(uint16_t low, uint16_t high) {
    // // 组合两个16位值为32位整数（小端序）
    // uint32_t combined = (static_cast<uint32_t>(high) << 16) | low;
    
    // // 通过指针重新解释类型（危险但高效）
    // return *reinterpret_cast<float*>(&combined);
    uint32_t combined = (static_cast<uint32_t>(high) << 16) | low;
    float value;
    
    // 安全地将整数位拷贝到 float 变量中
    std::memcpy(&value, &combined, sizeof(float));
    
    return value;
}

void ConvertFromFloatUsingPointer(float value, uint16_t &low, uint16_t &high) {
    // // 1. 获取 float 的原始二进制位
    // // 警告：违反严格别名规则 (Strict Aliasing Rule)，但在旧编译器或特定嵌入式环境下常用
    // uint32_t combined = *reinterpret_cast<uint32_t*>(&value);

    // // 2. 提取低 16 位
    // low = static_cast<uint16_t>(combined & 0xFFFF);

    // // 3. 提取高 16 位 (右移 16 位)
    // high = static_cast<uint16_t>(combined >> 16);

    uint32_t combined;
    // std::memcpy 是合法的“类型双关”方式
    // 现代编译器会将其优化为寄存器操作，没有函数调用开销
    std::memcpy(&combined, &value, sizeof(float));

    // 提取高低位 (假设小端序)
    low = static_cast<uint16_t>(combined & 0xFFFF);
    high = static_cast<uint16_t>(combined >> 16);
}


static void shortenSegments(std::vector<std::vector<double>> &ref_pos,double START_MOVE_DISTANCE=1.0,double END_MOVE_DISTANCE=1.0) {
    // 步长为2，每次处理一对点 (i 为起点, i+1 为终点)
    for (size_t i = 0; i + 1 < ref_pos.size(); i += 2) {
        // 获取起点和终点的引用
        std::vector<double>& start = ref_pos[i]; // 起点只读
        std::vector<double>& end = ref_pos[i+1];       // 终点需要修改

        // 确保数据维度正确 (3D)
        if (start.size() != 3 || end.size() != 3) {
            std::cerr << "Warning: Data at index " << i << " is not 3D." << std::endl;
            continue;
        }

        // 1. 计算向量 vec = end - start
        double dx = end[0] - start[0];
        double dy = end[1] - start[1];
        double dz = end[2] - start[2];

        // 2. 计算模长 (Length)
        double length = std::sqrt(dx * dx + dy * dy + dz * dz);

        // 3. 计算并移动
        // 防止除以零（如果起点和终点重合，则不处理）
        if (length > START_MOVE_DISTANCE+END_MOVE_DISTANCE) {
            // 计算缩放比例: 1mm / 当前长度
            double s_ratio = START_MOVE_DISTANCE / length;
            double e_ratio = END_MOVE_DISTANCE / length;
            // 如果线段长度小于 1mm，通常有两种处理方式：
            // A. 让终点越过起点（按数学公式会发生这种情况）
            // B. 让终点与起点重合（Clamp to start）
            // 这里采用标准向量减法。如果需要防止翻转，可以加上: if(length < 1.0) ratio = 1.0;

            // 更新终点坐标: End_new = End_old - (Vector * ratio)

            start[0] += dx * s_ratio;
            start[1] += dy * s_ratio;
            start[2] += dz * s_ratio;

            end[0] -= dx * e_ratio;
            end[1] -= dy * e_ratio;
            end[2] -= dz * e_ratio;
        }
    }
}

/*
uint8_t GetGrindTerminationSignal(const std::vector<std::vector<double>> &ref_pos,double gtc,std::atomic<int> &stop_state)
{
    int ret=3;
    if (NULL==ctx||is_stop.load()){return 3;}
    int count=0;
    if (ref_pos.size()<2 || ref_pos.size() % 2 != 0) 
    {
        return 3;
    }
    _save_vector_vector("./tmp/ref_pos.csv",ref_pos);
    std::vector<std::vector<double>> ref_pos_mod=ref_pos;
    shortenSegments(ref_pos_mod,5,8);
    _save_vector_vector("./tmp/ref_pos_mod.csv",ref_pos_mod);

    {
        uint16_t data[12]={0,0,0,0,0,0,0,0,0,0,0,0};
        
        // ConvertFromFloatUsingPointer(ref_pos_mod[0][0], data[0], data[1]);
        // ConvertFromFloatUsingPointer(ref_pos_mod[0][1], data[2], data[3]);
        // ConvertFromFloatUsingPointer(ref_pos_mod[0][2], data[4], data[5]);
        // ConvertFromFloatUsingPointer(ref_pos_mod[1][0], data[6], data[7]);
        // ConvertFromFloatUsingPointer(ref_pos_mod[1][1], data[8], data[9]);
        // ConvertFromFloatUsingPointer(ref_pos_mod[1][2], data[10], data[11]);
        
        int n=ref_pos_mod.size();
        ConvertFromFloatUsingPointer(ref_pos_mod[n-4][0], data[0], data[1]);
        ConvertFromFloatUsingPointer(ref_pos_mod[n-4][1], data[2], data[3]);
        ConvertFromFloatUsingPointer(ref_pos_mod[n-4][2], data[4], data[5]);
        ConvertFromFloatUsingPointer(ref_pos_mod[n-3][0], data[6], data[7]);
        ConvertFromFloatUsingPointer(ref_pos_mod[n-3][1], data[8], data[9]);
        ConvertFromFloatUsingPointer(ref_pos_mod[n-3][2], data[10], data[11]);


        if (modbus_write_registers(ctx, 144, 12, data) == -1) {
            return 3;
        }
    }
    

    double dis_max=std::numeric_limits<double>::max();
    std::vector<std::pair<Vec3, Vec3>> segments;
    std::vector<Vec3> plane_points;
    for (size_t i=0;i<ref_pos_mod.size();i=i+2)
    {
        segments.push_back({{ref_pos_mod[i][0], ref_pos_mod[i][1], ref_pos_mod[i][2]},{ref_pos_mod[i+1][0], ref_pos_mod[i+1][1], ref_pos_mod[i+1][2]} });
        plane_points.push_back({ref_pos_mod[i][0], ref_pos_mod[i][1], ref_pos_mod[i][2]});
        plane_points.push_back({ref_pos_mod[i+1][0], ref_pos_mod[i+1][1], ref_pos_mod[i+1][2]});
    }
    Plane P = fitPlane(plane_points);
    std::vector<Vec3> line_points;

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
        line_points.clear();
        while ((0x0001&flag)&&!is_stop.load()&&(0==stop_state.load()||2==stop_state.load()))
        {
            auto start_time = std::chrono::steady_clock::now();
            uint16_t data[6]={0,0,0,0,0,0};

            if (modbus_read_registers(ctx, 84, 6, data) == -1) {
                std::cerr << "Read failed: " << modbus_strerror(errno) << "\n";
                return 3;
            }
            double x=ConvertToFloatUsingPointer(data[0], data[1])*1000;
            double y=ConvertToFloatUsingPointer(data[2], data[3])*1000;
            double z=ConvertToFloatUsingPointer(data[4], data[5])*1000;
            line_points.push_back({x,y,z});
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

        if (line_points.size()>0)
        {

            ////////////////////////////////////////
            std::vector<double> tmp;
            for (size_t i=0;i<line_points.size();i++)
            {
                tmp.push_back(line_points[i].x());
                tmp.push_back(line_points[i].y());
                tmp.push_back(line_points[i].z());
            }
            tmp_data[std::to_string(tmp_count++)]=tmp;//////////
            tmp_data2.push_back(tmp);
            ///////////////////////////////////////

            Line3D A = fitLinePCA(line_points);
            Line3D B = projectLineToPlane(A, P);

            double min_dist = std::numeric_limits<double>::max();
            int closest_idx = 0;
            for (size_t i = 0; i < segments.size(); ++i) 
            {
                double d = distanceLineToSegment(
                                B.point,
                                B.point + B.direction,
                                segments[i].first,
                                segments[i].second);
                if (d<1e-6)
                {
                    closest_idx = static_cast<int>(i);
                    break;
                }
                if (d < min_dist) {
                    min_dist = d;
                    closest_idx = static_cast<int>(i);
                }
            }

            //起点和终点写入寄存器
            uint16_t data[12]={0,0,0,0,0,0,0,0,0,0,0,0};
            
            // ConvertFromFloatUsingPointer(segments[closest_idx].first.x(), data[0], data[1]);
            // ConvertFromFloatUsingPointer(segments[closest_idx].first.y(), data[2], data[3]);
            // ConvertFromFloatUsingPointer(segments[closest_idx].first.z(), data[4], data[5]);
            // ConvertFromFloatUsingPointer(segments[closest_idx].second.x(), data[6], data[7]);
            // ConvertFromFloatUsingPointer(segments[closest_idx].second.y(), data[8], data[9]);
            // ConvertFromFloatUsingPointer(segments[closest_idx].second.z(), data[10], data[11]);
            // printf("start pos:%f,%f,%f\n",segments[closest_idx].first.x(),segments[closest_idx].first.y(),segments[closest_idx].first.z());
            // printf("start end:%f,%f,%f\n",segments[closest_idx].second.x(),segments[closest_idx].second.y(),segments[closest_idx].second.z());
            
            int n=ref_pos_mod.size();
            ConvertFromFloatUsingPointer(ref_pos_mod[n-4][0], data[0], data[1]);
            ConvertFromFloatUsingPointer(ref_pos_mod[n-4][1], data[2], data[3]);
            ConvertFromFloatUsingPointer(ref_pos_mod[n-4][2], data[4], data[5]);
            ConvertFromFloatUsingPointer(ref_pos_mod[n-3][0], data[6], data[7]);
            ConvertFromFloatUsingPointer(ref_pos_mod[n-3][1], data[8], data[9]);
            ConvertFromFloatUsingPointer(ref_pos_mod[n-3][2], data[10], data[11]);
            printf("start pos:%f,%f,%f\n",ref_pos_mod[n-4][0],ref_pos_mod[n-4][1],ref_pos_mod[n-4][2]);
            printf("start end:%f,%f,%f\n",ref_pos_mod[n-3][0],ref_pos_mod[n-3][1],ref_pos_mod[n-3][2]);
            
            if (modbus_write_registers(ctx, 144, 12, data) == -1) {
                return 3;
            }

            double dis=distanceLineToSegment(
                            B.point,
                            B.point + B.direction,
                            segments[segments.size()-1].first,
                            segments[segments.size()-1].second);
            if (dis<gtc)
            {
                ret=2;
                break;
            }
            if (dis<=dis_max)
            {
                dis_max=dis;
                count=0;
            }
            else
            {
                count++;
            }
            if (count>20)
            {
                ret=3;
                break;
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
        _save_vector_vector(name2,tmp_data2);

    }
    ////////////////////////////////
    return ret;
}
*/

double getDist(const std::vector<double>& p1, const std::vector<double>& p2) {
    double dx = p1[0] - p2[0];
    double dy = p1[1] - p2[1];
    double dz = p1[2] - p2[2];
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

/**
 * @brief 查找第一个长度超过最后一条线段的线段，并计算两者平均距离
 * * @param ref_pos       [输入] 点集数组 (每两行为一条线段: 0-1, 2-3, ...)
 * @param out_target_p1 [输出] 找到的目标线段起点
 * @param out_target_p2 [输出] 找到的目标线段终点
 * @param out_base_p1   [输出] 基准线段(最后一条)起点
 * @param out_base_p2   [输出] 基准线段(最后一条)终点
 * @param out_avg_dist  [输出] 目标线段与基准线段的平均距离
 * @return true         如果找到了符合条件的线段
 * @return false        如果没找到，或者数据格式错误
 */
/*
bool findFirstLongerSegment(
    const std::vector<std::vector<double>>& ref_pos,
    std::vector<double>& out_target_p1,
    std::vector<double>& out_target_p2,
    std::vector<double>& out_base_p1,
    std::vector<double>& out_base_p2,
    double& out_dist // <--- 新增参数：平均距离
) {
    size_t n = ref_pos.size();

    // 1. 数据校验：至少需要 4 个点（2个组成目标，2个组成基准）
    if (n < 4 || n % 2 != 0) {
        std::cerr << "[Warning] Data size is invalid (size: " << n << ")" << std::endl;
        return false;
    }

    // 2. 提取基准线段（最后两个点）
    out_base_p1 = ref_pos[n - 2];
    out_base_p2 = ref_pos[n - 1];
    
    // 基准线方向向量 D = P2 - P1
    double dx = out_base_p2[0] - out_base_p1[0];
    double dy = out_base_p2[1] - out_base_p1[1];
    double dz = out_base_p2[2] - out_base_p1[2];
    double D_len_sq = dx*dx + dy*dy + dz*dz;

    if (D_len_sq < 1e-9) {
        std::cerr << "[Error] Baseline length is too short." << std::endl;
        return false;
    }

    double baselineLen = std::sqrt(D_len_sq);

    // 3. 遍历查找前面的线段
    for (size_t i = 0; i < n - 2; i += 2) {
        const auto& p1 = ref_pos[i];
        const auto& p2 = ref_pos[i + 1];
        double currentLen = getDist(p1, p2);

        // 判断长度是否满足要求（基准长度的 75%）
        if (currentLen > 0.001 * baselineLen) {
            
            // A. 填充输出点
            out_target_p1 = p1;
            out_target_p2 = p2;

            // B. 计算目标线段的中点 M
            double mx = (p1[0] + p2[0]) / 2.0;
            double my = (p1[1] + p2[1]) / 2.0;
            double mz = (p1[2] + p2[2]) / 2.0;

            // C. 计算向量 A = M - out_base_p1
            double ax = mx - out_base_p1[0];
            double ay = my - out_base_p1[1];
            double az = mz - out_base_p1[2];

            // D. 计算 A 在基准方向 D 上的投影比例 t
            // t = (A · D) / |D|^2
            double t = (ax * dx + ay * dy + az * dz) / D_len_sq;

            // E. 计算投影点 P_proj 在直线上的坐标
            double proj_x = out_base_p1[0] + t * dx;
            double proj_y = out_base_p1[1] + t * dy;
            double proj_z = out_base_p1[2] + t * dz;

            // F. 最终距离 = 中点 M 到投影点 P_proj 的距离
            out_dist = std::sqrt(std::pow(mx - proj_x, 2) +
                                 std::pow(my - proj_y, 2) +
                                 std::pow(mz - proj_z, 2));

            return true; 
        }
    }

    return false; // 未找到符合长度条件的线段
}
*/
bool findFirstLongerSegment(
    const std::vector<std::vector<double>>& ref_pos,
    std::vector<double>& out_target_p1,
    std::vector<double>& out_target_p2,
    std::vector<double>& out_base_p1,
    std::vector<double>& out_base_p2,
    double& out_dist // <--- 新增参数：平均距离
) {
    size_t n = ref_pos.size();

    // 1. 数据校验：至少需要 4 个点（2个组成目标，2个组成基准）
    if (n < 4 || n % 2 != 0) {
        std::cerr << "[Warning] Data size is invalid (size: " << n << ")" << std::endl;
        return false;
    }

    // 2. 提取基准线段（最后两个点）
    out_base_p1 = ref_pos[n - 2];
    out_base_p2 = ref_pos[n - 1];
    
    // 基准线方向向量 D = P2 - P1
    double dx = out_base_p2[0] - out_base_p1[0];
    double dy = out_base_p2[1] - out_base_p1[1];
    double dz = out_base_p2[2] - out_base_p1[2];
    double D_len_sq = dx*dx + dy*dy + dz*dz;

    if (D_len_sq < 1e-9) {
        std::cerr << "[Error] Baseline length is too short." << std::endl;
        return false;
    }

    //double baselineLen = std::sqrt(D_len_sq);

    size_t num_candidates = (n - 2) / 2;
    std::vector<double> lengths(num_candidates);
    double sum_len = 0.0;
    for (size_t i = 0; i < num_candidates; ++i) {
        lengths[i] = getDist(ref_pos[i * 2], ref_pos[i * 2 + 1]);
        sum_len += lengths[i];
    }
    double raw_avg_len = sum_len / num_candidates;

    size_t count=0;
    sum_len = 0.0;
    for (size_t i = 0; i < num_candidates; ++i) {
        lengths[i] = getDist(ref_pos[i * 2], ref_pos[i * 2 + 1]);
        if (lengths[i]>0.75*raw_avg_len)
        {
            sum_len += lengths[i];
            count++;
        }
    }
    raw_avg_len = sum_len / count;


    // 3. 遍历查找前面的线段
    for (size_t i = 0; i < n - 2; i += 2) {
        const auto& p1 = ref_pos[i];
        const auto& p2 = ref_pos[i + 1];
        double currentLen = getDist(p1, p2);

        // 判断长度是否满足要求（基准长度的 95%）
        if (currentLen > 0.95 * raw_avg_len) {
            
            // A. 填充输出点
            out_target_p1 = p1;
            out_target_p2 = p2;
            break;
        }
    }

    //遍历查找前面的线段
    for (size_t i = 0; i < n - 2; i += 2) {
        const auto& p1 = ref_pos[i];
        const auto& p2 = ref_pos[i + 1];
        double currentLen = getDist(p1, p2);

        // 判断长度是否满足要求（基准长度的 95%）
        if (currentLen > 0.5 * raw_avg_len) {

            // B. 计算目标线段的中点 M
            double mx = (p1[0] + p2[0]) / 2.0;
            double my = (p1[1] + p2[1]) / 2.0;
            double mz = (p1[2] + p2[2]) / 2.0;

            // C. 计算向量 A = M - out_base_p1
            double ax = mx - out_base_p1[0];
            double ay = my - out_base_p1[1];
            double az = mz - out_base_p1[2];

            // D. 计算 A 在基准方向 D 上的投影比例 t
            // t = (A · D) / |D|^2
            double t = (ax * dx + ay * dy + az * dz) / D_len_sq;

            // E. 计算投影点 P_proj 在直线上的坐标
            double proj_x = out_base_p1[0] + t * dx;
            double proj_y = out_base_p1[1] + t * dy;
            double proj_z = out_base_p1[2] + t * dz;

            // F. 最终距离 = 中点 M 到投影点 P_proj 的距离
            out_dist = std::sqrt(std::pow(mx - proj_x, 2) +
                                 std::pow(my - proj_y, 2) +
                                 std::pow(mz - proj_z, 2));

            return true; 
        }
    }


    return false; // 未找到符合长度条件的线段
}




/*
uint8_t GetGrindTerminationSignal(const std::vector<std::vector<double>> &ref_pos,double gtc,std::atomic<int> &stop_state)
{
    if (NULL==ctx||is_stop.load()){return 3;}
    if (ref_pos.size()<2 || ref_pos.size() % 2 != 0) 
    {
        return 3;
    }
    _save_vector_vector("./tmp/ref_pos.csv",ref_pos);
    std::vector<std::vector<double>> ref_pos_mod=ref_pos;
    shortenSegments(ref_pos_mod,2);
    
    std::vector<double> out_target_p1;
    std::vector<double> out_target_p2;
    std::vector<double> out_base_p1;
    std::vector<double> out_base_p2;
    double out_avg_dist;
    bool ret=findFirstLongerSegment(ref_pos_mod,out_target_p1,out_target_p2,out_base_p1,out_base_p2,out_avg_dist);
    if (!ret)
    {
        return 3;
    }

    ref_pos_mod.clear();
    ref_pos_mod.push_back(out_target_p1);
    ref_pos_mod.push_back(out_target_p2);
    ref_pos_mod.push_back(out_base_p1);
    ref_pos_mod.push_back(out_base_p2);
    _save_vector_vector("./tmp/ref_pos_mod.csv",ref_pos_mod);

    {
        uint16_t data[26];
        memset(data,0,sizeof(data));
        ConvertFromFloatUsingPointer(out_target_p1[0], data[0], data[1]);
        ConvertFromFloatUsingPointer(out_target_p1[1], data[2], data[3]);
        ConvertFromFloatUsingPointer(out_target_p1[2], data[4], data[5]);
        ConvertFromFloatUsingPointer(out_target_p2[0], data[6], data[7]);
        ConvertFromFloatUsingPointer(out_target_p2[1], data[8], data[9]);
        ConvertFromFloatUsingPointer(out_target_p2[2], data[10], data[11]);

        ConvertFromFloatUsingPointer(out_base_p1[0], data[12], data[13]);
        ConvertFromFloatUsingPointer(out_base_p1[1], data[14], data[15]);
        ConvertFromFloatUsingPointer(out_base_p1[2], data[16], data[17]);
        ConvertFromFloatUsingPointer(out_base_p2[0], data[18], data[19]);
        ConvertFromFloatUsingPointer(out_base_p2[1], data[20], data[21]);
        ConvertFromFloatUsingPointer(out_base_p2[2], data[22], data[23]);

        ConvertFromFloatUsingPointer(out_avg_dist, data[24], data[25]);

        if (modbus_write_registers(ctx, 144, 26, data) == -1) {
            return 3;
        }
    }

    ////////////////
    nlohmann::ordered_json tmp_data;
    std::vector<std::vector<double>> tmp_data2;
    int tmp_count=0;
    ////////////////
    std::vector<Vec3> line_points;

    while (!is_stop.load()&&(0==stop_state.load()||2==stop_state.load()))
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        uint16_t flag=0;
        if (modbus_read_registers(ctx, 168, 1, &flag) == -1) 
        {
            std::cerr << "Read failed: " << modbus_strerror(errno) << "\n";
            return 3;
        }
        line_points.clear();
        while ((0x0001&flag)&&!is_stop.load()&&(0==stop_state.load()||2==stop_state.load()))
        {
            auto start_time = std::chrono::steady_clock::now();
            uint16_t data[6]={0,0,0,0,0,0};

            if (modbus_read_registers(ctx, 84, 6, data) == -1) {
                std::cerr << "Read failed: " << modbus_strerror(errno) << "\n";
                return 3;
            }
            double x=ConvertToFloatUsingPointer(data[0], data[1])*1000;
            double y=ConvertToFloatUsingPointer(data[2], data[3])*1000;
            double z=ConvertToFloatUsingPointer(data[4], data[5])*1000;
            line_points.push_back({x,y,z});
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

        if (line_points.size()>0)
        {

            ////////////////////////////////////////
            std::vector<double> tmp;
            for (size_t i=0;i<line_points.size();i++)
            {
                tmp.push_back(line_points[i].x());
                tmp.push_back(line_points[i].y());
                tmp.push_back(line_points[i].z());
            }
            tmp_data[std::to_string(tmp_count++)]=tmp;//////////
            tmp_data2.push_back(tmp);
            ///////////////////////////////////////
            break;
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
        _save_vector_vector(name2,tmp_data2);

    }

    return 2;
}
*/

uint8_t GetGrindTerminationSignal(const std::vector<std::vector<double>> &ref_pos,double gtc,int32_t type,std::vector<double> offset,int posn,std::atomic<int> &stop_state)
{
    if (NULL==ctx||is_stop.load()){return 3;}
    if (ref_pos.size()<2 || ref_pos.size() % 2 != 0) 
    {
        return 3;
    }

    // if (ref_pos.size()/2<=(size_t)posn)
    // {
    //     return 3;
    // }

    _save_vector_vector("./tmp/ref_pos.csv",ref_pos);
    std::vector<std::vector<double>> ref_pos_mod=ref_pos;
    if (offset.size()!=2)
    {
        shortenSegments(ref_pos_mod,0,0);
    }
    else
    {
        shortenSegments(ref_pos_mod,offset[0],offset[1]);
    }
    
    std::vector<double> out_target_p1;
    std::vector<double> out_target_p2;
    std::vector<double> out_base_p1;
    std::vector<double> out_base_p2;
    double out_avg_dist=0;
    bool ret=findFirstLongerSegment(ref_pos_mod,out_target_p1,out_target_p2,out_base_p1,out_base_p2,out_avg_dist);
    if (!ret)
    {
        return 3;
    }
    std::vector<std::vector<double>> ref_pos_mod2;
    ref_pos_mod2.clear();
    ref_pos_mod2.push_back(out_target_p1);
    ref_pos_mod2.push_back(out_target_p2);
    ref_pos_mod2.push_back(out_base_p1);
    ref_pos_mod2.push_back(out_base_p2);
    _save_vector_vector("./tmp/ref_pos_mod.csv",ref_pos_mod2);

    {
        uint16_t data[12];
        memset(data,0,sizeof(data));
        int n=ref_pos_mod.size();
        /*
        ConvertFromFloatUsingPointer(ref_pos_mod[n-2-2*posn][0], data[0], data[1]);
        ConvertFromFloatUsingPointer(ref_pos_mod[n-2-2*posn][1], data[2], data[3]);
        ConvertFromFloatUsingPointer(ref_pos_mod[n-2-2*posn][2], data[4], data[5]);
        ConvertFromFloatUsingPointer(ref_pos_mod[n-1-2*posn][0], data[6], data[7]);
        ConvertFromFloatUsingPointer(ref_pos_mod[n-1-2*posn][1], data[8], data[9]);
        ConvertFromFloatUsingPointer(ref_pos_mod[n-1-2*posn][2], data[10], data[11]);
        */
        ConvertFromFloatUsingPointer(out_target_p1[0], data[0], data[1]);
        ConvertFromFloatUsingPointer(out_target_p1[1], data[2], data[3]);
        ConvertFromFloatUsingPointer(out_target_p1[2], data[4], data[5]);
        ConvertFromFloatUsingPointer(out_target_p2[0], data[6], data[7]);
        ConvertFromFloatUsingPointer(out_target_p2[1], data[8], data[9]);
        ConvertFromFloatUsingPointer(out_target_p2[2], data[10], data[11]);

        if (modbus_write_registers(ctx, 144, 12, data) == -1) {
            std::cerr << "Write reg 144 failed: " << modbus_strerror(errno) << ", try reconnect\n";
            if (!ReconnectModbus()) return 4;  // 4=通讯失败
            if (modbus_write_registers(ctx, 144, 12, data) == -1) {
                std::cerr << "Write reg 144 still failed after reconnect: " << modbus_strerror(errno) << "\n";
                return 4;
            }
        }
    }


    int count=0;
    auto loop_start = std::chrono::steady_clock::now();  // P0：墙钟超时基准
    Vec3 last_end_point = Vec3::Zero();                  // P0：位置不变检测
    int stuck_rounds = 0;
    ////////////////
    nlohmann::ordered_json tmp_data;
    std::vector<std::vector<double>> tmp_data2;
    int tmp_count=0;
    ////////////////
    std::vector<Vec3> line_points;

    while (!is_stop.load()&&(0==stop_state.load()||2==stop_state.load()))
    {
        // P0：墙钟超时 300s
        auto wall_elapsed = std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::steady_clock::now() - loop_start).count();
        if (wall_elapsed > 300) {
            std::cerr << "Grind loop wall-clock timeout 300s, force exit\n";
            PUB_FLEXIV_ERROR("Grind loop wall-clock timeout 300s", false);
            return 4;
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        uint16_t flag=0;
        if (modbus_read_registers(ctx, 168, 1, &flag) == -1)
        {
            std::cerr << "Read reg 168 failed: " << modbus_strerror(errno) << ", try reconnect\n";
            if (!ReconnectModbus()) return 4;
            continue;  // 重连成功，下一轮重读
        }
        line_points.clear();
        while ((0x0001&flag)&&!is_stop.load()&&(0==stop_state.load()||2==stop_state.load()))
        {
            auto start_time = std::chrono::steady_clock::now();
            uint16_t data[6]={0,0,0,0,0,0};

            if (modbus_read_registers(ctx, 84, 6, data) == -1) {
                std::cerr << "Read reg 84 failed: " << modbus_strerror(errno) << ", try reconnect\n";
                if (!ReconnectModbus()) return 4;
                continue;  // 重连成功，内层重读
            }
            double x=ConvertToFloatUsingPointer(data[0], data[1])*1000;
            double y=ConvertToFloatUsingPointer(data[2], data[3])*1000;
            double z=ConvertToFloatUsingPointer(data[4], data[5])*1000;
            line_points.push_back({x,y,z});
            if (modbus_read_registers(ctx, 168, 1, &flag) == -1)
            {
                std::cerr << "Read reg 168(inner) failed: " << modbus_strerror(errno) << ", try reconnect\n";
                if (!ReconnectModbus()) return 4;
                break;  // 重连成功，跳出内层重新等 flag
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
                std::this_thread::yield();
        }

        if (line_points.size()>0)
        {

            ////////////////////////////////////////
            std::vector<double> tmp;
            for (size_t i=0;i<line_points.size();i++)
            {
                tmp.push_back(line_points[i].x());
                tmp.push_back(line_points[i].y());
                tmp.push_back(line_points[i].z());
            }
            tmp_data[std::to_string(tmp_count++)]=tmp;
            tmp_data2.push_back(tmp);
            ///////////////////////////////////////
            count++;
            _save_vector(std::string("./depend/"+std::to_string(type)+"/tmp/")+std::to_string(count)+".csv", tmp);

            // P0：count 上限 60 轮，防止走死点位
            if (count > 60) {
                std::cerr << "Grind loop exceed 60 rounds, force exit\n";
                PUB_FLEXIV_ERROR("Grind loop exceed 60 rounds", false);
                return 4;
            }

            // P0：位置不变检测——连续 3 轮末点位移 < 0.01mm 判定卡死
            Vec3 cur_end = line_points.back();
            if (count > 1) {
                double moved = (cur_end - last_end_point).norm();
                if (moved < 0.01) {
                    stuck_rounds++;
                    if (stuck_rounds >= 3) {
                        std::cerr << "Grind robot stuck at fixed point, moved=" << moved << "mm for 3 rounds\n";
                        PUB_FLEXIV_ERROR("Robot stuck at fixed point, moved=" + std::to_string(moved) + "mm", false);
                        return 4;
                    }
                } else {
                    stuck_rounds = 0;
                }
            }
            last_end_point = cur_end;

            if (count>1)
            {
                double dis=run_command("python3 ./depend/"+std::to_string(type)+"/Terminatio"+std::to_string(type)+".py ./depend/"+std::to_string(type)+"/tmp/1.csv ./depend/"+std::to_string(type)+"/tmp/"+ std::to_string(count)+".csv");
                printf("实际打磨去除量:%f,目标打磨去除量:%f-%f\n",dis,out_avg_dist,gtc);
                if (dis < 0) {
                    std::cerr << "Termination script failed, dis=" << dis << ", force exit\n";
                    PUB_FLEXIV_ERROR("Termination script failed, dis=" + std::to_string(dis), false);
                    return 4;
                }
                if (dis>(out_avg_dist-gtc))
                {
                    break;
                }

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
        _save_vector_vector(name2,tmp_data2);

    }

    return 2;
}


//ctc:0~100
uint8_t GetCutTerminationSignal(double ctc,std::atomic<int> &stop_state)
{
    if (NULL==ctx||is_stop.load()){return -1;}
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
            dflag=true;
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
        _save_vector_vector(name2,tmp_data2);

    }
    ////////////////////////////////

    return 2;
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
}struct Point3D {
    double x, y, z;
    Point3D(double x = 0, double y = 0, double z = 0) : x(x), y(y), z(z) {}
};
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

// ======================= 独立方法：走点位 / 读点位（供 UI 直接调用） =======================

/**
 * @brief 下发目标点位让机器人运动（写 Modbus 寄存器 144 起 12 个 = P1(x,y,z)+P2(x,y,z)，mm）
 * @param p1 目标线段起点 [x,y,z]（mm）
 * @param p2 目标线段终点 [x,y,z]（mm）
 * @return 0 成功；-1 未连接；-2 参数错误；-3 Modbus 写失败
 */
int SendTargetPoint(const std::vector<double>& p1, const std::vector<double>& p2)
{
    if (NULL==ctx||is_stop.load()){return -1;}
    if (p1.size()<3||p2.size()<3){return -2;}
    uint16_t data[12]={0,0,0,0,0,0,0,0,0,0,0,0};
    ConvertFromFloatUsingPointer((float)p1[0], data[0], data[1]);
    ConvertFromFloatUsingPointer((float)p1[1], data[2], data[3]);
    ConvertFromFloatUsingPointer((float)p1[2], data[4], data[5]);
    ConvertFromFloatUsingPointer((float)p2[0], data[6], data[7]);
    ConvertFromFloatUsingPointer((float)p2[1], data[8], data[9]);
    ConvertFromFloatUsingPointer((float)p2[2], data[10], data[11]);
    if (modbus_write_registers(ctx, 144, 12, data) == -1) {
        std::cerr << "SendTargetPoint: write reg 144 failed: " << modbus_strerror(errno) << "\n";
        return -3;
    }
    return 0;
}

/**
 * @brief 读机器人当前末端位置（寄存器 84~89，float 小端，×1000 → mm）
 * @return {x,y,z}（mm）；空 = 未连接或读取失败
 */
std::vector<double> ReadCurrentPosition()
{
    if (NULL==ctx||is_stop.load()){return {};}
    uint16_t flag=0;
    if (modbus_read_registers(ctx, 168, 1, &flag) == -1) return {};
    uint16_t data[6]={0,0,0,0,0,0};
    if (modbus_read_registers(ctx, 84, 6, data) == -1) return {};
    double x=ConvertToFloatUsingPointer(data[0], data[1])*1000.0;
    double y=ConvertToFloatUsingPointer(data[2], data[3])*1000.0;
    double z=ConvertToFloatUsingPointer(data[4], data[5])*1000.0;
    return {x,y,z};
}

/**
 * @brief 检查 Modbus 连接是否有效：连接存在且能读到 168 标志寄存器
 * @return 0 已连接；-1 未连接/已停止；-2 读寄存器失败（连接已断开）
 */
int CheckModbusConnection()
{
    if (NULL==ctx||is_stop.load()){return -1;}
    uint16_t flag=0;
    if (modbus_read_registers(ctx, 168, 1, &flag) == -1) {
        std::cerr << "CheckModbusConnection: read reg 168 failed: " << modbus_strerror(errno) << "\n";
        return -2;
    }
    return 0;
}
