#include "tile_cache.h"
#include "gpu_utils.h"
#include <cstdint>
#include <optional>
#include <string>
#include <algorithm>

// Just inserts the tile into the download queue
void TileCache::request(const TileKey& k, float priority)
{
    auto [it, inserted] = entries_.try_emplace(k.pack());
    Entry& e = it->second;
    if (inserted)
    {
        e.state = State::Queued;
    }
    e.requestedFrame = frame_;
    e.lastUsed = frame_;
    e.priority = priority;
    if (e.state == State::Failed && nowMs() >= e.retryAt)
    {
        e.state = State::Queued;
    }

}

void TileCache::update(double uploadBudgetMs)
{
    startFetches();
    uploadDownloaded(uploadBudgetMs);
}

// This is kinda needed for tile cache to be an independent abstraction
std::optional<uint32_t> TileCache::slotOf(const TileKey& k)
{
    auto it = entries_.find(k.pack());
    if (it == entries_.end() || it->second.state != State::Ready)
    {
        return std::nullopt;
    }
    it->second.lastUsed = frame_;
    return it->second.slot;
}

// It fetches all tiles in a queue and clears unwanted elements from the cache
void TileCache::startFetches()
{
    std::vector<uint32_t> candidates;

    for (auto it = entries_.begin(); it != entries_.end();)
    {
        const Entry& e = it->second;
        const bool requestedNow = (e.requestedFrame == frame_);

        // We drop requests from queue that have not finished but are no longer wanted
        const bool dropQueued = !requestedNow && e.state == State::Queued;

        // We drop loaded files that were not wanted for a long time
        const bool dropStaleBytes = !requestedNow
                                    && e.state == State::Downloaded
                                    && frame_ - e.requestedFrame > STALE_FRAMES;
        if (dropQueued || dropStaleBytes)
        {
            it = entries_.erase(it);
            continue;
        }

        if (e.state == State::Queued)
        {
            candidates.push_back(it->first);
        }
        ++it;
    }

    std::sort(
        candidates.begin(),
        candidates.end(),
        [this](uint32_t a, uint32_t b)
        {
            return entries_.at(a).priority < entries_.at(b).priority;
        }
    );

    for (uint32_t k : candidates)
    {
        if (inFlight_ >= maxInFlight_)
        {
            break;
        }
        startFetch(k);
    }
}

void TileCache::startFetch(uint32_t packed)
{
    entries_.at(packed).state = State::Loading;

    ++inFlight_;
    fetch_(TileKey::unpack(packed),
        [this, packed](bool ok, int status, std::vector<uint8_t> bytes)
        {
            onFetched(packed, ok, status, std::move(bytes));
        }
    );
}

// Handling the results of a fetch which means the resulting states of entries
void TileCache::onFetched(uint32_t packed, bool ok, int status, std::vector<uint8_t> bytes)
{
    --inFlight_;
    auto it = entries_.find(packed);
    if (it == entries_.end())
    {
        return;
    }
    Entry& e = it->second;

    if (ok)
    {
        e.bytes = std::move(bytes);
        e.state = State::Downloaded;
    }
    else if (status == 404 || ++e.retries > MAX_RETRIES)
    {
        e.state = State::Empty;
    }
    else
    {
        // time between each following request increases exponentially 
        e.state = State::Failed;
        e.retryAt = nowMs() + 1000.0 * double(1u << (e.retries - 1));
    }
}

// Puts the downloaded images into the texture array
void TileCache::uploadDownloaded(double budgetMs)
{
    std::vector<uint32_t> ready;
    for (auto& [k, e] : entries_)
    {
        if (e.state == State::Downloaded && e.requestedFrame == frame_)
        {
            ready.push_back(k);
        }
    }

    std::sort(
        ready.begin(),
        ready.end(),
        [this](uint32_t a, uint32_t b)
        {
            return entries_.at(a).priority < entries_.at(b).priority;
        }
    );

    const double t0 = nowMs();
    bool first = true;
    for (uint32_t k : ready)
    {
        // The time budget is to not block all of the frame on uploading textures
        if (!first && nowMs() - t0 > budgetMs)
        {
            break;
        }
        first = false;

        auto slot = acquireSlot();
        if (!slot)
        {
            break;
        }

        Entry& e = entries_.at(k);
        int w=0, h=0, ch=0;
        stbi_uc* px = stbi_load_from_memory(e.bytes.data(), int(e.bytes.size()), &w, &h, &ch, 4);

        if (!px || uint32_t(w) != texSize_ || uint32_t(h) != texSize_)
        {
            const TileKey key = TileKey::unpack(k);
            std::cerr << "[TileCache] bad tile " << key.z << "/" << key.x << "/" << key.y << (px ? " (size " + std::to_string(w) + "x" + std::to_string(h) + ")" : " (decode)") << "\n";
            if (!px)
            {
                std::cerr << "[TileCache] decode failed: " << stbi_failure_reason()
                        << " | bytes=" << e.bytes.size();
                for (size_t i = 0; i < std::min<size_t>(e.bytes.size(), 4); ++i)
                    std::cerr << " " << std::hex << int(e.bytes[i]) << std::dec;
                std::cerr << "\n";
            }
            if (px) stbi_image_free(px);
            e.state = State::Empty;
            e.bytes = {};
            freeSlots_.push_back(*slot);
            continue;
        }
        std::cerr << "Inserting tile: " << TileKey::unpack(k).z << '\n';
        gpuUtils::writeTextureLayer(device_, texture_, *slot, px, uint32_t(w), uint32_t(h));
        stbi_image_free(px);

        e.slot = *slot;
        e.state = State::Ready;
        e.bytes = {};
    }
}

// This chooses the layer of the texture array. 
// Either from the free slots or by throwing out unused layers.
std::optional<uint32_t> TileCache::acquireSlot()
{
    if (!freeSlots_.empty())
    {
        uint32_t s = freeSlots_.back();
        freeSlots_.pop_back();
        return s;
    }

    auto victim = entries_.end();
    for (auto it = entries_.begin(); it != entries_.end(); ++it)
    {
        const Entry& e = it->second;
        if (e.state != State::Ready || e.lastUsed >= frame_)
        {
            continue;
        }

        if (victim == entries_.end() || e.lastUsed < victim->second.lastUsed)
        {
            victim = it;
        }
    }

    if (victim == entries_.end())
    {
        return std::nullopt;
    }

    uint32_t s = victim->second.slot;
    entries_.erase(victim);
    return s;
}