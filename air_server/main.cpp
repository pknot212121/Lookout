#include <cstdint>
#define CPPHTTPLIB_OPENSSL_SUPPORT
#include <httplib.h>
#include <nlohmann/json.hpp>
#include "data_receiver.h"
#include <string>
#include <thread>

int main() {

    DataReceiver receiver;
    std::thread([&receiver] {
        for (;;) {
            receiver.updateCache();
            std::this_thread::sleep_for(std::chrono::minutes(2));
        }
    }).detach();

    httplib::Server svr;
    svr.set_post_routing_handler([](const auto&, auto& res) {
        res.set_header("Access-Control-Allow-Origin", "*");
    });
    svr.Get("/api/planes", [&](const httplib::Request&, httplib::Response& res) {
        auto snap = receiver.getSnapshot();
        res.set_content(*snap, "application/octet-stream");
    });
    svr.Get("/api/history/:icao", [&](const httplib::Request& req, httplib::Response& res) {
        const std::string& s = req.path_params.at("icao");

        uint32_t icao = 0;
        auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), icao, 10);
        if (ec != std::errc{} || ptr != s.data() + s.size() || icao > 0xFFFFFF)
        {
            res.status = 400;
            return;
        }
        std::cout << "ICAO: " << icao << '\n';
        auto snap = receiver.getHistory(icao);
        if (!snap)
        {
            res.status = 404;
            return;
        }
        res.set_content(*snap, "application/octet-stream");
    });

    svr.listen("127.0.0.1", 8080);
}