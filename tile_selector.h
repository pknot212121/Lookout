#include <cstdint>
#include <unordered_map>
#include <utility>
#include <vector>
#include "glm/exponential.hpp"
#include "glm/fwd.hpp"
#include "lookout_define.h"
#include "lookout_struct.h"
#include "tile_cache.h"
#include "tile_math.hpp"

// This struct only exists to store the state of the frustrum planes
// It all could have been a function but this is slightly faster
struct Frustrum
{
    std::array<glm::dvec4, 6> planes;

    Frustrum() = default;

    explicit Frustrum(const glm::mat4& M)
    {
        auto row = [M](uint8_t i) { return glm::dvec4(M[0][i], M[1][i], M[2][i], M[3][i]); };
        planes = { 
            row(3) + row(0), row(3) - row(0),
            row(3) + row(1), row(3) - row(1),
            row(2), row(3) - row(2)
        };

        for (auto& p : planes)
        {
            p /= glm::length(glm::dvec3(p));
        }
    }

    bool outside(const TileBounds& b, double R) const
    {
        glm::dvec3 c = R * b.centerDir;
        double r = 2.0 * R * glm::sin(b.angularRadius / 2.0);

        for (const auto& p : planes)
        {
            if (glm::dot(glm::dvec3(p), c) + p.w < -r)
            {
                return true;
            }
        }
        return false;
    }
};

struct FrameContext
{
    glm::dvec3 camPos;
    Frustrum f;
    double K;

    FrameContext() = default;

    FrameContext(uint32_t winHeight, const glm::mat4x4& M, glm::dvec3 cameraPos)
    {
        Frustrum f {M};
        double K = winHeight / (2.0 * glm::tan(FOV / 2.0));
        this->camPos = cameraPos; this->f = f; this->K = K;
    }
};

struct TileNode
{
    TileKey k;
    TileBounds b;
    double worldSize;

    TileNode() = default;

    TileNode(TileKey k, double R)
    {
        TileBounds b = computeBounds(k.z, k.x, k.y);
        double worldSize = 2 * PI * R * glm::sqrt(1 - b.centerDir.y*b.centerDir.y) / static_cast<double>(1 << k.z);
        this->k = k; this->b = b; this->worldSize = worldSize;
    }
};

static bool shouldSplit(const TileNode& n, const FrameContext& ctx, double R)
{
    double r = 2.0 * R * glm::sin(n.b.angularRadius / 2.0);
    double dist = glm::length(ctx.camPos - R * n.b.centerDir) - r;
    double pixels = n.worldSize * ctx.K / std::max(dist, 1e-3);
    return pixels > TEX_SIZE * DIVIDE_THRESHOLD;
}

class TileSelector
{
    public:

    void select(glm::dvec3 camPos, const glm::mat4x4& M, uint32_t winHeight, TileCache& cache, std::vector<TileInstanceAttributes>& out)
    {
        FrameContext ctx {winHeight, M, camPos};
        ctx_ = &ctx; cache_ = &cache; out_ = &out;
        out.clear();
        const uint32_t n = 1u << MIN_ZOOM;
        for (uint32_t y = 0; y < n; y++)
        {
            for (uint32_t x = 0; x < n; x++)
            {
                visit(TileKey(MIN_ZOOM, x, y));
            }
        }
        // std::cout << "roots:";
        // for (uint32_t y = 0; y < n; y++)
        //     for (uint32_t x = 0; x < n; x++)
        //         std::cout << " " << cache.stateOf(TileKey(MIN_ZOOM, x, y));
        // std::cout << " | ready=" << out.size() << " free=" << cache.freeSlotsCount() << "\n";
    }

    private:

    void visit(const TileKey& key)
    {
        const TileNode& n = getNode(key);
        if (isCulled(n))
        {
            return;
        }

        if (key.z < MAX_ZOOM && shouldSplit(n, *ctx_, PLANET_RADIUS))
        {
            const TileKey kids[4] = {
                {key.z + 1, 2 * key.x, 2 * key.y},
                {key.z + 1, 2 * key.x + 1, 2 * key.y},
                {key.z + 1, 2 * key.x, 2 * key.y + 1},
                {key.z + 1, 2 * key.x + 1, 2 * key.y + 1},
            };

            bool allReady = true;
            for (const auto& c : kids)
            {
                TileNode cn = getNode(c);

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

        cache_->request(key, priority(n));
        if (auto slot = cache_->slotOf(key))
        {
            if (out_->size() >= MAX_TILES)
            {
                std::cout << "TOO MUCH TILES!" << std::endl;
                return;
            }
            out_->push_back({key.z, key.x, key.y, *slot});
        }
    }

    const TileNode& getNode(const TileKey& key)
    {
        auto it = nodes_.find(key.pack());
        if (it == nodes_.end())
        {
            it = nodes_.emplace(key.pack(), TileNode(key, PLANET_RADIUS)).first;
        }
        return it->second;
    }

    bool isCulled(const TileNode& n) const
    {
        return isBelowHorizon(n.b, ctx_->camPos, PLANET_RADIUS)
            || ctx_->f.outside(n.b, PLANET_RADIUS);
    }

    float priority(const TileNode& n) const
    {
        double d = glm::length(ctx_->camPos);
        double angle = std::acos(std::clamp(glm::dot(n.b.centerDir, ctx_->camPos / d), -1.0, 1.0));
        return n.k.z * 10 + angle;
    }

    const FrameContext* ctx_ = nullptr;
    TileCache* cache_ = nullptr;
    std::vector<TileInstanceAttributes>* out_ = nullptr;
    std::unordered_map<uint32_t, TileNode> nodes_;
};