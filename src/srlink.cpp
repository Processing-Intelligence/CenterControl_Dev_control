/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */


#include "SR7Link.h"
#include <fstream>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <stdlib.h>
#include <pthread.h>
#include <iostream>
#include <cstdio>

#include <vector>
#include <cmath>
#include <numeric>
#include <algorithm>


#include "Configure.h"
#include "srlink.h"
#include "Error/error_manager.h"
#define InvalidData -1000000000
void CameraOfflineCallBack(int dwDeviceId, int cmd)
{
    std::cout << "device " << dwDeviceId << " off-line " << cmd;
}

static std::vector<int> split_ip(const std::string& ip) {
    std::vector<int> result;
    std::stringstream ss(ip);
    std::string segment;
    
    while (getline(ss, segment, '.')) {
        result.push_back(stoi(segment));
    }
    return result;
}

std::tuple<int, int> GetLink(const std::string &ip,double mapcoeff,double mapcoeffinit,std::vector<int> &data,std::vector<int> &usedata)
{
    data.clear();
    usedata.clear();
    int res=0;
    int ret=0;
    int* heightdata=NULL;
    unsigned int *encoderdata=NULL;
    int out_pos=0;
    SR7IF_ETHERNET_CONFIG SREthernetConFig;             //Ethernet communication settings
    //获取IP控件地址4个值
    std::vector<int> _ip=split_ip(ip);
    SREthernetConFig.abyIpAddress[0]=_ip[0];
    SREthernetConFig.abyIpAddress[1]=_ip[1];
    SREthernetConFig.abyIpAddress[2]=_ip[2];
    SREthernetConFig.abyIpAddress[3]=_ip[3];

    const int DEVICE_ID = 0;             //The communication device to communicate with.
    do{
        //连接相机
        int ret = SR7IF_EthernetOpenExt(DEVICE_ID, &SREthernetConFig,2000,CameraOfflineCallBack);
        if (ret != 0)
        {
            res=-1;
            std::string emsg = "SR7IF_EthernetOpenExt error code " + std::to_string(ret);
            printf("%s\n", emsg.c_str());
            wolif::error::ErrorManager::Instance().commError("srlink", emsg, ret & 0xFF);
            return std::make_tuple(res, 0);
        }
    
        int width = SR7IF_ProfileDataWidth(DEVICE_ID,nullptr);
        heightdata = new int[width];
        for(int i = 0; i < width; i ++)
        {
            heightdata[i] = InvalidData;
        }
 
        encoderdata = new unsigned int[width];
        ret = SR7IF_GetSingleProfile(DEVICE_ID,heightdata,encoderdata);
        if (ret != 0)
        {
            res=-2;
            printf("SR7IF_GetSingleProfile error code %d\n",ret);
            break;
        }
        sleep(1);

        double sum=0;
        int sum_n=0;
        for (int i = 0; i < width; i++)
        {
            //std::cout << "heightdata[" << i << "] = " << heightdata[i] << std::endl;
            if ( heightdata[i]!=InvalidData)
            {
                data.push_back(heightdata[i]);
            }
        }

        for (int i = 0; i < (int)(data.size()*4.0/5.0); i++)
        {
            sum+=data[i];
            sum_n++;
            usedata.push_back(data[i]);
        }



        out_pos=(int)(mapcoeff*(sum/sum_n-mapcoeffinit));
    }while(0);

    ret = SR7IF_CommClose(DEVICE_ID);
    if (ret != 0)
    {
        res=-3;
        printf("SR7IF_CommClose error code %d\n",ret);
    }
    if (NULL!=heightdata) delete heightdata;
    if (NULL!=encoderdata) delete encoderdata;
    return std::make_tuple(res, out_pos);
}



// ---------- 简单滑动平均滤波 ----------
std::vector<double> smooth(const std::vector<double>& data, int window = 5) {
    std::vector<double> out(data.size());
    int half = window / 2;
    for (size_t i = 0; i < data.size(); ++i) {
        int start = std::max<int>(0, i - half);
        int end   = std::min<int>(data.size() - 1, i + half);
        double sum = 0.0;
        for (int j = start; j <= end; ++j) sum += data[j];
        out[i] = sum / (end - start + 1);
    }
    return out;
}

