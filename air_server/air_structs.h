#pragma once
#include <cstdint>

struct MeasData
{
    float lon, lat, vel, heading;
    float alt;
    float vrate;
    bool onGround;
    uint64_t t0;
};

struct IncomingData
{
    float lon, lat, vel, heading;
    float alt;
    float vrate;
    bool onGround;
    uint32_t icao;
};

struct OutputData
{
    float lon, lat, vel, heading;
};