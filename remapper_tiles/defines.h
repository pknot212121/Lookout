#pragma once
#include <cstdint>

constexpr double PI = 3.141592;
constexpr int SIZE = 256;
constexpr int STEP = 16;
constexpr int N = SIZE / STEP + 1;
constexpr double SIN_POLAR = 0.984807753;
constexpr double SIN_MERCATOR_MAX = 0.996272076;
constexpr double MERCATOR_MAX_LAT = 85.0511 * PI / 180.0;
constexpr double FILL_COLOR[3] = {230, 230, 230};
constexpr int MIN_ZOOM = 0;
constexpr int MAX_ZOOM = 10;
constexpr uint8_t OCEAN_CODE[16] = 
{
    0xFF, 0xD8, 0xFF, 0xE0, 
    0x00,0x10, 0x4A, 0x46,
    0x49, 0x46, 0x00, 0x01,
    0x01, 0x00, 0x00, 0x01
};

constexpr int OCEAN_IMG_SIZE = 927;
constexpr int OCEAN_COLOR[3] = {12, 28, 43};
constexpr bool PRINT_TIMERS = false;