#pragma once
#include <cstdint>
#include <cstring>
#include <iostream>
#include <unordered_map>
#include <chrono>
#include <cstdint>
#include <glm/glm.hpp>
#include "air_structs.h"
#include "glm/trigonometric.hpp"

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

constexpr float REAL_EARTH_RADIUS_METERS = 6'371'000.0f;
constexpr uint64_t TEN_HOURS = 1000 * 60 * 60 * 10;

class Measurements
{
    public:

    void addMeas(IncomingData inc)
    {
        cache[inc.icao] = MeasData{
            inc.lon, inc.lat, inc.vel, inc.heading, AppClock::now()
        };
    }

    std::string makeBuffer(uint32_t id)
    {
        std::cout << "CACHE SIZE: " << cache.size() << '\n';
        std::string buf(4 + cache.size() * sizeof(IncomingData), '\0');
        std::memcpy(buf.data(), &id, 4);
        char* out = buf.data() + 4;
        uint64_t t1 = AppClock::now();

        auto removed = std::erase_if(cache, [&](const auto& kv){
            return t1 - kv.second.t0 > TEN_HOURS;
        });

        for (const auto &[key, val] : cache)
        {
            OutputData od = extrapolate(val, t1);
            std::memcpy(out, &od, sizeof(od));
            out += sizeof(od);
        }
        return buf;
    }

    private:

    OutputData extrapolate(MeasData meas, uint64_t t1)
    {
        uint64_t dt = t1 > meas.t0 ? t1 - meas.t0 : 0;

        float latRad = glm::radians(meas.lat);
        float lonRad = glm::radians(meas.lon);
        float headingRad = glm::radians(meas.heading);

        float d = meas.vel * (dt / 1000.0);
        float q = d / REAL_EARTH_RADIUS_METERS;

        float lat2Rad = glm::asin(sin(latRad) * cos(q) + cos(latRad) * sin(q) * cos(headingRad));
        float y = std::sin(headingRad) * std::sin(q) * std::cos(latRad);
        float x = std::cos(q) - std::sin(latRad) * std::sin(lat2Rad);
        float lon2Rad = lonRad + glm::atan(y, x);

        // Everything should be in degrees just like from openSky
        return {
            glm::degrees(lon2Rad),
            glm::degrees(lat2Rad),
            meas.vel,
            meas.heading
        };
    }

    std::unordered_map<uint32_t, MeasData> cache;
};