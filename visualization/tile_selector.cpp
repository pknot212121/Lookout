#include "tile_selector.h"
#include "lookout_define.h"
#include <cstdint>
#include <cstdio>

bool TileSelector::shouldSplit(const TileNode& n, const FrameContext& ctx, double R, double threshold) const
{
    double r = 2.0 * R * glm::sin(n.b.angularRadius / 2.0);
    double dist = glm::length(ctx.camPos - R * n.b.centerDir) - r;
    double pixels = n.worldSize * ctx.K / std::max(dist, 1e-3);
    // Split condition - size in pixels must be greater than size in texels
    return pixels > TEX_SIZE * threshold;
}

void TileSelector::select(glm::dvec3 camPos, const glm::mat4x4& M, uint32_t winHeight, TileCache& cache, std::vector<TileInstanceAttributes>& out)
{
    // MAX_NODES it gives it an upper bound of about 1,6 MB
    // In casual usage it won't be reached
    if (nodes_.size() > MAX_NODES)
    {
        nodes_.clear();
    }

    FrameContext ctx {winHeight, M, camPos};
    ctx_ = &ctx; cache_ = &cache; out_ = &out;
    out.clear();
    const uint32_t n = 1u << MIN_ZOOM;
    for (uint32_t f = 0; f < FACE_COUNT; f++)
    {
        for (uint32_t y = 0; y < n; y++)
        {
            for (uint32_t x = 0; x < n; x++)
            {
                visit(TileKey(f,MIN_ZOOM, x, y));
            }
        }
    }
}

void TileSelector::visit(const TileKey& key)
{
    TileNode& n = getNode(key);
    if (isCulled(n))
    {
        return;
    }

    // Different thresholds for dividing and merging to avoid
    // constant switching on some levels
    const double threshold = n.split ? MERGE_THRESHOLD : DIVIDE_THRESHOLD;
    n.split = key.z < MAX_ZOOM && shouldSplit(n, *ctx_, PLANET_RADIUS, threshold);
 
    if (n.split)
    {
        const TileKey kids[4] = {
            {key.face, key.z + 1, 2 * key.x, 2 * key.y},
            {key.face, key.z + 1, 2 * key.x + 1, 2 * key.y},
            {key.face, key.z + 1, 2 * key.x, 2 * key.y + 1},
            {key.face, key.z + 1, 2 * key.x + 1, 2 * key.y + 1},
        };

        bool allReady = true;
        for (const auto& c : kids)
        {
            TileNode cn = getNode(c);

            // It is cheaper to check for the second time than
            // to overwhelm server with requests  
            if (isCulled(cn))
            {
                continue;
            }

            cache_->request(c, priority(cn));

            if (!cache_->slotOf(c))
            {
                allReady = false;
            }
        }

        if (allReady)
        {
            for (const auto& c : kids)
            {
                visit(c);
            }
            return;
        }
    }

    // This happens either if this file is a leaf of the quadtree or its kids failed to load
    cache_->request(key, priority(n));
    if (auto slot = cache_->slotOf(key))
    {
        if (out_->size() >= MAX_TILES)
        {
            std::cout << "TOO MUCH TILES!" << std::endl;
            return;
        }
        out_->push_back({static_cast<uint32_t>(key.face), static_cast<uint32_t>(key.z), static_cast<uint32_t>(key.x), static_cast<uint32_t>(key.y), *slot});
    }
}

TileNode& TileSelector::getNode(const TileKey& key)
{
    auto it = nodes_.find(key.pack());
    if (it == nodes_.end())
    {
        it = nodes_.emplace(key.pack(), TileNode(key, PLANET_RADIUS)).first;
    }
    return it->second;
}

bool TileSelector::isCulled(const TileNode& n) const
{
    return isBelowHorizon(n.b, ctx_->camPos, PLANET_RADIUS)
        || ctx_->f.outside(n.b, PLANET_RADIUS);
}

float TileSelector::priority(const TileNode& n) const
{
    double d = glm::length(ctx_->camPos);
    double angle = std::acos(std::clamp(glm::dot(n.b.centerDir, ctx_->camPos / d), -1.0, 1.0));
    return n.k.z * 10 + angle;
}