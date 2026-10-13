/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

/**
 * @file
 * @brief Tool magazine controller: tool slot position query, replenish, clear, save.
 */

#pragma once
#include <iostream>
#include <fstream>
#include <string>
#include <nlohmann/json.hpp>
#include <vector>
#include <sstream>
#include <stdint.h>

namespace Tool{

class ToolMagazine {
public:
    ToolMagazine(){};
    ~ToolMagazine(){};
    int InitToolMagazine(std::string file="./config/tool.json");
    uint16_t GetGrindToolPos();
    uint16_t GetCutToolPos();
    uint16_t GetToolPos(uint16_t type);
    std::vector<int> GetGrindTools() { return grind_tools; }
    std::vector<int> GetCutTools() { return cut_tools; }
    void ReplenishGrindTool(uint16_t pos=0);
    void ReplenishCutTool(uint16_t pos=0);
    void ClearGrindTool(uint16_t pos=0);
    void ClearCutTool(uint16_t pos=0);
    void ReplenishTool(uint16_t pos=0);
    void ClearTool(uint16_t pos=0);
    nlohmann::ordered_json data;
    std::string filename;

private:
    int save_data();
    std::vector<int> grind_tools;
    std::vector<int> cut_tools;
};

}
