#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <ratio>
#include <unordered_map>
#include <chrono>
#include <vector>
#include "webgpu/webgpu_cpp.h"
#include <stb_image.h>

// A way of hashing coordinates of a tile onto a one uint64_t
//  |  16 bits - face  |   16 bits - z   |    16 bits x    |    16 bits  y   |
struct TileKey
{
    uint64_t face = 0, z = 0, x = 0, y = 0;
    
    TileKey() = default;
    TileKey(uint64_t face, uint64_t z, uint64_t x, uint64_t y): face(face), z(z), x(x), y(y) {}

    static constexpr uint32_t COORD_BITS = 16;
    static constexpr uint64_t COORD_MASK = (1u << COORD_BITS) - 1;

    uint64_t pack() const { return (face << (3 * COORD_BITS) | z << (2 * COORD_BITS)) | (x << COORD_BITS) | y; }

    static TileKey unpack(uint64_t p)
    {
        return {p >> (3 * COORD_BITS),p >> (2 * COORD_BITS) & COORD_MASK, (p >> COORD_BITS) & COORD_MASK, p & COORD_MASK };
    }
};


/*
This is an LRU cache for tiles handled by unordered_map. Each entry functions as a state machine.

The basic pipeline looks like this:
Queued -> Loading -> Downloaded -> Ready

*/
class TileCache
{
    public:

    using FetchResult = std::function<void(bool ok, int status, std::vector<uint8_t> bytes)>;
    using FetchFn = std::function<void(const TileKey&, FetchResult)>;

    enum class State
    {
        Queued,
        Loading,
        Downloaded,
        Ready,
        Empty,
        Failed
    };

    TileCache() = default;

    TileCache(
        // Device object is small enough to be passed by value
        // It is only basic device data
        wgpu::Device device,
        wgpu::Texture texture,
        uint32_t slotCount,
        uint32_t texSize,
        FetchFn fetch,
        uint32_t maxInFlight = 8
    ) :
    device_(std::move(device)),
    texture_(std::move(texture)),
    texSize_(texSize),
    fetch_(std::move(fetch)),
    maxInFlight_(maxInFlight)
    {
        freeSlots_.reserve(slotCount);
        for (uint32_t i = slotCount; i > 0; i--)
        {
            freeSlots_.push_back(i-1);
        }
    }

    int stateOf(const TileKey& k) const
    {
        auto it = entries_.find(k.pack());
        return it == entries_.end() ? -1 : int(it->second.state);
    }

    void beginFrame() {++frame_;}
    void request(const TileKey& k, float priority);
    void update(double uploadBudgetMs = 2.0);
    std::optional<uint32_t> slotOf(const TileKey& k);
    uint32_t inFlight() const {return inFlight_;}
    size_t freeSlotsCount() const {return freeSlots_.size();}

    private:

    struct Entry
    {
        State state = State::Queued;
        uint32_t slot = UINT32_MAX;
        uint64_t lastUsed = 0;
        uint64_t requestedFrame = 0;
        float priority = 0.0f;
        uint32_t retries = 0;
        double retryAt = 0.0;
        std::vector<uint8_t> bytes;
    };

    static constexpr uint32_t MAX_RETRIES = 3;
    static constexpr uint32_t STALE_FRAMES = 120;

    static double nowMs()
    {
        return std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now().time_since_epoch()
        ).count();
    }

    void startFetches();
    void startFetch(uint64_t packed);
    void onFetched(uint64_t packed, bool ok, int status, std::vector<uint8_t> bytes);
    void uploadDownloaded(double budgetMs);
    std::optional<uint32_t> acquireSlot();

    wgpu::Device device_;
    wgpu::Texture texture_;
    uint32_t texSize_;
    FetchFn fetch_;
    uint32_t maxInFlight_;

    std::unordered_map<uint64_t, Entry> entries_;
    std::vector<uint32_t> freeSlots_;
    uint32_t inFlight_ = 0;
    uint64_t frame_ = 0;
};