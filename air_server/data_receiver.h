#pragma once
#include <httplib.h>
#include <nlohmann/json.hpp>
#include <chrono>
#include <string>
#include "measurements.h"

class DataReceiver
{
    public:

    std::string getValidToken();

    void updateCache();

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
};