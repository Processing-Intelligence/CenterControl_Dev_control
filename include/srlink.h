/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

/**
 * @file
 * @brief Legacy SR7 line-scan link wrapper (profilometry measurement).
 */

#pragma once
#include <tuple>
#include <vector>
std::tuple<int, int> GetLink(const std::string &ip,double mapcoeff,double mapcoeffinit,std::vector<int> &data,std::vector<int> &usedata);
std::tuple<int, std::vector<double>> GetLinkForErrorCorrection(const std::string &ip,std::vector<int> &data,std::vector<int> &usedata);
std::tuple<int, double> GetLinkForHigh(const std::string &ip,std::vector<int> &data,std::vector<int> &usedata);
