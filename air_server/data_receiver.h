#pragma once
#include <cstdint>
#include <httplib.h>
#include <nlohmann/json.hpp>
#include <chrono>
#include <string>
#include <string_view>
#include "air_structs.h"
#include "measurements.h"
#include "route_db.h"

inline bool looksLikeFlightNumber(std::string_view s)
{
    while (!s.empty() && s.back() == ' ')
    {
        s.remove_suffix(1);
    }

    if (s.size() < 4 || s.size() > 8)
    {
        return false;
    }

    for (int i = 0; i < 3; i++)
    {
        if (s[i] < 'A' || s[i] > 'Z')
        {
            return false;
        }
    }

    return s[3] >= '0' && s[3] <= '9';
}

class DataReceiver
{
    public:

    std::string getValidToken();

    void updateCache();
    void requestDestinations();
    std::string serializeAirports() const;

    std::shared_ptr<const std::string> getSnapshot()
    {
        std::lock_guard lk(mtx);
        return cache;
    }

    std::shared_ptr<const std::string> getHistory(uint32_t icao)
    {
        std::string buf = meas.makeHistoryBuffer(icao);
        auto snap = std::make_shared<const std::string>(std::move(buf));
        return snap;
    }

    private:

    mutable std::mutex mtx;
    std::shared_ptr<const std::string> cache = std::make_shared<std::string>();
    std::shared_ptr<const std::string> histCache = std::make_shared<std::string>();
    Measurements meas;

    std::string token;
    std::chrono::steady_clock::time_point tokenExpires;
    uint32_t batchId = 0;

    RouteDb db = RouteDb::fromDirectory("standing-data-main");
};