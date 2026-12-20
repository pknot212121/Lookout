#pragma once
#include <array>
#include <cstdint>
#include <glm/glm.hpp>
#include "lookout_struct.h"
#include "lookout_define.h"

static glm::dvec3 cubeToSphere(const glm::dvec3& p, double radius)
{
    double x2 = p.x * p.x;
    double y2 = p.y * p.y;
    double z2 = p.z * p.z;

    glm::dvec3 s;
    s.x = p.x * glm::sqrt(1.0 - (y2 * 0.5) - (z2 * 0.5) + ((y2 * z2) / 3.0));
    s.y = p.y * glm::sqrt(1.0 - (z2 * 0.5) - (x2 * 0.5) + ((z2 * x2) / 3.0));
    s.z = p.z * glm::sqrt(1.0 - (x2 * 0.5) - (y2 * 0.5) + ((x2 * y2) / 3.0));

    return s * radius;
}

static glm::dvec2 calculateUV(const glm::dvec3& normal)
{
    double u = 0.5 + (std::atan2(normal.z, normal.x) / (2.0 * PI));
    double v = 0.5 - (std::asin(normal.y) / PI);
    return { u, v };
}

static glm::dvec3 cubeToDir(uint32_t f, double u, double v)
{
    
    glm::dvec3 axisA = glm::dvec3(FACE_UP[f].y, FACE_UP[f].z, FACE_UP[f].x);
    glm::dvec3 axisB = glm::cross(FACE_UP[f], axisA);

    glm::dvec3 pointOnCube = FACE_UP[f] + (u - 0.5) * 2.0 * axisA 
                                    + (v - 0.5) * 2.0 * axisB;

    glm::dvec3 pointOnSphere = cubeToSphere(pointOnCube, PLANET_RADIUS);
    glm::dvec3 normal = glm::normalize(pointOnSphere);

    return normal;
}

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

static TileBounds computeBounds(uint32_t f, uint32_t z, uint32_t x, uint32_t y)
{
    double n = (1u << z);
    auto dir = [&](double fx, double fy) {
        return cubeToDir(f, (x+fx)/n, (y+fy)/n);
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

static glm::dvec3 latLonToDir(double lon, double lat)
{
    return { cos(lat) * cos(lon), sin(lat), cos(lat) * sin(lon) };
}

template<typename T>
T toRadians(T angle)
{
    return angle * PI / 180.0;
}

template<typename T>
T fromRadians(T rad)
{
    return rad * 180.0 / PI;
}


