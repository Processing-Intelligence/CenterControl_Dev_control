/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

/**
 * @file
 * @brief Legacy Flexiv RDK robot wrapper (grind/cut termination signals).
 */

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

uint8_t GetGrindTerminationSignal(const std::vector<double> PzRef,double gtc,std::atomic<int> &stop_state);

std::vector<double> GetGrindReferenceTrajectory(std::atomic<int> &stop_state);

uint8_t GetCutTerminationSignal(double ctc,std::atomic<int> &stop_state);

std::vector<double> GetCutReferenceTrajectory(std::atomic<int> &stop_state);

std::tuple<int, double> GetGridWear();

std::tuple<int, double> GetCutWear();

int TestModbus();

void CloseModbus();