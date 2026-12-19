#include "converter.h"
#include "defines.h"
#include "helpers.hpp"
#include "timer.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

static std::set<uint64_t> getRequests(std::vector<glm::dvec2>& mp, int zs)
{
    //Timer t("get requests");
    std::set<uint64_t> req;
    uint64_t lastKey = UINT64_MAX;
    for (const auto& m : mp) 
    {
        if (m.x > 2.0)
        {
            continue;
        }
        Loc loc = locate(zs, m);

        for (int j = 0; j < 2; j++)
        {
            for (int i = 0; i < 2; i++)
            {
                int tx = wrapX(loc.x0+i, loc.W) / SIZE;
                int ty = clampY(loc.y0+j, loc.W) / SIZE;
                uint64_t key = static_cast<uint64_t>(tx) << 32 | ty;
                if (key != lastKey)
                {
                    req.emplace(key);
                    lastKey = key;
                }
            }
        }
    }
    return req;
}


std::vector<glm::dvec2> Converter::getMercatorPixels()
{
    //Timer t("getPixels");
    std::vector<glm::dvec2> mp(SIZE*SIZE);
    double n = static_cast<double>(1 << z);

    std::array<glm::dvec2, N*N> grid;
    std::array<bool, N*N> polar;
    for (int gy = 0; gy < N; gy++)
    {
        for (int gx = 0; gx < N; gx++)
        {
            double u = (tx + (gx * STEP + 0.5) / double(SIZE)) / n;
            double v = (ty + (gy * STEP + 0.5) / double(SIZE)) / n;
            glm::dvec3 p = cubeToSphere(facePoint(face, u, v));
            glm::dvec2 ll = pointToLonLat(p);
            glm::dvec2 m = lonLatToMercator(ll.x, ll.y);
            grid[gy * N + gx] = m;
            polar[gy * N + gx] = std::abs(p.y) > SIN_POLAR;
        }
    }

    for (int py = 0; py < SIZE; py++)
    {
        for (int px = 0; px < SIZE; px++)
        {
            int gx = px / STEP, gy = py / STEP;
            double ax = double(px % STEP) / double(STEP);
            double ay = double(py % STEP) / double(STEP);
            
            glm::dvec2 a = grid[gy * N + gx];
            glm::dvec2 b = grid[gy * N + gx + 1];
            glm::dvec2 c = grid[(gy+1) * N + gx];
            glm::dvec2 d = grid[(gy+1) * N + gx + 1];

            glm::dvec2 m;

            /*
            We must skip interpolation if near the poles
            Because there is no good way to compare the grid points
            */
            if (polar[gy * N + gx] ||
                polar[gy * N + gx + 1] ||
                polar[(gy+1) * N + gx] ||
                polar[(gy+1) * N + gx + 1]
            )
            {
                double u = (tx + (px + 0.5) / double(SIZE)) / n;
                double v = (ty + (py + 0.5) / double(SIZE)) / n;
                glm::dvec3 p = cubeToSphere(facePoint(face, u, v));
                
                // No data here, annotate it with large value
                if (std::abs(p.y) > SIN_MERCATOR_MAX)
                {
                    mp[py*SIZE + px] = {21.0, 37.0};
                    continue; 
                }
                glm::dvec2 ll = pointToLonLat(p);
                m = lonLatToMercator(ll.x, ll.y);
            }
            else
            {
                // we can just take wrapped uv if on the end
                b.x = unwrap(b.x, a.x);
                c.x = unwrap(c.x, a.x);
                d.x = unwrap(d.x, a.x);

                m = glm::mix(
                    glm::mix(a, b, ax),
                    glm::mix(c, d, ax),
                    ay
                );
            }
            m.x -= std::floor(m.x);

            mp[py*SIZE + px] = m;
        }
    }
    return mp;
}

int Converter::getMaxZs()
{
    //Timer t("maxZ");
    double n = static_cast<double>(1 << z);
    std::vector<int> pts = {0, SIZE/2, SIZE-2};

    auto dirAt = [&](int px, int py){
        double u = (tx + (px + 0.5) / double(SIZE)) / n;
        double v = (ty + (py + 0.5) / double(SIZE)) / n;
        return cubeToSphere(facePoint(face, u, v));
    };
    int maxZs = 0;

    for (auto& py : pts)
    {
        for (auto& px : pts)
        {
            glm::dvec3 d0 = dirAt(px, py);
            double sOut = glm::sqrt(
                glm::distance(d0, dirAt(px+1, py)) *
                glm::distance(d0, dirAt(px, py+1))
            );
            double lat = pointToLonLat(d0).y;
            int zs = round(std::log2(2*PI*std::cos(lat) / (SIZE*sOut)));
            maxZs = std::max(zs, maxZs);
        }
    }
    return std::clamp(maxZs, MIN_ZOOM, MAX_ZOOM);
}

