#pragma once
#include <condition_variable>
#include <deque>
#include <thread>
#include "route_manager.h"

class RouteWorker
{
    public:
        explicit RouteWorker(RouteManager& rm) : rm(rm), th([this](std::stop_token st){ run(st); }) {}
        ~RouteWorker() { th.request_stop(); cv.notify_all(); }

        void push(uint64_t cs)
        {
            {
                std::lock_guard lk(m);
                if (q.size() >= MAX_QUEUE)
                {
                    return;
                }
                q.push_back(cs);
            }
            cv.notify_one();
        }

    private:
        static constexpr size_t MAX_QUEUE = 50'000;

        // Interval is 170 ms which equals ~ 6 requests per second to not pass a 512 per minute limit
        static constexpr auto INTERVAL = std::chrono::milliseconds(170);

        void run(std::stop_token st)
        {
            auto backoff = std::chrono::seconds(0);
            auto next = std::chrono::steady_clock::now();

            while (!st.stop_requested())
            {
                uint64_t cs;
                {
                    std::unique_lock lk(m);
                    if (!cv.wait(lk, st, [&]{ return !q.empty(); }))
                    {
                        return;
                    }
                    cs = q.front();
                    q.pop_front();
                }

                std::this_thread::sleep_until(next);
                next = std::chrono::steady_clock::now() + INTERVAL;

                if (rm.requestRoute(cs) == FetchResult::Retry)
                {
                    backoff = std::min(backoff * 2 + std::chrono::seconds(1), std::chrono::seconds(60));
                    std::this_thread::sleep_for(backoff);
                    std::lock_guard lk(m);
                    q.push_back(cs);
                }
                else backoff = std::chrono::seconds(0);
            }
        }

        RouteManager& rm;
        std::mutex m;
        std::condition_variable_any cv;
        std::deque<uint64_t> q;

        // separate thread for running requests
        std::jthread th;
};