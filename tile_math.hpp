#pragma once
#include <glm/glm.hpp>
#include "lookout_struct.h"
#include "lookout_define.h"

static glm::dvec3 mercatorToDir(float u, float v)
{
    double lon = (u - 0.5) * 2.0 * PI;
    double lat = glm::atan(glm::sinh(PI * (1 - 2*v)));

    glm::dvec3 p = {
        glm::cos(lat)*glm::cos(lon),
        glm::sin(lat),
        glm::cos(lat)*glm::sin(lon)
    };
    return p;
}

static TileBounds computeBounds(uint32_t z, uint32_t x, uint32_t y)
{
    double n = (1u << z);
    auto dir = [&](double fx, double fy) {
        return mercatorToDir((x+fx)/n, (y+fy)/n);
    };

    TileBounds b;
    b.centerDir = glm::normalize(dir(0.5,0.5));
    
    const double s[] = {0.0, 0.5, 1.0};
    double minCos = 1.0;
    for (double fy : s)
    {
        for (double fx : s)
        {
            // we check minimal arc because we do not know the rotation of the tile an we have to be sure
            // that it does not have to be rendered
            minCos = std::min(minCos, glm::dot(b.centerDir, dir(fx,fy)));
        }
    }

    b.angularRadius = std::acos(std::clamp(minCos, -1.0, 1.0));
    return b;
}

static bool isBelowHorizon(const TileBounds& b, glm::dvec3 camPos, double R)
{
    // Distance of the camera from center of the earth
    double d = glm::length(camPos);
    if (d <= R) return false;

    double angle = std::acos(std::clamp(glm::dot(b.centerDir, camPos / d), -1.0, 1.0));
    return angle > std::acos(R / d) + b.angularRadius;
}


