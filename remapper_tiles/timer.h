#pragma once
#include <string_view>
#include <chrono>
#include <iostream>
#include "defines.h"

struct Timer
{
    std::string_view name;
    std::chrono::high_resolution_clock::time_point start;

    Timer(std::string_view name) : name(name), start(std::chrono::high_resolution_clock::now()) {}
    ~Timer()
    {
        auto end = std::chrono::high_resolution_clock::now();
        auto duration = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
        if (PRINT_TIMERS)
        {
            std::cout << "[Timer] " << name << ": " << duration << " πs" << std::endl; 
        }
    }
};