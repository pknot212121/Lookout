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
#include "route_db.h"

constexpr float REAL_EARTH_RADIUS_METERS = 6'371'000.0f;
constexpr uint64_t TEN_HOURS = 1000 * 60 * 60 * 10;

// This is used for pruning measurements of airplanes that have landed
enum class State {
    Cruise,
    Descending,
    Ground,
};

class Measurements
{
    public:

    void addMeas(IncomingData inc)
    {
        MeasData m = {
            inc.lon,
            inc.lat,
            inc.vel,
            inc.heading,
            inc.alt,
            inc.vrate,
            inc.onGround,
            inc.callsign,
            AppClock::now()
        };

        if (classify(m) != State::Ground)
        {
            cache[inc.icao] = m;
        }
    }

    std::string makeBuffer(uint32_t id, const RouteDb& db)
    {
        uint64_t t1 = AppClock::now();
        std::erase_if(cache, [&](const auto& kv){ return t1 - kv.second.t0 > maxAgeMs(classify(kv.second)); });

        constexpr size_t HDR = 4 + 4 + 4;
        std::string buf(HDR + cache.size() * sizeof(OutputData), '\0');
        uint32_t airportCount = db.airports().size();
        std::cout << "AIRPORT COUNT: " << airportCount << '\n';
        uint32_t airplaneCount = cache.size();
        std::cout << "AIRPLANE COUNT: " << airplaneCount << '\n';

        // Encoding header
        std::memcpy(buf.data(), &id, 4);
        std::memcpy(buf.data() + 4, &airportCount, 4);
        std::memcpy(buf.data() + 8, &airplaneCount, 4);

        // Encoding airplane data
        char* out = buf.data() + HDR;
        for (const auto& [icao, m] : cache)
        {
            OutputData od = extrapolate(m, t1);
            RouteInfo ri;
            od.origin = od.dest = 0xFFFF;
            db.find(m.callsign, od.lat, od.lon, od.heading, od.origin, od.dest);
            od.icao = icao;
            od.callSign = m.callsign;
            std::memcpy(out, &od, sizeof(od));
            out += sizeof(od);
        }
        return buf;
    }

    private:

    State classify(const MeasData& m)
    {
        if (m.onGround || m.alt < 100.0f || m.vel < 50.0)
        {
            return State::Ground;
        }

        if ((m.alt < 3000.0f || m.vel < 100.0f) && m.vrate < -1.0f)
        {
            return State::Descending;
        }

        return State::Cruise;
    }

    uint64_t maxAgeMs(State s)
    {
        switch (s) {
            case State::Ground:
                return 60'000;
            case State::Descending:
                return 5 * 60'000;
            default:
                return 12ull * 3'600'600;
        }
    }

    OutputData extrapolate(MeasData meas, uint64_t t1)
    {
        uint64_t dt = t1 > meas.t0 ? t1 - meas.t0 : 0;

        float latRad = glm::radians(meas.lat);
        float lonRad = glm::radians(meas.lon);
        float headingRad = glm::radians(meas.heading);

        float d = meas.vel * (dt / 1000.0);
        float q = d / REAL_EARTH_RADIUS_METERS;

        // Simple extrapolation over the stable direction
        float lat2Rad = glm::asin(sin(latRad) * cos(q) + cos(latRad) * sin(q) * cos(headingRad));
        float y = std::sin(headingRad) * std::sin(q) * std::cos(latRad);
        float x = std::cos(q) - std::sin(latRad) * std::sin(lat2Rad);
        float lon2Rad = lonRad + glm::atan(y, x);

        // Everything should be in degrees just like from openSky
        return {
            glm::degrees(lon2Rad),
            glm::degrees(lat2Rad),
            meas.vel,
            meas.heading,
            meas.alt
        };
    }

    std::unordered_map<uint32_t, MeasData> cache;
};