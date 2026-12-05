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
#include <iostream>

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

// All the things that can be computed once a frame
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
    bool split = false;

    TileNode() = default;

    TileNode(TileKey k, double R)
    {
        TileBounds b = computeBounds(k.z, k.x, k.y);
        double worldSize = 2 * PI * R * glm::sqrt(1 - b.centerDir.y*b.centerDir.y) / static_cast<double>(1 << k.z);
        this->k = k; this->b = b; this->worldSize = worldSize;
    }
};

/*
This class manages new requests to the tile cache

And it also stores tile borders so they only need to be computed 
with an upper bound of MAX_NODES

Starting from the tiles of MIN_ZOOM the visit function is called recursively
to four of its children - working like a quadtree. It is pruned by culling.
*/
class TileSelector
{
    public:

    void select(glm::dvec3 camPos, const glm::mat4x4& M, uint32_t winHeight, TileCache& cache, std::vector<TileInstanceAttributes>& out);

    private:

    void visit(const TileKey& key);
    TileNode& getNode(const TileKey& key);
    bool isCulled(const TileNode& n) const;
    float priority(const TileNode& n) const;
    bool shouldSplit(const TileNode& n, const FrameContext& ctx, double R, double threshold) const;

    const FrameContext* ctx_ = nullptr;
    TileCache* cache_ = nullptr;
    std::vector<TileInstanceAttributes>* out_ = nullptr;
    std::unordered_map<uint32_t, TileNode> nodes_;
};