#pragma once
#include "bindgroup_manager.h"
#include "glm/ext/matrix_float4x4.hpp"
#include "glm/ext/quaternion_geometric.hpp"
#include "glm/ext/vector_double3.hpp"
#include "vertex_layout.hpp"
#include "webgpu/webgpu_cpp.h"
#include "mbtiles_reader.h"
#include <cstdint>
#include "lookout_define.h"
#include "lookout_struct.h"
#include "tile_cache.h"

// This struct only exists to store the state of the frustrum planes
// It all could have been a function but this is slightly faster
struct Frustrum
{
    std::array<glm::dvec4, 6> planes;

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

class CubeSphere
{
public:
    CubeSphere() = default;
    void init(wgpu::Device& device, float radius, uint32_t resolution, wgpu::Buffer& uniformBuffer);
    void render(wgpu::RenderPassEncoder& pass, wgpu::Device& device, glm::vec3 camPos, glm::mat4x4 M);
    wgpu::BindGroupLayout getBindGroupLayout(){ return earthBindGroup.getLayout(); }
    const wgpu::VertexBufferLayout* getVertexLayout(){ return vertexLayout.getLayout();}

    uint32_t getIndexCount() const { return indexCount; }
private:
    wgpu::Buffer vertexBuffer;
    wgpu::Buffer indexBuffer;
    wgpu::Buffer instanceBuffer;
    BindGroupManager earthBindGroup;
    TextureResource textureArray;
    DynamicVertexLayout vertexLayout;
    MBTilesReader tileReader;
    TileCache cache;

    uint32_t indexCount = 0;
    uint32_t instanceCount = 0;
};
