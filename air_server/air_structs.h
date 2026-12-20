#pragma once
#include <cstdint>

struct MeasData
{
    float lon, lat, vel, heading;
    uint64_t t0;
};

struct IncomingData
{
    float lon, lat, vel, heading;
    uint32_t icao;
};

struct OutputData
{
    float lon, lat, vel, heading;
};