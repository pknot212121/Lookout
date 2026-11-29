#pragma once
#include "bindgroup_manager.h"
#include "glm/ext/matrix_float4x4.hpp"
#include "vertex_layout.hpp"
#include "webgpu/webgpu_cpp.h"
#include "mbtiles_reader.h"
#include <cstdint>
#include "lookout_struct.h"
#include "tile_cache.h"
#include "tile_selector.h"

class CubeSphere
{
public:
    CubeSphere() = default;
    void init(wgpu::Device& device, float radius, uint32_t resolution, wgpu::Buffer& uniformBuffer);
    void render(wgpu::RenderPassEncoder& pass, wgpu::Device& device, glm::vec3 camPos, glm::mat4x4 M, uint32_t winHeight);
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
    TileSelector selector;

    uint32_t indexCount = 0;
    uint32_t instanceCount = 0;
};
