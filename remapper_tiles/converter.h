#pragma once
#include "glm/fwd.hpp"
#include "tile_reader.h"
#include <cstdint>
#include <glm/glm.hpp>
#include <turbojpeg.h>
#include <unordered_map>
#include <vector>
#include <fstream>
#include "defines.h"
#include "timer.h"
#include "helpers.hpp"

struct Loc { int W, x0, y0; double ax, ay;};

static Loc locate(int zs, glm::dvec2 m)
{
    int W = SIZE * (1 << zs);
    double fx = m.x * W - 0.5;
    double fy = m.y * W - 0.5;
    int x0 = floor(fx);
    int y0 = floor(fy);
    return {W, x0, y0, fx-x0, fy-y0};
}

struct TileCache
{
    uint64_t key = UINT64_MAX;
    const uint8_t* ptr = nullptr;
};

static uint64_t makeKey(int tx, int ty)
{
    return uint64_t(tx) << 32 | uint32_t(ty);
}

class Converter
{
    public:
    Converter()
    {
        tjd = tjInitDecompress();
        tjc = tjInitCompress();
        rgb.resize(SIZE*SIZE*3);
    }

    ~Converter()
    {
        tjDestroy(tjd);
        tjDestroy(tjc);
    }

    /*
    The whole thing about this function is that it avoids remapping every pixel
    By only remapping the corners of a 4x4 grid and using bilinear
    interpolation on the rest
    */
    std::vector<glm::dvec2> getMercatorPixels();

    int getMaxZs();

    void requestTiles(TileReader &reader, std::vector<glm::dvec2>& mp, int zs);

    void sampleBilinear(int zs, const glm::dvec2& m, uint8_t* out, TileCache& cache);

    const uint8_t* tileAt(int tx, int ty, TileCache& cache) const;

    bool sampleFast(const Loc& loc, TileCache& cache, uint8_t* out) const;

    bool sampleSlow(const Loc& loc, TileCache& cache, uint8_t* out) const;

    void render(TileReader &reader, int face, int z, int tx, int ty)
    {
        //Timer t1("render");
        tiles.clear();
        this->face = face; this->z = z;
        this->tx = tx; this->ty = ty;
        std::vector<glm::dvec2> mp = std::move(getMercatorPixels());
        int zs = getMaxZs();

        requestTiles(reader, mp, zs);

        uint8_t* out = rgb.data();
        TileCache cache;
        {
            //Timer t2("bilinear");
            for (const glm::dvec2& m : mp)
            {
                sampleBilinear(zs, m, out, cache);
                out += 3;
            }
        }
    }

    std::vector<uint8_t> write()
    {
        std::vector<uint8_t> encoded;
        encode(tjc, rgb.data(), SIZE, SIZE, encoded);
        //std::cout << encoded.size() << '\n';
        return encoded;
    }

    private:
    std::unordered_map<uint64_t, std::vector<uint8_t>> tiles;
    int face, z, tx, ty;
    tjhandle tjd, tjc;
    std::vector<uint8_t> rgb;
};