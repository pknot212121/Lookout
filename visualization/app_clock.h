#include <chrono>
#include <cstdint>

class AppClock {
public:
    AppClock() = delete;

    static uint32_t now() {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - start_).count();
    }


private:
    inline static const std::chrono::steady_clock::time_point start_ =
        std::chrono::steady_clock::now();
};