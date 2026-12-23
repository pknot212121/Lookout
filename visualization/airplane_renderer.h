#pragma once
#include "bindgroup_manager.h"
#include "depth_manager.hpp"
#include "glm/ext/matrix_float4x4.hpp"
#include "lookout_define.h"
#include "tile_math.hpp"
#include "vertex_layout.hpp"
#include "webgpu/webgpu_cpp.h"
#include "mbtiles_reader.h"
#include <cstdint>
#include <unordered_map>
#include <utility>
#include <vector>
#include "lookout_struct.h"
#include "tile_cache.h"
#include "tile_selector.h"

inline std::string unpackCallsign(uint64_t packed)
{
    std::string out;
    for (int shift = 56; shift >= 0; shift -= 8)
    {
        char c = static_cast<char>((packed >> shift) & 0xFF);
        if (c != '\0')
        {
            out.push_back(c);
        }
    }
    return out;
}

class AirplaneRenderer
{
    public:
    AirplaneRenderer() = default;
    void init(wgpu::Device& device, wgpu::Buffer& uniformBuffer, const char* imagePath, const char* airportImagePath, const char* histImagePath);
    void initializePipeline(
        wgpu::Device& device,
        wgpu::ShaderModule shader,
        wgpu::TextureFormat surfaceFormat,
        DepthManager& manager
    );

    // returns -1 if no candidate found
    int pick(glm::vec2 mouseNdc, const glm::mat4& VP, const glm::vec3& camPos, float viewW, float viewH, float radiusPx) const;
    void render(wgpu::RenderPassEncoder& pass, wgpu::Device& device, glm::dvec3 camPos, int selectedIcao);
    void update(const float* data, int sizeInBytes);

    std::pair<uint16_t, uint16_t> getRoute(int icao)
    {
        if (icao < 0)
        {
            return {UINT16_MAX, UINT16_MAX};
        }

        auto it = routes.find(static_cast<uint32_t>(icao));
        if (it == routes.end())
        {
            return {UINT16_MAX, UINT16_MAX};
        }
        return it->second;
    }

    std::string getCallSign(int icao)
    {
        if (icao < 0)
        {
            return "N/A";
        }

        auto it = callSigns.find(static_cast<uint32_t>(icao));
        if (it == callSigns.end())
        {
            return "N/A";
        }
        return unpackCallsign(it->second);
    }

    std::string airportLabel(uint16_t idx)
    {
        return (idx < airports.size() ? airports[idx].name : "unknown");
    }

    AirportInfo getAirport(uint16_t idx)
    {
        if (idx < airports.size())
        {
            return airports[idx];
        }
        return AirportInfo{
            .icao = "MIS",
            .iata = "MIS",
            .name = "missing",
            .lat = 0,
            .lon = 0,
        };
    }

    PlaneInstanceAttributes getAirplaneData(uint32_t icao)
    {
        for (auto &plane : airplaneData)
        {
            if (plane.icao == icao)
            {
                return plane;
            }
        }
        std::cerr << "Airplane data not found!\n";
        return PlaneInstanceAttributes{};
    }

    static constexpr float MAXFLOAT = 3.40282347e+38F;
    static constexpr uint32_t HIST_MARKER = 0xFFFFFFFC;

    void updateHistoryMarkers(const float* data, int sizeInBytes)
    {
        historyMarkers.clear();
        for (int i = 0; i+1 <= sizeInBytes/4; i+=2)
        {
            if (data[i] == MAXFLOAT)
            {
                continue;
            }
            
            PlaneInstanceAttributes att;
            att.lon = toRadians(data[i]);
            att.lat = toRadians(data[i+1]);
            att.speed = 0;
            att.heading = 0;
            att.icao = HIST_MARKER;
            historyMarkers.push_back(att);
        }
    }

    void clearHistory() {historyMarkers.clear();}

    wgpu::BindGroupLayout getBindGroupLayout(){ return airplaneBindGroup.getLayout(); }
    const wgpu::RenderPipeline& getPipeline() {return pipeline;}

    private:
    glm::vec3 planeWorldPos(const PlaneInstanceAttributes& p, uint32_t now) const;

    wgpu::Buffer vertexBuffer;
    wgpu::Buffer indexBuffer;
    wgpu::Buffer instanceBuffer;
    BindGroupManager airplaneBindGroup;
    TextureResource airplaneTexture;
    TextureResource airportTexture;
    TextureResource histTexture;
    wgpu::RenderPipeline pipeline;
    std::vector<PlaneInstanceAttributes> airplaneData;
    std::vector<PlaneInstanceAttributes> historyMarkers;
    std::vector<AirportInfo> airports;
    std::unordered_map<uint32_t, std::pair<uint16_t, uint16_t>> routes;
    std::unordered_map<uint32_t, uint64_t> callSigns;
};