void Converter::requestTiles(TileReader &reader, std::vector<glm::dvec2>& mp, int zs)
{
    //Timer t("request tiles");
    std::set<uint64_t> req = std::move(getRequests(mp, zs));
    for (uint64_t r : req)
    {
        std::vector<uint8_t> tileMerc;
        reader.read(zs, (r >> 32), (r & 0xFFFFFFFF), tileMerc);
        std::vector<uint8_t> rgb;

        int w, h;
        decode(tjd, tileMerc.data(), tileMerc.size(), rgb, w, h);

        tiles.emplace(r, std::move(rgb));
    }
}

const uint8_t* Converter::tileAt(int tx, int ty, TileCache& cache) const
{
    uint64_t key = makeKey(tx, ty);
    if (key == cache.key) return cache.ptr;
    auto it = tiles.find(key);
    if (it == tiles.end())
    {
        return nullptr;
    }
    cache.key = key;
    cache.ptr = it->second.data();
    return cache.ptr;
}

bool Converter::sampleFast(const Loc& loc, TileCache& cache, uint8_t* out) const
{
    int tx = loc.x0 >> 8;
    int ty = loc.y0 >> 8;
    const uint8_t *lastPtr = tileAt(tx, ty, cache);
    
    if (lastPtr == nullptr)
    {
        return false;
    }

    double w00 = (1 - loc.ax) * (1 - loc.ay);
    double w10 = loc.ax * (1 - loc.ay);
    double w01 = (1 - loc.ax) * loc.ay;
    double w11 = loc.ax * loc.ay;
    const uint8_t* p = lastPtr + ((loc.y0 & 255) * SIZE + (loc.x0 & 255)) * 3;
    int ax = static_cast<int>(loc.ax*256.0);
    int ay = static_cast<int>(loc.ay*256.0);
    
    for (int c=0; c<3; c++)
    {
        int up = p[c]*(256-ax) + p[c+3]*ax;
        int down = p[c+SIZE*3]*(256-ax) + p[c+SIZE*3+3]*ax;
        out[c] = (up*(256-ay) + down*ay + 32768) >> 16;
    }

    return true;
}

bool Converter::sampleSlow(const Loc& loc, TileCache& cache, uint8_t* out) const
{
    double r=0, g=0, b=0;
    double cov = 0;
    bool found = false;

    for (int j = 0; j<2; j++)
    {
        for (int i = 0; i < 2; i++)
        {
            double wy = j ? loc.ay : 1.0 - loc.ay;
            double w = wy * (i ? loc.ax : 1.0 - loc.ax);
            
            int gy = clampY(loc.y0+j, loc.W);
            int gx = wrapX(loc.x0+i, loc.W);

            int tx = gx / SIZE;
            int ty = gy / SIZE;

            const uint8_t* lastPtr = tileAt(tx, ty, cache);
            if (lastPtr == nullptr)
            {
                continue;
            }

            found = true;
            int offset = ((gy % SIZE) * SIZE + (gx % SIZE)) * 3;
            r += w * lastPtr[offset];
            g += w * lastPtr[offset+1];
            b += w * lastPtr[offset+2];
            cov += w;
        }
    }

    if (!found)
    {
        std::copy(FILL_COLOR, FILL_COLOR+3, out);
        return false;
    }
    out[0] = round(r/cov);
    out[1] = round(g/cov);
    out[2] = round(b/cov);
    return true;
}

void Converter::sampleBilinear(int zs, const glm::dvec2& m, uint8_t* out, TileCache& cache)
{
    if (m.x > 2.0)
    {
        std::copy(FILL_COLOR, FILL_COLOR+3, out);
        return;
    }

    Loc loc = locate(zs, m);

    bool fast = loc.x0 >= 0 && loc.y0 >= 0 &&
                loc.x0 + 1 < loc.W && loc.y0 + 1 < loc.W &&
                (loc.x0 & (SIZE-1)) != SIZE-1 &&
                (loc.y0 & (SIZE-1)) != SIZE-1;
    bool fastFound = false;

    if (fast)
    {
        if (sampleFast(loc, cache, out))
        {
            return;
        }
    }
    if (sampleSlow(loc, cache, out))
    {
        return;
    }
    std::copy(FILL_COLOR, FILL_COLOR+3, out);
}