// ---------- 主函数：找最低方形峰（谷） ----------
std::tuple<int, int> find_lowest_step_valley(const std::vector<double>& data, double step_threshold = 0.1) {
    if (data.size() < 3) return std::make_tuple(-1, -1);

    auto smoothed = smooth(data, 5);

    // 一阶差分
    std::vector<double> diff(smoothed.size() - 1);
    for (size_t i = 0; i < diff.size(); ++i)
        diff[i] = smoothed[i + 1] - smoothed[i];

    // 找到下降阶跃点（负跳变）与上升阶跃点（正跳变）
    std::vector<int> falling, rising;
    for (size_t i = 0; i < diff.size(); ++i) {
        if (diff[i] < -step_threshold) falling.push_back(i);
        else if (diff[i] > step_threshold) rising.push_back(i);
    }

    if (falling.empty() || rising.empty()) return std::make_tuple(-1, -1);

    // 遍历所有下降-上升组合，找平均值最低的谷
    double min_mean = 1e9;
    std::tuple<int, int> best_valley = std::make_tuple(-1, -1);

    for (int f : falling) {
        // 找 f 之后的第一个上升点
        auto ri_it = std::find_if(rising.begin(), rising.end(), [&](int r){ return r > f; });
        if (ri_it == rising.end()) continue;
        int r = *ri_it;

        // 计算该段平均值
        double sum = 0.0;
        for (int i = f; i <= r && i < (int)smoothed.size(); ++i)
            sum += smoothed[i];
        double mean_val = sum / (r - f + 1);

        if (mean_val < min_mean) {
            min_mean = mean_val;
            best_valley = std::make_tuple(f, r);
        }
    }

    return best_valley;
}

std::tuple<int, std::vector<double>> GetLinkForErrorCorrection(const std::string &ip,std::vector<int> &data,std::vector<int> &usedata)
{
    data.clear();
    usedata.clear();
    int res=0;
    int ret=0;
    int* heightdata=NULL;
    unsigned int *encoderdata=NULL;
    std::vector<double> out_pos;
    out_pos.clear();
    SR7IF_ETHERNET_CONFIG SREthernetConFig;             //Ethernet communication settings
    //获取IP控件地址4个值
    std::vector<int> _ip=split_ip(ip);
    SREthernetConFig.abyIpAddress[0]=_ip[0];
    SREthernetConFig.abyIpAddress[1]=_ip[1];
    SREthernetConFig.abyIpAddress[2]=_ip[2];
    SREthernetConFig.abyIpAddress[3]=_ip[3];

    const int DEVICE_ID = 0;             //The communication device to communicate with.
    do{
        //连接相机
        int ret = SR7IF_EthernetOpenExt(DEVICE_ID, &SREthernetConFig,2000,CameraOfflineCallBack);
        if (ret != 0)
        {
            res=-1;
            printf("SR7IF_EthernetOpenExt error code %d\n",ret);
            return std::make_tuple(res, out_pos);
        }
    
        int width = SR7IF_ProfileDataWidth(DEVICE_ID,nullptr);
        heightdata = new int[width];
        for(int i = 0; i < width; i ++)
        {
            heightdata[i] = InvalidData;
        }
 
        encoderdata = new unsigned int[width];
        ret = SR7IF_GetSingleProfile(DEVICE_ID,heightdata,encoderdata);
        if (ret != 0)
        {
            res=-2;
            printf("SR7IF_GetSingleProfile error code %d\n",ret);
            break;
        }
        sleep(1);

        std::vector<double> data_mm;
        for (int i = 0; i < width; ++i)
        {
            //std::cout << "heightdata[" << i << "] = " << heightdata[i] << std::endl;
            if ( heightdata[i]!=InvalidData)
            {
                data.push_back(heightdata[i]);

                //物理转换
                data_mm.push_back(heightdata[i]*1.0);
            }
        }

        auto pos = find_lowest_step_valley(data_mm, 0.2);
        //
        for (int i=std::get<0>(pos);i<=std::get<1>(pos);i++)
        {
            usedata.push_back(data[i]);
        }

        //
        out_pos.push_back(0.0);//x1
        out_pos.push_back(0.0);//y1
        out_pos.push_back(0.0);//z1
        out_pos.push_back(0.0);//x2
        out_pos.push_back(0.0);//y2
        out_pos.push_back(0.0);//z2
    }while(0);

    ret = SR7IF_CommClose(DEVICE_ID);
    if (ret != 0)
    {
        res=-3;
        printf("SR7IF_CommClose error code %d\n",ret);
    }
    if (NULL!=heightdata) delete heightdata;
    if (NULL!=encoderdata) delete encoderdata;
    return std::make_tuple(res, out_pos);
}

