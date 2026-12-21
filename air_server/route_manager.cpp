#include "route_manager.h"

FetchResult RouteManager::requestRoute(uint64_t callSign)
{
    httplib::Client api("https://api.adsbdb.com");
    api.set_read_timeout(30);

    std::string cs = unpackCallsign(callSign);
    auto res = api.Get("/v0/callsign/" + cs);

    if (!res || res->status == 429 || res->status >= 500)
    {
        std::cout << "Route request failed, will retry later\n";
        return FetchResult::Retry;
    }

    RouteInfo info;
    info.fetchedAt = AppClock::now();

    if (res->status != 200)
    {
        std::cout << "Status is wrong: " << res->status << '\n';
        info.status = RouteStatus::NotFound;
        std::unique_lock lk(mtx);
        routes[callSign] = info;
        return FetchResult::Done;
    }

    auto j = nlohmann::json::parse(res->body, nullptr, false);
    const auto* fr = findFlightroute(j);

    std::unique_lock lk(mtx);
    if (!fr)
    {
        std::cout << "Json cannot be parsed properly" << '\n';
        info.status = RouteStatus::NotFound;
        routes[callSign] = info;
        return FetchResult::Done;
    }

    info.origin = parseAirport(*fr, "origin");
    info.dest   = parseAirport(*fr, "destination");
    info.status = (info.dest != 0xFFFF) ? RouteStatus::Found : RouteStatus::NotFound;
    routes[callSign] = info;
    return FetchResult::Done;
}

bool RouteManager::getRoute(uint64_t callSign, RouteInfo& out) const
{
    std::shared_lock lk(mtx);
    auto it = routes.find(callSign);
    if (it == routes.end())
    {
        return false;
    }

    out = it->second;
    return true;
}

bool RouteManager::markPendingIfUnknown(uint64_t callSign)
{
    std::unique_lock lk(mtx);
    return routes.try_emplace(callSign, RouteInfo{}).second;
}

void RouteManager::evictOld(uint64_t now)
{
    constexpr uint64_t FOUND_TTL    = 24ull * 3600 * 1000;
    constexpr uint64_t NOTFOUND_TTL =  6ull * 3600 * 1000;

    std::unique_lock lk(mtx);
    std::erase_if(routes, [&](const auto& kv) {
        const RouteInfo& r = kv.second;
        if (r.status == RouteStatus::Pending) return false;
        uint64_t ttl = r.status == RouteStatus::Found ? FOUND_TTL : NOTFOUND_TTL;
        return now - r.fetchedAt > ttl;
    });
}

bool RouteManager::getAirport(uint16_t id, Airport& out) const
{
    std::shared_lock lk(mtx);
    if (id >= airports.size())
    {
        return false;
    }

    out = airports[id];
    return true;
}

uint16_t RouteManager::parseAirport(const nlohmann::json& fr, const char* key)
{
    auto it = fr.find(key);
    if (it == fr.end() || !it->is_object())
    {
        return 0xFFFF;
    }

    const auto& a = *it;
    if (!a.contains("icao_code") || !a["icao_code"].is_string())
    {
        return 0xFFFF;
    }

    Airport ap{};
    std::string icao = a["icao_code"].get<std::string>();
    std::strncpy(ap.icao, icao.c_str(), sizeof(ap.icao) - 1);

    if (a.contains("iata_code") && a["iata_code"].is_string())
    {
        std::string iata = a["iata_code"].get<std::string>();
        std::strncpy(ap.iata, iata.c_str(), sizeof(ap.iata) - 1);
    }

    if (a.contains("name") && a["name"].is_string())
    {
        ap.name = a["name"].get<std::string>();
    }

    ap.lat = a.value("latitude", 0.0f);
    ap.lon = a.value("longitude", 0.0f);
    return internAirport(ap);
}

uint16_t RouteManager::internAirport(const Airport& a)
{
    auto [it, inserted] = airportByIcao.try_emplace(a.icao, static_cast<uint16_t>(airports.size()));
    if (inserted)
    {
        airports.push_back(a);
    }
    return it->second;
}

std::string RouteManager::serializeAirports() const
{
    std::shared_lock lk(mtx);
    std::string out;

    for (size_t i = 0; i < airports.size(); ++i)
    {
        const Airport& a = airports[i];
        out.append(a.icao, 4);
        out.append(a.iata, 3);

        out.append(reinterpret_cast<const char*>(&a.lat), 4);
        out.append(reinterpret_cast<const char*>(&a.lon), 4);

        uint8_t len = static_cast<uint8_t>(std::min<size_t>(a.name.size(), 255));
        out.push_back(static_cast<char>(len));
        out.append(a.name, 0, len);
    }
    return out;
}