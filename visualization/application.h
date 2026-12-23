#include <cstdint>
#include <memory>
#include <GLFW/glfw3.h>
#include "airplane_renderer.h"
#include "bindgroup_manager.h"
#include "gpu_utils.h"
#include <webgpu/webgpu_cpp.h>
#include <glm/gtc/quaternion.hpp>
#include <emscripten.h>
#include <emscripten/html5.h>
#include <emscripten/fetch.h>
#include "planet_renderer.h"
#include "depth_manager.hpp"
#include "lookout_define.h"
#include "lookout_struct.h"

class Application
{
    public:
        void initializeBuffers();
        void initializePipeline();
        bool initializeGLFW();
        bool initialize();

        void renderFrame();
        void updateCameraPosition();
        void fetchPlanesOnDemand();
        void fetchHistoryOnDemand(uint32_t icao);
        void updateHistory(const float* data, int sizeInBytes)
        {
            airplaneRenderer.updateHistoryMarkers(data, sizeInBytes);
        };
        void onResize(uint32_t width, uint32_t height);
        void onAdapterReady(wgpu::RequestAdapterStatus status, wgpu::Adapter adapt, wgpu::StringView message);
        void onDeviceReady(wgpu::RequestDeviceStatus status, wgpu::Device dev, wgpu::StringView message);
        void onClick();

        glm::vec2 mouseNdc;
    private:
        void processInput(float dt);
        void updatePlanes(const float* data, int sizeInBytes);

        GLFWwindow *window;
        wgpu::TextureFormat surfaceFormat = wgpu::TextureFormat::Undefined;
        wgpu::Instance instance;
        wgpu::Surface surface;
        wgpu::Adapter adapter;
        wgpu::Device device;
        
        DepthManager depthManager;
        wgpu::Buffer uniformBuffer;

        PlanetRenderer planetRenderer;
        AirplaneRenderer airplaneRenderer;
        int selectedPlaneClick = -1;
        int selectedPlaneHover = -1;
        
        glm::mat4x4 projectionMatrix;
        float yaw = 0.0f;
        float pitch = 0.0f;
        glm::vec3 cameraPos = {0.0f, 0.0f, 200.0f};
        float cameraDistance = 200.0f;

        double lastFrameTime = 0.0;
        uint32_t lastBatchId = 0;
        double fetchCooldown = 0.0;

        uint32_t winHeight = WIN_HEIGHT;
        uint32_t winWidth = WIN_WIDTH;
};