#include "airplane_renderer.h"
#include "gpu_utils.h"
#include "lookout_define.h"
#include "lookout_struct.h"
#include "tile_math.hpp"
#include "webgpu/webgpu_cpp.h"
#include "app_clock.h"
#include <chrono>
#include <cstdint>
#include <vector>

void AirplaneRenderer::init(wgpu::Device& device, wgpu::Buffer& uniformBuffer, const char* imagePath)
{
    // Instance buffer is needed for tile data parameters in a final texture
    instanceBuffer = gpuUtils::createBuffer(
        device, 
        "earth_instance_buffer", 
        MAX_PLANES * sizeof(PlaneInstanceAttributes), 
        wgpu::BufferUsage::Storage | wgpu::BufferUsage::CopyDst
    );
    airplaneTexture = gpuUtils::loadTextureFromFile(device, imagePath);

    airplaneBindGroup.addBuffer(0, uniformBuffer, sizeof(MyUniforms), wgpu::BufferBindingType::Uniform);
    airplaneBindGroup.addBuffer(1, instanceBuffer, MAX_PLANES * sizeof(PlaneInstanceAttributes), wgpu::BufferBindingType::ReadOnlyStorage, wgpu::ShaderStage::Vertex);
    airplaneBindGroup.addTexture(2, airplaneTexture.view, wgpu::TextureSampleType::Float, wgpu::TextureViewDimension::e2D);
    airplaneBindGroup.addSampler(3, airplaneTexture.sampler);
    airplaneBindGroup.build(device);
}

void AirplaneRenderer::initializePipeline(
        wgpu::Device& device,
        wgpu::ShaderModule shader,
        wgpu::TextureFormat surfaceFormat,
        DepthManager& manager
    )
{
    wgpu::BlendState blend {

        .color = { .operation = wgpu::BlendOperation::Add,
               .srcFactor = wgpu::BlendFactor::SrcAlpha,
               .dstFactor = wgpu::BlendFactor::OneMinusSrcAlpha },

        .alpha = { .operation = wgpu::BlendOperation::Add,
                .srcFactor = wgpu::BlendFactor::One,
                .dstFactor = wgpu::BlendFactor::OneMinusSrcAlpha },
    };

    wgpu::ColorTargetState target{.format = surfaceFormat,};
    target.blend = &blend;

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

    wgpu::DepthStencilState depth = *manager.getDepthStencilState();
    depth.depthWriteEnabled = false;
    depth.depthCompare = wgpu::CompareFunction::Always;

    auto layout = device.CreatePipelineLayout(&layoutDesc);
    wgpu::RenderPipelineDescriptor pipelineDesc {
        .label = "Main render pipeline",
        .layout = layout,
        .vertex = {
            .module = shader,
            .entryPoint = "vs",
            .constants = nullptr,
        },

        .depthStencil = &depth,
        .fragment = &fragState,
    };
    pipelineDesc.primitive.topology = wgpu::PrimitiveTopology::TriangleStrip,

    pipeline = device.CreateRenderPipeline(&pipelineDesc);
}

void AirplaneRenderer::update(const float* data, int sizeInBytes)
{
    airplaneCount = (sizeInBytes - HEADER_OFFSET) / (4 * sizeof(float));
    for (int i = 0; i < airplaneCount; i++)
    {
        float lon = toRadians(data[i*4+1]);
        float lat = toRadians(data[i*4+2]);
        float speed = (data[i*4+3] / REAL_EARTH_RADIUS_METERS / APP_CLOCK_TICKS_PER_SECOND);
        float heading = data[i*4+4];
        uint32_t t0 = AppClock::now();
        airplaneData[i] = {lon, lat, heading, speed, t0};
    }
}

void AirplaneRenderer::render(wgpu::RenderPassEncoder& pass, wgpu::Device& device, glm::dvec3 camPos)
{

    const double margin = 0.01;
    double d = glm::length(camPos);

    std::vector<PlaneInstanceAttributes> visiblePlanes;

    glm::dvec3 camDir = camPos / d;
    double limit = std::acos(PLANET_RADIUS / d);
    double cosLimit = limit >= M_PI ? -1.0 : std::cos(limit);

    for (int i = 0; i < airplaneCount; i++)
    {
        if (glm::dot(latLonToDir(airplaneData[i].lon, airplaneData[i].lat), camDir) >= cosLimit)
        {
            visiblePlanes.push_back(airplaneData[i]);
        }
    }
    
    airplaneBindGroup.bind(pass, 0);
    device.GetQueue().WriteBuffer(instanceBuffer, 0, visiblePlanes.data(), sizeof(PlaneInstanceAttributes) * visiblePlanes.size());
    pass.Draw(4, visiblePlanes.size());
}