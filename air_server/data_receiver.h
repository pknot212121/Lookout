#pragma once
#include <httplib.h>
#include <nlohmann/json.hpp>
#include <chrono>
#include <string>
#include "air_structs.h"
#include "measurements.h"
#include "route_manager.h"
#include "route_worker.h"

class DataReceiver
{
    public:

    std::string getValidToken();

    void updateCache();
    void requestDestinations();

    std::shared_ptr<const std::string> getSnapshot()
    {
        std::lock_guard lk(mtx);
        return cache;
    }

    private:

    mutable std::mutex mtx;
    std::shared_ptr<const std::string> cache = std::make_shared<std::string>();
    Measurements meas;

    std::string token;
    std::chrono::steady_clock::time_point tokenExpires;
    uint32_t batchId = 0;

    RouteManager routes;
    RouteWorker  worker{routes};
};