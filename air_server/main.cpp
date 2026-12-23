#define CPPHTTPLIB_OPENSSL_SUPPORT
#include <httplib.h>
#include <nlohmann/json.hpp>
#include "route_manager.h"
#include "data_receiver.h"
#include <string>
#include <thread>
#include "route_db.h"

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

    svr.listen("127.0.0.1", 8080);
}