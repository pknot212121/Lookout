#include "airplane_renderer.h"
#include "gpu_utils.h"
#include "lookout_define.h"
#include "lookout_struct.h"
#include "tile_math.hpp"
#include "webgpu/webgpu_cpp.h"
#include "app_clock.h"
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

void AirplaneRenderer::init(wgpu::Device& device, wgpu::Buffer& uniformBuffer, const char* imagePath, const char* airportImagePath, const char* histImagePath)
{
    // Instance buffer is needed for tile data parameters in a final texture
    instanceBuffer = gpuUtils::createBuffer(
        device, 
        "earth_instance_buffer", 
        MAX_PLANES * sizeof(PlaneInstanceAttributes), 
        wgpu::BufferUsage::Storage | wgpu::BufferUsage::CopyDst
    );
    airplaneTexture = gpuUtils::loadTextureFromFile(device, imagePath);
    airportTexture = gpuUtils::loadTextureFromFile(device, airportImagePath);
    histTexture = gpuUtils::loadTextureFromFile(device, histImagePath);

    airplaneData.reserve(MAX_PLANES + 2 + 10);

    airplaneBindGroup.addBuffer(0, uniformBuffer, sizeof(MyUniforms), wgpu::BufferBindingType::Uniform);
    airplaneBindGroup.addBuffer(1, instanceBuffer, MAX_PLANES * sizeof(PlaneInstanceAttributes), wgpu::BufferBindingType::ReadOnlyStorage, wgpu::ShaderStage::Vertex);
    airplaneBindGroup.addTexture(2, airplaneTexture.view, wgpu::TextureSampleType::Float, wgpu::TextureViewDimension::e2D);
    airplaneBindGroup.addSampler(3, airplaneTexture.sampler);
    airplaneBindGroup.addTexture(4, airportTexture.view, wgpu::TextureSampleType::Float, wgpu::TextureViewDimension::e2D);
    airplaneBindGroup.addTexture(5, histTexture.view, wgpu::TextureSampleType::Float, wgpu::TextureViewDimension::e2D);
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
    /* HEADER
      | 4 bytes - batch number | 4 bytes - number of airports | 4 bytes - number of planes |
      12 Bytes in total
    */
    const uint8_t* bytes = reinterpret_cast<const uint8_t*>(data);
    constexpr size_t HDR = 12, PLANE = 40;

    if (sizeInBytes < (int)HDR)
    {
        return;
    }

    // Decoding the header
    uint32_t airportCount, airplaneCount;
    std::memcpy(&airportCount, bytes + 4, 4);
    std::memcpy(&airplaneCount, bytes + 8, 4);

    size_t planesEnd = HDR + size_t(airplaneCount) * PLANE;
    if (planesEnd > (size_t)sizeInBytes)
    {
        return;
    }

    /* One airplane cell

     | 4 bytes - lon | 4 bytes - lat | 4 bytes - speed | 4 bytes - heading | 4 bytes - altitude | 2 bytes - origin airport index | 2 bytes destination | 4 bytes icao number | 4 bytes padding | 8 bytes callSign |
        
     40 bytes in total */

    uint32_t t0 = AppClock::now();
    airplaneData.clear();
    for (uint32_t i = 0; i < airplaneCount; i++)
    {
        const uint8_t* p = bytes + HDR + i * PLANE;
        float f[5];
        uint16_t origin, dest;
        uint32_t icao;
        uint64_t callSign;
        std::memcpy(f, p, 20);
        std::memcpy(&origin, p + 20, 2);
        std::memcpy(&dest,   p + 22, 2);
        std::memcpy(&icao,   p + 24, 4);
        std::memcpy(&callSign, p + 32, 8);

        float lon     = toRadians(f[0]);
        float lat     = toRadians(f[1]);
        float speed   = f[2] / REAL_EARTH_RADIUS_METERS / APP_CLOCK_TICKS_PER_SECOND;
        float heading = toRadians(f[3]);
        float altitude = f[4];
        airplaneData.push_back({lon, lat, heading, speed, altitude ,t0, icao});
        routes[icao] = {origin, dest};
        callSigns[icao] = callSign;
    }


    size_t off = planesEnd;
    if (airports.size() < airportCount)
    {
        airports.resize(airportCount);
    }

    /* One airport cell
     | 4 bytes - airport ICAO number | 3 bytes - airport IATA number | 4 bytes - lat | 4 bytes - lon | 1 byte - name length |   *name   |
     full size is unspecified and depends on the airport name
    */
    for (uint16_t i = 0; i < airportCount; i++)
    {
        const size_t airportNameOffset = 16;
        if (off + airportNameOffset > (size_t)sizeInBytes)
        {
            break;
        }

        AirportInfo& a = airports[i];
        a.icao.assign(reinterpret_cast<const char*>(bytes + off), 4);
        a.iata.assign(reinterpret_cast<const char*>(bytes + off + 4), 3);
        std::memcpy(&a.lat, bytes + off + 7,  4);
        std::memcpy(&a.lon, bytes + off + 11, 4);

        uint8_t len = bytes[off + 15];
        if (off + airportNameOffset + len > (size_t)sizeInBytes)
        {
            break;
        }

        a.name.assign(reinterpret_cast<const char*>(bytes + off + airportNameOffset), len);
        off += airportNameOffset + len;

        //std::cout << "NAME: " << a.name << '\n';
    }
}

