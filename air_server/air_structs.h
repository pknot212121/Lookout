#pragma once
#include <chrono>
#include <cstdint>

struct MeasData
{
    float lon, lat, vel, heading;
    float alt;
    float vrate;
    bool onGround;
    uint64_t callsign;
    uint64_t t0;
};

struct IncomingData
{
    float lon, lat, vel, heading;
    float alt;
    float vrate;
    bool onGround;
    uint64_t callsign;
    uint32_t icao;
};

struct OutputData
{
    float lon, lat, vel, heading, alt;
    uint16_t origin;
    uint16_t dest;
    uint32_t icao;
    uint32_t padding[1];
    uint64_t callSign;
};

class AppClock {
public:
    AppClock() = delete;

    static uint64_t now() {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - start_).count();
    }

private:
    inline static const std::chrono::steady_clock::time_point start_ =
        std::chrono::steady_clock::now();
};