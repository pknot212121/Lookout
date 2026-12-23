#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <mutex>
#include <unordered_map>
#include <chrono>
#include <cstdint>
#include <glm/glm.hpp>
#include <vector>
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

constexpr size_t HISTORY_LENGTH = 10;
struct MeasHistory
{
    glm::vec2 ms[HISTORY_LENGTH] = {
        {MAXFLOAT, MAXFLOAT},
        {MAXFLOAT, MAXFLOAT},
        {MAXFLOAT, MAXFLOAT},
        {MAXFLOAT, MAXFLOAT},
        {MAXFLOAT, MAXFLOAT},
        {MAXFLOAT, MAXFLOAT},
        {MAXFLOAT, MAXFLOAT},
        {MAXFLOAT, MAXFLOAT},
        {MAXFLOAT, MAXFLOAT},
        {MAXFLOAT, MAXFLOAT},
    };
    uint32_t size;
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
        cache[inc.icao] = m;

        MeasHistory& h = history[inc.icao];
        if (h.size == HISTORY_LENGTH)
        {
            std::memmove(h.ms, h.ms + 1, (HISTORY_LENGTH - 1) * sizeof(glm::vec2));
            h.size--;
        }
        h.ms[h.size++] = {inc.lon, inc.lat};
    }

    static std::optional<uint64_t> timeToDestMs(const MeasData& m, const Airport& dest)
    {
        float km = RouteDb::distKm(m.lat, m.lon, dest.lat, dest.lon);
        if (km > 500.0f) return std::nullopt;
        return static_cast<uint64_t>(km * 1000.0f / m.vel * 1000.0f);
    }

    bool isExpired(const MeasData& m, uint64_t now, const RouteDb& db) const
    {
        uint64_t age = now - m.t0;
        if (age > maxAgeMs(classify(m))) return true;

        uint16_t origin, dest;
        if (!db.find(m.callsign, m.lat, m.lon, m.heading, origin, dest)) return false;

        auto eta = timeToDestMs(m, db.airports()[dest]);
        return eta && age > *eta + 5 * 60 * 1000;
    }

    std::string makeBuffer(uint32_t id, const RouteDb& db)
    {
        uint64_t t1 = AppClock::now();
        std::erase_if(cache, [&](const auto& kv) { return isExpired(kv.second, t1, db); });
        
        {
            std::lock_guard lk(historyMtx);
            std::erase_if(history, [&](const auto& kv)
            {
                return cache.find(kv.first) == cache.end();
            });
        }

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
        uint32_t routeCount = 0;
        for (const auto& [icao, m] : cache)
        {
            uint16_t origin = 0xFFFF, dest = 0xFFFF;
            std::optional<uint64_t> eta;
            if (db.find(m.callsign, m.lat, m.lon, m.heading, origin, dest))
            {
                routeCount++;
                eta = timeToDestMs(m, db.airports()[dest]);
            }

            OutputData od = extrapolate(m, t1, eta);
            od.origin = origin;
            od.dest = dest;
            od.icao = icao;
            od.callSign = m.callsign;
            std::memcpy(out, &od, sizeof(od));
            out += sizeof(od);
        }
        std::cout << "ROUTE COUNT: " << routeCount << '\n';
        return buf;
    }

    std::string makeHistoryBuffer(uint32_t icao) const
    {
        std::lock_guard lk(historyMtx);
        auto it = history.find(icao);
        if (it == history.end()) return {};

        const MeasHistory& h = it->second;
        return std::string(reinterpret_cast<const char*>(h.ms), h.size * sizeof(glm::vec2));
    }

    private:

    State classify(const MeasData& m) const
    {
        if (m.onGround || m.alt < 100.0f)
        {
            return State::Ground;
        }

        if (m.alt < 3000.0f && m.vrate < -1.0f)
        {
            return State::Descending;
        }

        return State::Cruise;
    }

    uint64_t maxAgeMs(State s) const
    {
        switch (s) {
            case State::Ground:
                return 60'000;
            case State::Descending:
                return 5 * 60'000;
            default:
                return 12ull * 3'600'000;
        }
    }

    OutputData extrapolate(MeasData meas, uint64_t t1, std::optional<uint64_t> eta)
    {
        uint64_t dt = t1 > meas.t0 ? t1 - meas.t0 : 0;
        if (eta) dt = std::min(dt, *eta);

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

    mutable std::mutex historyMtx;
    std::unordered_map<uint32_t, MeasData> cache;
    std::unordered_map<uint32_t, MeasHistory> history; 
};