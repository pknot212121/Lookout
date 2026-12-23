#include "data_receiver.h"
#include "air_structs.h"
#include <cstdlib>
#include <string>

std::string DataReceiver::getValidToken()
{
    std::cout << "GET VALID TOKEN!" << '\n';
    if (!token.empty() && std::chrono::steady_clock::now() < tokenExpires - std::chrono::seconds(60))
    {
        return token;
    }

    std::ifstream in(".env");

    std::string openskyClientId;
    std::string openskyClientSecret;
    std::getline(in, openskyClientId);
    std::getline(in, openskyClientSecret);

    httplib::Client cli("https://auth.opensky-network.org");
    httplib::Params p {
        {"grant_type", "client_credentials"},
        {"client_id", openskyClientId},
        {"client_secret", openskyClientSecret}};

    auto res = cli.Post("/auth/realms/opensky-network/protocol/openid-connect/token", p);
    if (!res || res->status != 200)
    {
        std::cerr << "Token not found!!!" << '\n';
        return {};
    }

    auto j = nlohmann::json::parse(res->body);
    token = j["access_token"].get<std::string>();
    tokenExpires = std::chrono::steady_clock::now() + std::chrono::seconds(j.value("expires_in", 1800));
    return token;
}

std::string DataReceiver::serializeAirports() const
{
    std::string out;

    for (size_t i = 0; i < db.airports().size(); ++i)
    {
        const Airport& a = db.airports()[i];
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

constexpr float EPS = 0.00001f;

void DataReceiver::updateCache()
{
    httplib::Client api("https://opensky-network.org");
    api.set_bearer_token_auth(getValidToken());
    api.set_read_timeout(30);

    auto res = api.Get("/api/states/all");
    if (!res || res->status != 200)
    {
        std::cout << "Plane data not found!" << '\n';
        return;
    }

    auto j = nlohmann::json::parse(res->body);
    const auto& states = j["states"];
    size_t n = states.is_array() ? states.size() : 0;
    std::cout << "PLANES IN API SIZE: " << states.size() << '\n';

    for (const auto& s : states)
    {
        uint32_t icao = static_cast<uint32_t>(std::stoul(s[0].get<std::string>(), nullptr, 16));

        // Filtering out faulty data
        if (s[5].is_null() || s[6].is_null() || s[9].is_null() || s[10].is_null())
        {
            continue;
        }

        std::string callsignFromJson = s[1].is_null() ? "" : s[1].get<std::string>();

        uint64_t callSign = packCallsign(callsignFromJson);

        float lon = s[5].get<float>();
        float lat = s[6].get<float>();

        float velocity = s[9].get<float>();
        float heading = s[10].get<float>();

        bool onGround = s[8].is_null() ? false : s[8].get<bool>();
        float altitude = s[7].is_null() ? 0.0f : s[7].get<float>();
        float verticalRate = s[11].is_null() ? 0.0f : s[11].get<float>();


        meas.addMeas({
            lon,
            lat,
            velocity,
            heading,
            altitude,
            verticalRate,
            onGround,
            callSign,
            icao});
    }

    // The final buffer is made out of two parts
    std::string buf = meas.makeBuffer(++batchId, db) + serializeAirports();

    auto snap = std::make_shared<const std::string>(std::move(buf));
    std::lock_guard lk(mtx);
    cache = std::move(snap);
}