constexpr uint32_t ORIGIN_MARKER = 0xFFFFFFFE;
constexpr uint32_t DEST_MARKER   = 0xFFFFFFFD;

void AirplaneRenderer::render(wgpu::RenderPassEncoder& pass, wgpu::Device& device, glm::dvec3 camPos, int selectedIcao)
{   
    PlaneInstanceAttributes markers[2]{};
    uint32_t markerCount = 0;

    auto addMarker = [&](uint16_t idx, uint32_t type) {
        if (idx >= airports.size()) return;
        const AirportInfo& a = airports[idx];
        auto& m = markers[markerCount++];
        m.lat = toRadians(a.lat);
        m.lon = toRadians(a.lon);
        m.icao = type;
    };

    if (selectedIcao >= 0)
    {
        auto it = routes.find(static_cast<uint32_t>(selectedIcao));
        if (it != routes.end())
        {
            addMarker(it->second.first, ORIGIN_MARKER);
            addMarker(it->second.second, DEST_MARKER);
        }
    }

    uint32_t planes = airplaneData.size();
    auto queue = device.GetQueue();
    queue.WriteBuffer(instanceBuffer, 0, airplaneData.data(), planes * sizeof(PlaneInstanceAttributes));
    queue.WriteBuffer(instanceBuffer, planes * sizeof(PlaneInstanceAttributes), markers, markerCount * sizeof(PlaneInstanceAttributes));
    queue.WriteBuffer(instanceBuffer, planes * sizeof(PlaneInstanceAttributes) + markerCount * sizeof(PlaneInstanceAttributes), historyMarkers.data(), historyMarkers.size() * sizeof(PlaneInstanceAttributes));

    airplaneBindGroup.bind(pass, 0);
    pass.Draw(4, planes);
    if (markerCount) pass.Draw(4, markerCount, 0, planes);
    if (historyMarkers.size()) pass.Draw(4, historyMarkers.size(), 0, planes + markerCount);
}

glm::vec3 AirplaneRenderer::planeWorldPos(const PlaneInstanceAttributes& p, uint32_t now) const
{
    float q    = p.speed * float(now - p.t0);
    float sinLat = sin(p.lat), cosLat = cos(p.lat);

    float lat2 = asin(sinLat * cos(q) + cosLat * sin(q) * cos(p.heading));
    float lon2 = p.lon + atan2(sin(p.heading) * sin(q) * cosLat,
                               cos(q) - sinLat * sin(lat2));

    return PLANET_RADIUS * glm::vec3(cos(lat2) * cos(lon2), sin(lat2), cos(lat2) * sin(lon2));
}

int AirplaneRenderer::pick(glm::vec2 mouseNdc, const glm::mat4& VP, const glm::vec3& camPos,
                           float viewW, float viewH, float radiusPx) const
{
    uint32_t now = AppClock::now();
    int bestIcao = -1;
    float bestDist2 = radiusPx * radiusPx;

    for (size_t i = 0; i < airplaneData.size(); i++)
    {
        glm::vec3 pos = planeWorldPos(airplaneData[i], now);

        // horizon culling
        if (glm::dot(pos, camPos) < PLANET_RADIUS * PLANET_RADIUS)
        {
            continue;
        }

        glm::vec4 clip = VP * glm::vec4(pos, 1.0f);
        if (clip.w <= 0.0f)
        {
            continue;
        }

        glm::vec2 ndc = glm::vec2(clip) / clip.w;

        glm::vec2 dPx = (ndc - mouseNdc) * 0.5f * glm::vec2(viewW, viewH);
        float d2 = glm::dot(dPx, dPx);
        if (d2 < bestDist2)
        { 
            bestDist2 = d2;
            bestIcao = airplaneData[i].icao;
        }
    }

    return bestIcao;
}