#pragma once
#include "webgpu/webgpu_cpp.h"
#include <cstdint>
#include <glm/glm.hpp>

struct TextureResource
{
    wgpu::Texture texture;
    wgpu::TextureView view;
    wgpu::Sampler sampler;
};

struct VertexAttributes
{
    glm::vec3 position;
    glm::vec3 normal;
    glm::vec2 uv;
};

struct TileInstanceAttributes {
    uint32_t face, z, x, y, layer;
};

struct PlaneInstanceAttributes {
    float lat, lon, heading, speed;
    uint32_t t0;
};

struct MyUniforms
{
    glm::mat4x4 projectionMatrix;
    glm::mat4x4 viewMatrix;
    glm::vec3 cameraPos;
    uint32_t time;
    float viewportHeight;
    float planeSizePx;
    float pad[2];
};
static_assert(sizeof(MyUniforms) % 16 == 0);

struct TileBounds {
    glm::dvec3 centerDir;
    double angularRadius;
};