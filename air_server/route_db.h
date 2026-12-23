#pragma once
#include <charconv>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>
#include <unordered_map>
#include <vector>
#include "route_manager.h"

inline std::vector<std::string> splitCsv(const std::string& line)
{
    std::vector<std::string> out(1);
    bool quoted = false;
    for (size_t i = 0; i < line.size(); ++i)
    {
        char c = line[i];
        if (c == '"')
        {
            if (quoted && i + 1 < line.size() && line[i + 1] == '"') { out.back() += '"'; ++i; }
            else quoted = !quoted;
        }
        else if (c == ',' && !quoted) out.emplace_back();
        else if (c != '\r') out.back() += c;
    }
    return out;
}

template <class Fn>
void forEachCsvRow(const std::filesystem::path& dir, Fn fn)
{
    for (const auto& e : std::filesystem::recursive_directory_iterator(dir))
    {
        if (!e.is_regular_file() || e.path().extension() != ".csv") continue;
        std::ifstream in(e.path());
        std::string line;
        std::getline(in, line);
        while (std::getline(in, line))
            fn(splitCsv(line));
    }
}

class RouteDb
{

public:

    static RouteDb fromDirectory(const std::filesystem::path& root)
    {
        RouteDb db;
        db.load(root / "airports", root / "routes");
        return db;
    }

    bool find(uint64_t key, float lat, float lon, float track,
              uint16_t& origin, uint16_t& dest) const
    {
        auto it = routes_.find(key);
        if (it == routes_.end()) return false;

        float best = 1e9f;
        for (uint16_t i = 0; i + 1 < it->second.count; ++i)
        {
            uint16_t ia = stops_[it->second.first + i];
            uint16_t ib = stops_[it->second.first + i + 1];
            const Airport& a = airports_[ia];
            const Airport& b = airports_[ib];

            float detour = distKm(a.lat, a.lon, lat, lon) + distKm(lat, lon, b.lat, b.lon)
                         - distKm(a.lat, a.lon, b.lat, b.lon);
            if (detour > MAX_DETOUR_KM) continue;

            float diff = std::abs(std::remainder(bearingDeg(lat, lon, b.lat, b.lon) - track, 360.0f));
            float score = detour + (diff > 90.0f ? 500.0f : 0.0f);
            if (score < best) { best = score; origin = ia; dest = ib; }
        }
        return best < 1e9f;
    }

    const std::vector<Airport>& airports() const { return airports_; }
    size_t routeCount() const { return routes_.size(); }

private:
    struct Route { uint32_t first; uint16_t count; };
    static constexpr float MAX_DETOUR_KM = 300.0f;
    static constexpr float DEG = 3.14159265f / 180.0f;

    void load(const std::filesystem::path& airportsDir, const std::filesystem::path& routesDir)
    {
        std::vector<Airport> all;
        std::unordered_map<std::string, size_t> byCode;

        forEachCsvRow(airportsDir, [&](const auto& f) {
            if (f.size() < 9) return;
            Airport a{};
            f[2].copy(a.icao, 4);
            f[3].copy(a.iata, 3);
            a.name = f[1];
            if (!parseFloat(f[6], a.lat) || !parseFloat(f[7], a.lon)) return;
            byCode[f[0]] = all.size();
            if (!f[2].empty()) byCode[f[2]] = all.size();
            all.push_back(std::move(a));
        });

        std::unordered_map<size_t, uint16_t> used;

        forEachCsvRow(routesDir, [&](const auto& f) {
            if (f.size() < 5) return;
            uint64_t key = packCallsign(f[0]);
            if (key == 0) return;

            std::vector<size_t> stops;
            const std::string& codes = f[4];
            for (size_t start = 0; start <= codes.size();)
            {
                size_t end = codes.find('-', start);
                if (end == std::string::npos) end = codes.size();
                auto it = byCode.find(codes.substr(start, end - start));
                if (it == byCode.end()) return;   // nieznany kod: pomiń całą trasę
                stops.push_back(it->second);
                start = end + 1;
            }
            if (stops.size() < 2) return;

            Route r{static_cast<uint32_t>(stops_.size()), static_cast<uint16_t>(stops.size())};
            for (size_t s : stops)
            {
                auto [it, inserted] = used.try_emplace(s, static_cast<uint16_t>(airports_.size()));
                if (inserted) airports_.push_back(all[s]);
                stops_.push_back(it->second);
            }
            routes_[key] = r;
        });
    }

    static bool parseFloat(const std::string& s, float& v)
    {
        return std::from_chars(s.data(), s.data() + s.size(), v).ec == std::errc{};
    }

    static float distKm(float lat1, float lon1, float lat2, float lon2)
    {
        float a = std::pow(std::sin((lat2 - lat1) * DEG / 2), 2.0f)
                + std::cos(lat1 * DEG) * std::cos(lat2 * DEG)
                * std::pow(std::sin((lon2 - lon1) * DEG / 2), 2.0f);
        return 2 * 6371.0f * std::asin(std::sqrt(std::fmin(a, 1.0f)));
    }

    static float bearingDeg(float lat1, float lon1, float lat2, float lon2)
    {
        float dLon = (lon2 - lon1) * DEG;
        float y = std::sin(dLon) * std::cos(lat2 * DEG);
        float x = std::cos(lat1 * DEG) * std::sin(lat2 * DEG)
                - std::sin(lat1 * DEG) * std::cos(lat2 * DEG) * std::cos(dLon);
        return std::atan2(y, x) / DEG;
    }

    std::vector<Airport> airports_;
    std::vector<uint16_t> stops_;
    std::unordered_map<uint64_t, Route> routes_;
};