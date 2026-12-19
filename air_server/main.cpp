#define CPPHTTPLIB_OPENSSL_SUPPORT
#include <httplib.h>
#include <nlohmann/json.hpp>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <fstream>

struct PlaneRec { float lon, lat, vel, heading; };
static_assert(sizeof(PlaneRec) == 16);

// Snapshot wymieniany atomowo względem czytelników
static std::mutex g_mtx;
static std::shared_ptr<const std::string> g_cache = std::make_shared<std::string>();

static std::string g_token;
static std::chrono::steady_clock::time_point g_tokenExpires;

std::string getValidToken() {
    std::cout << "GET VALID TOKEN!" << '\n';
    using namespace std::chrono;
    if (!g_token.empty() && steady_clock::now() < g_tokenExpires - seconds(60))
        return g_token;

    std::ifstream in(".env");

    std::string openskyClientId;
    std::string openskyClientSecret;
    std::getline(in, openskyClientId);
    std::getline(in, openskyClientSecret);

    httplib::Client cli("https://auth.opensky-network.org");
    httplib::Params p{
        {"grant_type", "client_credentials"},
        {"client_id", openskyClientId},
        {"client_secret", openskyClientSecret}};
    auto res = cli.Post("/auth/realms/opensky-network/protocol/openid-connect/token", p);
    if (!res || res->status != 200) throw std::runtime_error("token");

    auto j = nlohmann::json::parse(res->body);
    g_token = j["access_token"].get<std::string>();
    g_tokenExpires = steady_clock::now() + seconds(j.value("expires_in", 1800));
    return g_token;
}

void updateCache() {
    static uint32_t batchId = 0;
    try {
        httplib::Client api("https://opensky-network.org");
        api.set_bearer_token_auth(getValidToken());
        api.set_read_timeout(30);
        auto res = api.Get("/api/states/all");
        if (!res || res->status != 200)
        {
            std::cout << "Not found!" << '\n';
            return;
        }

        auto j = nlohmann::json::parse(res->body);
        const auto& states = j["states"];
        size_t n = states.is_array() ? states.size() : 0;
        std::cout << "STATES SIZE: " << states.size() << '\n';

        std::string buf(4 + n * sizeof(PlaneRec), '\0');
        uint32_t id = ++batchId;
        std::memcpy(buf.data(), &id, 4);          // little-endian na x86/ARM

        auto f = [](const nlohmann::json& v) { return v.is_null() ? 0.f : v.get<float>(); };
        char* out = buf.data() + 4;
        for (const auto& s : states) {
            PlaneRec r{f(s[5]), f(s[6]), f(s[9]), f(s[10])};
            std::memcpy(out, &r, sizeof r);
            out += sizeof r;
        }

        auto snap = std::make_shared<const std::string>(std::move(buf));
        std::lock_guard lk(g_mtx);
        g_cache = std::move(snap);
    } catch (const std::exception& e) {
        fprintf(stderr, "[OpenSky Error] %s\n", e.what());
    }
}

int main() {
    std::thread([] {
        for (;;) {
            updateCache();
            std::this_thread::sleep_for(std::chrono::minutes(2));
        }
    }).detach();

    httplib::Server svr;
    svr.set_post_routing_handler([](const auto&, auto& res) {
        res.set_header("Access-Control-Allow-Origin", "*");   // odpowiednik cors()
    });
    svr.Get("/api/planes", [](const httplib::Request&, httplib::Response& res) {
        std::shared_ptr<const std::string> snap;
        { std::lock_guard lk(g_mtx); snap = g_cache; }
        res.set_content(*snap, "application/octet-stream");
    });

    svr.listen("127.0.0.1", 8080);
}