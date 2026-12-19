#include "planet_renderer.h"
#include "glm/fwd.hpp"
#include "gpu_utils.h"
#include "lookout_define.h"
#include "lookout_struct.h"
#include "tile_cache.h"
#include "vertex_layout.hpp"
#include "webgpu/webgpu_cpp.h"
#include <cstdint>
#include <vector>
#include <stb_image.h>

void PlanetRenderer::init(wgpu::Device& device, float radius, uint32_t resolution, wgpu::Buffer& uniformBuffer)
{
    std::vector<glm::vec2> vertices;
    std::vector<uint32_t> indices;

    // This is a base grid template used by every tile
    for (uint32_t i=0; i<RESOLUTION; i++)
    {
        for (uint32_t j=0; j<RESOLUTION; j++)
        {
            // Each vertex is a relative position on a tile
            vertices.push_back({i/float(RESOLUTION-1),j/float(RESOLUTION-1)});
        }
    }

    // Index buffer for simple quads between the vertices
    for (uint32_t i=0; i<32; i++)
    {
        for (uint32_t j=0; j<32; j++)
        {
            uint32_t i0 = j + i * RESOLUTION;
            uint32_t i1 = j + 1 + i * RESOLUTION;
            uint32_t i2 = j + (i+1) * RESOLUTION;
            uint32_t i3 = j + 1 + (i+1) * RESOLUTION;
            indices.push_back(i0);
            indices.push_back(i1);
            indices.push_back(i2);
            indices.push_back(i1);
            indices.push_back(i2);
            indices.push_back(i3);
        }
    }
    
    // Instance buffer is needed for tile data parameters in a final texture
    instanceBuffer = gpuUtils::createBuffer(
        device, 
        "earth_instance_buffer", 
        MAX_TILES * sizeof(TileInstanceAttributes), 
        wgpu::BufferUsage::Storage | wgpu::BufferUsage::CopyDst
    );
    textureArray = gpuUtils::createTextureArray(device, TEX_SIZE, TEX_SIZE, MAX_TILES);

    vertexLayout = DynamicVertexLayout({2});

    earthBindGroup.addBuffer(0, uniformBuffer, sizeof(MyUniforms), wgpu::BufferBindingType::Uniform);
    earthBindGroup.addBuffer(1, instanceBuffer, MAX_TILES * sizeof(TileInstanceAttributes), wgpu::BufferBindingType::ReadOnlyStorage, wgpu::ShaderStage::Vertex);
    earthBindGroup.addTexture(2, textureArray.view, wgpu::TextureSampleType::Float, wgpu::TextureViewDimension::e2DArray);
    earthBindGroup.addSampler(3, textureArray.sampler);
    earthBindGroup.build(device);

    vertexBuffer = gpuUtils::createBuffer(device, "planet_vertex_buffer", vertices.size() * sizeof(glm::vec2), wgpu::BufferUsage::Vertex);
    device.GetQueue().WriteBuffer(vertexBuffer, 0, vertices.data(), vertices.size() * sizeof(glm::vec2));

    indexBuffer = gpuUtils::createBuffer(device, "planet_index_buffer", indices.size() * sizeof(uint32_t), wgpu::BufferUsage::Index);
    device.GetQueue().WriteBuffer(indexBuffer, 0, indices.data(), indices.size() * sizeof(uint32_t));
    indexCount = static_cast<uint32_t>(indices.size());

    cache = TileCache(
        device,
        textureArray.texture,
        MAX_TILES,
        TEX_SIZE,
        [this](const TileKey& k, TileCache::FetchResult r)
        {
            tileReader.requestTile(k.face, k.z, k.x, k.y, std::move(r));
        } 
    );
}

void PlanetRenderer::initializePipeline(wgpu::Device& device, wgpu::ShaderModule shader, wgpu::TextureFormat surfaceFormat, DepthManager& manager)
{
    wgpu::ColorTargetState target{.format = surfaceFormat,};

    wgpu::FragmentState fragState {
        .module = shader,
        .entryPoint = "fs",
        .constants = nullptr,
        .targetCount = 1,
        .targets = &target,
    };

    wgpu::BindGroupLayout bindGroupLayout = getBindGroupLayout();
    wgpu::PipelineLayoutDescriptor layoutDesc {
        .bindGroupLayoutCount = 1,
        .bindGroupLayouts = (wgpu::BindGroupLayout*)&bindGroupLayout,
    };

    auto layout = device.CreatePipelineLayout(&layoutDesc);
    wgpu::RenderPipelineDescriptor pipelineDesc {
        .label = "Main render pipeline",
        .layout = layout,
        .vertex = {
            .module = shader,
            .entryPoint = "vs",
            .constants = nullptr,
            .bufferCount = 1,
            .buffers = getVertexLayout(),
        },
        .depthStencil = manager.getDepthStencilState(),
        .fragment = &fragState,
    };
    pipeline = device.CreateRenderPipeline(&pipelineDesc);
}

void PlanetRenderer::render(wgpu::RenderPassEncoder& pass, wgpu::Device& device, glm::vec3 cameraPos, glm::mat4x4 M, uint32_t winHeight)
{
    earthBindGroup.bind(pass, 0);
    pass.SetVertexBuffer(0, vertexBuffer, 0, vertexBuffer.GetSize());
    pass.SetIndexBuffer(indexBuffer, wgpu::IndexFormat::Uint32, 0, indexBuffer.GetSize());


    cache.beginFrame();
    std::vector<TileInstanceAttributes> tileData;
    selector.select(cameraPos, M, winHeight, cache, tileData);

    cache.update(5.0);
    
    device.GetQueue().WriteBuffer(instanceBuffer, 0, tileData.data(), sizeof(TileInstanceAttributes) * tileData.size());
    instanceCount = tileData.size();

    pass.DrawIndexed(indexCount, instanceCount, 0, 0, 0);
}