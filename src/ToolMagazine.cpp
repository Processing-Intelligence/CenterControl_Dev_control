/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

#include "ToolMagazine.h"
namespace Tool{

    int ToolMagazine::InitToolMagazine(std::string file)
    {
        filename=file;
        // 打开配置文件
        std::ifstream dataFile(file);
        if (!dataFile.is_open()) {
            std::cerr << "JSON Open failure" << std::endl;
            return -1;
        }

        // 解析JSON
        try {
            dataFile >> data;
            dataFile.close();
        } catch (const nlohmann::json::parse_error& e) {
            std::cerr << "JSON解析失败: " << e.what() << std::endl;
            dataFile.close();
            return -2;
        }
        grind_tools=data["Tool"]["grind"].get<std::vector<int>>();
        cut_tools=data["Tool"]["cut"].get<std::vector<int>>();
        return 0;
    }
    uint16_t ToolMagazine::GetGrindToolPos()
    {
        uint16_t pos=0;
        for (size_t i=0;i<grind_tools.size();i++)
        {
            if (0!=grind_tools[i])
            {
                pos=i+1;
                grind_tools[i]=0;
                break;
            }
        }
        data["Tool"]["grind"]=grind_tools;
        if (0!=save_data())
        {
            pos=0;
        }
        if (0==pos)
        {
            return 0;
        }
        return pos+grind_tools.size();
    }
    uint16_t ToolMagazine::GetCutToolPos()
    {
        uint16_t pos=0;
        std::vector<int> tmp=data["Tool"]["cut"].get<std::vector<int>>();
        for (size_t i=0;i<tmp.size();i++)
        {
            if (0!=tmp[i])
            {
                pos=i+1;
                tmp[i]=0;
                break;
            }
        }
        data["Tool"]["cut"]=tmp;
        if (0!=save_data())
        {
            pos=0;
        }
        return pos;
    }

    uint16_t ToolMagazine::GetToolPos(uint16_t type)
    {
        if (1==type)
        {
            return GetCutToolPos();
        }
        else
        {
            return GetGrindToolPos();
        }
    }

    void ToolMagazine::ReplenishGrindTool(uint16_t pos)
    {
        std::vector<int> tmp=data["Tool"]["grind"].get<std::vector<int>>();
        if (pos>tmp.size())
        {
            return;
        }
        if (0==pos)
        {
            for (size_t i=0;i<tmp.size();i++)
            {
                tmp[i]=1;
            }
        }
        else
        {
            tmp[pos-1]=1;
        }
        data["Tool"]["grind"]=tmp;
        save_data();
    }

    void ToolMagazine::ReplenishCutTool(uint16_t pos)
    {
        std::vector<int> tmp=data["Tool"]["cut"].get<std::vector<int>>();
        if (pos>tmp.size())
        {
            return;
        }
        if (0==pos)
        {
            for (size_t i=0;i<tmp.size();i++)
            {
                tmp[i]=1;
            }
        }
        else
        {
            tmp[pos-1]=1;
        }
        data["Tool"]["cut"]=tmp;
        save_data();
    }

    void ToolMagazine::ClearGrindTool(uint16_t pos)
    {
        std::vector<int> tmp=data["Tool"]["grind"].get<std::vector<int>>();
        if (pos>tmp.size())
        {
            return;
        }
        if (0==pos)
        {
            for (size_t i=0;i<tmp.size();i++)
            {
                tmp[i]=0;
            }
        }
        else
        {
            tmp[pos-1]=0;
        }
        data["Tool"]["grind"]=tmp;
        save_data();
    }

    void ToolMagazine::ClearCutTool(uint16_t pos)
    {
        std::vector<int> tmp=data["Tool"]["cut"].get<std::vector<int>>();
        if (pos>tmp.size())
        {
            return;
        }
        if (0==pos)
        {
            for (size_t i=0;i<tmp.size();i++)
            {
                tmp[i]=0;
            }
        }
        else
        {
            tmp[pos-1]=0;
        }
        data["Tool"]["cut"]=tmp;
        save_data();
    }

    void ToolMagazine::ReplenishTool(uint16_t pos)
    {
        if (0==pos)
        {
            ReplenishCutTool(pos);
            ReplenishGrindTool(pos);
        }else if (pos<=30)
        {
            ReplenishCutTool(pos);
        }else if (pos<=60)
        {
            ReplenishGrindTool(pos-30);

        }
    }

    void ToolMagazine::ClearTool(uint16_t pos)
    {
        if (0==pos)
        {
            ClearCutTool(pos);
            ClearGrindTool(pos);
        }else if (pos<=30)
        {
            ClearCutTool(pos);
        }else if (pos<=60)
        {
            ClearGrindTool(pos-30);

        }
    }

    int ToolMagazine::save_data()
    {
        try {
            // 保存JSON到文件（美化输出）
            std::ofstream outputFile(filename);
            if (outputFile.is_open()) {
                outputFile << data.dump(); // 缩进2个空格
                outputFile.close();
            } else {
                std::cerr << "无法打开文件 data.json" << std::endl;
                return -1;
            }

        } catch (const std::exception& e) {
            std::cerr << "JSON处理错误：" << e.what() << std::endl;
            return -2;
        }
        return 0;
    }

}