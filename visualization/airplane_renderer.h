#pragma once
#include "bindgroup_manager.h"
#include "depth_manager.hpp"
#include "glm/ext/matrix_float4x4.hpp"
#include "lookout_define.h"
#include "vertex_layout.hpp"
#include "webgpu/webgpu_cpp.h"
#include "mbtiles_reader.h"
#include <cstdint>
#include "lookout_struct.h"
#include "tile_cache.h"
#include "tile_selector.h"

class AirplaneRenderer
{
    public:
    AirplaneRenderer() = default;
    void init(wgpu::Device& device, wgpu::Buffer& uniformBuffer, const char* imagePath);
    void initializePipeline(
        wgpu::Device& device,
        wgpu::ShaderModule shader,
        wgpu::TextureFormat surfaceFormat,
        DepthManager& manager
    );
    void render(wgpu::RenderPassEncoder& pass, wgpu::Device& device, glm::dvec3 camPos);
    void update(const float* data, int sizeInBytes);

    wgpu::BindGroupLayout getBindGroupLayout(){ return airplaneBindGroup.getLayout(); }
    const wgpu::RenderPipeline& getPipeline() {return pipeline;}

    private:

    wgpu::Buffer vertexBuffer;
    wgpu::Buffer indexBuffer;
    wgpu::Buffer instanceBuffer;
    BindGroupManager airplaneBindGroup;
    TextureResource airplaneTexture;
    wgpu::RenderPipeline pipeline;
    PlaneInstanceAttributes airplaneData[MAX_PLANES];
    std::vector<AirportInfo> airports;
    uint32_t airplaneCount = 0;
};