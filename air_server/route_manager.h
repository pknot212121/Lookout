#pragma once
#include "air_structs.h"
#include <httplib.h>
#include <nlohmann/json.hpp>
#include <cstdint>
#include <shared_mutex>
#include <string>
#include <unordered_map>
#include <vector>
#include <cstring>

enum class RouteStatus : uint8_t { Pending, Found, NotFound };

struct RouteInfo
{
    uint16_t origin = 0xFFFF;
    uint16_t dest   = 0xFFFF;
    RouteStatus status = RouteStatus::Pending;
    uint64_t fetchedAt = 0;
};

struct Airport {
    char icao[5]{};
    char iata[4]{};
    float lat = 0, lon = 0;
    std::string name;
};

inline uint64_t packCallsign(std::string_view cs)
{
    while (!cs.empty() && cs.back() == ' ')
    {
        cs.remove_suffix(1);
    }

    if (cs.empty() || cs.size() > 8)
    {
        return 0;
    }

    uint64_t packed = 0;
    for (unsigned char c : cs)
    {
        packed = (packed << 8) | c;
    }
        
    return packed;
}

inline std::string unpackCallsign(uint64_t packed)
{
    std::string out;
    for (int shift = 56; shift >= 0; shift -= 8)
    {
        char c = static_cast<char>((packed >> shift) & 0xFF);
        if (c != '\0')
        {
            out.push_back(c);
        }
    }
    return out;
}

inline const nlohmann::json* findFlightroute(const nlohmann::json& j)
{
    if (j.is_discarded() || !j.is_object()) return nullptr;
    auto r = j.find("response");
    if (r == j.end() || !r->is_object()) return nullptr;
    auto f = r->find("flightroute");
    if (f == r->end() || !f->is_object()) return nullptr;
    return &*f;
}

enum class FetchResult { Done, Retry };

class RouteManager
{
    public:

        FetchResult requestRoute(uint64_t callSign);

        bool getRoute(uint64_t callSign, RouteInfo& out) const;

        bool markPendingIfUnknown(uint64_t callSign);

        bool getAirport(uint16_t id, Airport& out) const;

        uint32_t airportCount() const
        {
            std::shared_lock lk(mtx);
            return airports.size();
        }

        uint32_t routeCount() const
        {
            std::shared_lock lk(mtx);
            return routes.size();
        }

        std::string serializeAirports(uint16_t from) const;

    private:

        uint16_t parseAirport(const nlohmann::json& fr, const char* key);

        uint16_t internAirport(const Airport& a);

        std::vector<Airport> airports;
        std::unordered_map<std::string, uint16_t> airportByIcao;
        std::unordered_map<uint64_t, RouteInfo> routes;
        mutable std::shared_mutex mtx;
};