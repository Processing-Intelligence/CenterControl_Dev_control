/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

/**
 * @file
 * @brief Image processing helpers for localization / inspection.
 */

#pragma once
#include <tuple>
#include <string>
std::tuple<int, int> GetImage(const std::string &ip,int port, double mapcoeff,double mapcoeffinit,int search_count);