std::tuple<int, double> GetLinkForHigh(const std::string &ip,std::vector<int> &data,std::vector<int> &usedata)
{
    data.clear();
    usedata.clear();
    int res=0;
    int ret=0;
    int* heightdata=NULL;
    unsigned int *encoderdata=NULL;
    double out_high=0;
    SR7IF_ETHERNET_CONFIG SREthernetConFig;             //Ethernet communication settings
    //获取IP控件地址4个值
    std::vector<int> _ip=split_ip(ip);
    SREthernetConFig.abyIpAddress[0]=_ip[0];
    SREthernetConFig.abyIpAddress[1]=_ip[1];
    SREthernetConFig.abyIpAddress[2]=_ip[2];
    SREthernetConFig.abyIpAddress[3]=_ip[3];

    const int DEVICE_ID = 0;             //The communication device to communicate with.
    do{
        //连接相机
        int ret = SR7IF_EthernetOpenExt(DEVICE_ID, &SREthernetConFig,2000,CameraOfflineCallBack);
        if (ret != 0)
        {
            res=-1;
            printf("SR7IF_EthernetOpenExt error code %d\n",ret);
            return std::make_tuple(res, 0);
        }
    
        int width = SR7IF_ProfileDataWidth(DEVICE_ID,nullptr);
        heightdata = new int[width];
        for(int i = 0; i < width; i ++)
        {
            heightdata[i] = InvalidData;
        }
 
        encoderdata = new unsigned int[width];
        ret = SR7IF_GetSingleProfile(DEVICE_ID,heightdata,encoderdata);
        if (ret != 0)
        {
            res=-2;
            printf("SR7IF_GetSingleProfile error code %d\n",ret);
            break;
        }
        sleep(1);

        std::vector<double> data_mm;
        for (int i = 0; i < width; ++i)
        {
            //std::cout << "heightdata[" << i << "] = " << heightdata[i] << std::endl;
            if ( heightdata[i]!=InvalidData)
            {
                data.push_back(heightdata[i]);

                //物理转换
                data_mm.push_back(heightdata[i]*1.0);
            }
        }

        auto pos = find_lowest_step_valley(data_mm, 0.2);
        //
        double sum=0;
        double sum_n=0;
        int of=(std::get<1>(pos)-std::get<0>(pos))/4;
        for (int i=std::get<0>(pos)+of;i<std::get<1>(pos)-of;i++)
        {
            sum+=data_mm[i];
            sum_n++;
        }
        double out_high1=data_mm[std::get<0>(pos)]-fabs(sum/sum_n);
        double out_high2=data_mm[std::get<1>(pos)]-fabs(sum/sum_n);

        if (out_high1>0 && out_high2>0)
        {
            out_high=(out_high1<out_high2)? out_high1:out_high2;
        }
        else
        {
            out_high=0;
        }

        for (int i=std::get<0>(pos);i<=std::get<1>(pos);i++)
        {
            usedata.push_back(data[i]);
        }


    }while(0);

    ret = SR7IF_CommClose(DEVICE_ID);
    if (ret != 0)
    {
        res=-3;
        printf("SR7IF_CommClose error code %d\n",ret);
    }
    if (NULL!=heightdata) delete heightdata;
    if (NULL!=encoderdata) delete encoderdata;
    return std::make_tuple(res, out_high);
}
