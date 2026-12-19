#pragma once
#include <cstddef>
#include <cstdint>
#include <set>
#include <turbojpeg.h>
#include <vector>
#include "timer.h"
#include "defines.h"
#include <glm/glm.hpp>


static bool decode(tjhandle tj, const uint8_t* data, size_t size, std::vector<uint8_t>& rgb, int& w, int& h)
{
    //Timer t("decode");

    // Image type: JPEG
    if (size > 3 && data[0] == 0xFF && data[1] == 0xD8)
    {
        int subsamp, colorspace;
        if (tjDecompressHeader3(tj, data, size, &w, &h, &subsamp, &colorspace) == -1)
        {
            std::cerr << "Header decompression failed: " << tjGetErrorStr2(tj) << '\n';
            return false;
        }

        rgb.resize(size_t(w) * h * 3);
        return 1 + tjDecompress2(tj, data, size, rgb.data(), w, 0, h, TJPF_RGB, 0);
    }
    //std::cerr << "Other decompression error: " << tjGetErrorStr2(tj) << '\n';
    return false;
}

static bool encode(tjhandle tj, const uint8_t* rgb, int w, int h, std::vector<uint8_t>& jpeg)
{
    //Timer t("encode");

    jpeg.resize(tjBufSize(w, h, TJSAMP_420));
    unsigned char* dst = jpeg.data();
    unsigned long size = jpeg.size();

    int rc = tjCompress2(tj, rgb, w, 0, h, TJPF_RGB, &dst, &size, TJSAMP_420, 90, TJFLAG_NOREALLOC | TJFLAG_ACCURATEDCT);
    if (rc == -1)
    {
        std::cerr << "encoding failed: " << tjGetErrorStr2(tj) << '\n';
        return false;
    }
    jpeg.resize(size);
    return true;
}


static glm::dvec2 lonLatToMercator(double lon, double lat)
{
    return {(lon + PI) / (2*PI), 0.5 - glm::log(glm::tan(PI/4.0 + lat/2.0)) / (2*PI)};
}


static glm::dvec3 facePoint(int face, double u, double v)
{
    double s = 2*u - 1;
    double t = 2*v - 1;
    switch (face) {
        case 0: return {s, 1, -t};
        case 1: return {-s, -1, -t};
        case 2: return {1, -t, s};
        case 3: return {-1, -t, -s};
        case 4: return {-t, s, 1};
        case 5: return {-t, -s, -1};
    }
    std::cerr << "Wrong face index: " << face << "\n";
    return {};
}

static glm::dvec3 cubeToSphere(glm::dvec3 p)
{
    double x2 = p.x*p.x;
    double y2 = p.y*p.y;
    double z2 = p.z*p.z;
    return {
        p.x * glm::sqrt(1 - y2*0.5 - z2*0.5 + (y2*z2)/3.0),
        p.y * glm::sqrt(1 - z2*0.5 - x2*0.5 + (z2*x2)/3.0),
        p.z * glm::sqrt(1 - x2*0.5 - y2*0.5 + (x2*y2)/3.0)
    };
}

static glm::dvec2 pointToLonLat(glm::dvec3 p)
{
    return {
        atan2(p.z, p.x),
        std::clamp(asin(p.y), -MERCATOR_MAX_LAT, MERCATOR_MAX_LAT)
    };
}

static void sampleNearest(const std::vector<uint8_t>& src, glm::dvec2 m, uint8_t* out)
{
    int x = std::clamp(int(m.x * SIZE), 0, SIZE - 1);
    int y = std::clamp(int(m.y * SIZE), 0, SIZE - 1);
    const uint8_t* p = &src[(size_t(y) * SIZE + x) * 3];
    std::copy(p, p+3, out);
}

static double unwrap(double x, double ref)
{
    if (x - ref > 0.5)
    {
        return x - 1.0;
    }
    else if (x - ref < -0.5)
    {
        return x + 1.0;
    }
    return x;
}

static int wrapX(int x, int w)
{
    return (x % w + w) % w;
}

static int clampY(int y, int h)
{
    return std::clamp(y, 0, h-1);
}