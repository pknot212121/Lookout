#include "application.h"
#include "glm/exponential.hpp"
#include "glm/ext/matrix_transform.hpp"
#include <GLFW/glfw3.h>
#include <cstddef>
#include <emscripten/em_types.h>
#include <emscripten/em_js.h>
#include <iostream>
#include "glm/ext/vector_common.hpp"
#include "glm/fwd.hpp"
#include "gpu_utils.h"
#include "lookout_define.h"
#include "lookout_struct.h"
#include "tile_math.hpp"
#include "webgpu/webgpu_cpp.h"
#include <cstdint>
#include <emscripten/emscripten.h>
#include <string>
#include "timer.h"
#include "app_clock.h"

bool Application::initializeGLFW()
{
    Timer t3("initializeGLFW");
    glfwSetErrorCallback(gpuUtils::glfwError);
    if (!glfwInit())
    {
        std::cerr << "Failed to initialize GLFW.";
        return false;
    }

    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    window = glfwCreateWindow(WIN_WIDTH, WIN_HEIGHT, "Triangle", nullptr, nullptr);
    if (!window)
    {
        std::cerr << "Unable to create GLFW Window";
        return false;
    }
    glfwSetWindowUserPointer(window, this);
    return true;
}

static EM_BOOL onWindowResize(int eventType, const EmscriptenUiEvent* uiEvent, void* userData)
{
    auto app = static_cast<Application*>(userData);
    if (!app) return EM_FALSE;

    double cssWidth, cssHeight;
    emscripten_get_element_css_size("#canvas", &cssWidth, &cssHeight);
    double dpr = emscripten_get_device_pixel_ratio();

    uint32_t width = static_cast<uint32_t>(cssWidth * dpr);
    uint32_t height = static_cast<uint32_t>(cssHeight * dpr);

    emscripten_set_canvas_element_size("#canvas", width, height);
    app->onResize(width, height);
    return EM_TRUE;
}

static EM_BOOL onMouseHold(int eventType, const EmscriptenMouseEvent* e, void* ud)
{
    auto app = static_cast<Application*>(ud);
    double cssW, cssH;
    emscripten_get_element_css_size("#canvas", &cssW, &cssH);
    app->mouseNdc = { float(e->targetX / cssW * 2.0 - 1.0),
                float(1.0 - e->targetY / cssH * 2.0) };
    return EM_TRUE;
}

static EM_BOOL onMouseClick(int eventType, const EmscriptenMouseEvent* e, void* ud)
{
    auto app = static_cast<Application*>(ud);
    if (e->button != 0) return EM_FALSE;

    double cssW, cssH;
    emscripten_get_element_css_size("#canvas", &cssW, &cssH);
    app->mouseNdc = { float(e->targetX / cssW * 2.0 - 1.0),
                        float(1.0 - e->targetY / cssH * 2.0) };
    app->onClick();
    return EM_TRUE;
}

EM_JS_DEPS(panel_deps, "$UTF8ToString");

EM_JS(void, showPanel, (const char* callsign, uint32_t icao,
                        const char* ocode, const char* oname,
                        const char* dcode, const char* dname,
                        float alt, float speed, float track), {
    const set = (id, v) => document.getElementById(id).textContent = v;
    const hex = icao.toString(16).toUpperCase().padStart(6, '0');
    const panel = document.getElementById('fp');

    if (panel.dataset.icao !== hex) {
        const img = document.getElementById('fp-img');
        img.hidden = true;
        img.removeAttribute('src');
        panel.dataset.icao = hex;
    }

    set('fp-callsign', UTF8ToString(callsign) || 'N/A');
    set('fp-icao', 'ICAO24: ' + hex);
    set('fp-ocode', UTF8ToString(ocode));
    set('fp-oname', UTF8ToString(oname));
    set('fp-dcode', UTF8ToString(dcode));
    set('fp-dname', UTF8ToString(dname));
    set('fp-alt', Math.round(alt) + ' m');
    set('fp-speed', Math.round(speed * 3.6) + ' km/h');
    set('fp-track', Math.round(track) + '°');
    panel.hidden = false;
});

EM_JS(void, loadPhoto, (uint32_t icao), {
    const hex = icao.toString(16).toUpperCase().padStart(6, '0');
    const cache = Module.photoCache || (Module.photoCache = new Map());

    const show = (url) => {
        if (!url || document.getElementById('fp').dataset.icao !== hex) return;
        const img = document.getElementById('fp-img');
        img.src = url;
        img.hidden = false;
    };

    if (cache.has(hex)) { show(cache.get(hex)); return; }

    fetch('https://api.adsbdb.com/v0/aircraft/' + hex)
        .then(async (res) => {
            if (res.status === 404) { cache.set(hex, null); return; }
            if (!res.ok) return;
            const data = await res.json();
            const a = data.response && data.response.aircraft;
            const url = a ? (a.url_photo || a.url_photo_thumbnail) : null;
            cache.set(hex, url);
            show(url);
        })
        .catch((e) => console.warn('photo fetch failed', e));
});

EM_JS(void, hidePanel, (), {
    document.getElementById('fp').hidden = true;
});

void Application::initializeBuffers()
{
    Timer t1("initializeBuffers");
    
    uniformBuffer = gpuUtils::createBuffer(device, "uniform_buffer",
    sizeof(MyUniforms), wgpu::BufferUsage::Uniform);
    planetRenderer.init(device, PLANET_RADIUS, 64, uniformBuffer);
    airplaneRenderer.init(device, uniformBuffer, RESOURCE_DIR "/tracedPlane.png", RESOURCE_DIR "/airport2.png", RESOURCE_DIR "/circle.png");

    wgpu::Limits limits;
    device.GetLimits(&limits);

    glm::mat4x4 V = glm::lookAt(cameraPos, CENTER_POINT, CAMERA_UP);
    glm::mat4x4 P = glm::perspective(FOV, 1.0f, 0.01f, 1000.0f);
    projectionMatrix = P;
    MyUniforms uniformValues {
        .projectionMatrix = P,
        .viewMatrix = V,
        .cameraPos = cameraPos,
        .time = AppClock::now(),
        .viewportHeight = static_cast<float>(winHeight),
        .viewPortWidth = static_cast<float>(winWidth),
        .planeSizePx = PLANE_IMAGE_SIZE,
        .selectedPlane = UINT32_MAX,
    };

    device.GetQueue().WriteBuffer(uniformBuffer, 0, &uniformValues, sizeof(MyUniforms));
}

void Application::initializePipeline()
{
    Timer t2("initializePipeline");
    assert(surfaceFormat != wgpu::TextureFormat::Undefined);
    //assert(vertexBuffer);
    auto shader = gpuUtils::loadShaderModule(RESOURCE_DIR "/cube_shader.wgsl", device);
    assert(shader);
    depthManager = DepthManager(DEPTH_TEXTURE_FORMAT, device, WIN_WIDTH, WIN_HEIGHT);
    planetRenderer.initializePipeline(device, shader, surfaceFormat, depthManager);

    auto airplaneShader = gpuUtils::loadShaderModule(RESOURCE_DIR "/plane_instance_shader.wgsl", device);
    airplaneRenderer.initializePipeline(device, airplaneShader, surfaceFormat, depthManager);
}

bool Application::initialize()
{
    Timer t4("initialize");
    if (!initializeGLFW())
        return false;

    instance = wgpu::CreateInstance();
    wgpu::EmscriptenSurfaceSourceCanvasHTMLSelector canvasDesc{};
    canvasDesc.selector = "#canvas";
    wgpu::SurfaceDescriptor surfaceDesc{};
    surfaceDesc.nextInChain = &canvasDesc;
    surface = instance.CreateSurface(&surfaceDesc);

    wgpu::RequestAdapterOptions adapterOpts {
        .powerPreference = wgpu::PowerPreference::HighPerformance,
        .compatibleSurface = surface,
    };

    instance.RequestAdapter(&adapterOpts, wgpu::CallbackMode::AllowSpontaneous,
        [this](wgpu::RequestAdapterStatus status, wgpu::Adapter adapt, wgpu::StringView msg) {
            this->onAdapterReady(status, adapt, msg);
        }
    );
    return true;
}

void Application::onAdapterReady(wgpu::RequestAdapterStatus status, wgpu::Adapter adapt, wgpu::StringView message)
{
    Timer t5("onAdapterReady");
    if (status != wgpu::RequestAdapterStatus::Success)
    {
        std::cerr << "Adapter request failed: " << message.data << "\n";
        return;
    }
    this->adapter = adapt;
    wgpu::DeviceDescriptor deviceDesc{};
    deviceDesc.label = "Primary device";
    deviceDesc.SetDeviceLostCallback(wgpu::CallbackMode::AllowProcessEvents, gpuUtils::deviceLost);
    deviceDesc.SetUncapturedErrorCallback(gpuUtils::uncapturedError);
    this->adapter.RequestDevice(&deviceDesc, wgpu::CallbackMode::AllowSpontaneous,
        [this](wgpu::RequestDeviceStatus status, wgpu::Device dev, wgpu::StringView msg) {
            this->onDeviceReady(status, dev, msg);
        }
    );
}

void Application::onDeviceReady(wgpu::RequestDeviceStatus status, wgpu::Device dev, wgpu::StringView message)
{
    Timer t6("onDeviceReady");
    if (status != wgpu::RequestDeviceStatus::Success)
    {
        std::cerr << "Device request failed: " << message.data << "\n";
        return;
    }
    this->device = dev;
    wgpu::SurfaceCapabilities capabilities;
    surface.GetCapabilities(adapter, &capabilities);
    surfaceFormat = capabilities.formats[0];

    initializeBuffers();
    initializePipeline();
    fetchPlanesOnDemand();
    fetchCooldown = LONG_FETCH_COOLDOWN;
    onWindowResize(0, nullptr, this);
    onMouseHold(0, nullptr, this);
    onMouseClick(0, nullptr, this);

    emscripten_set_resize_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, this, EM_TRUE, onWindowResize);
    emscripten_set_mousemove_callback("#canvas", this, EM_TRUE, onMouseHold);
    emscripten_set_click_callback("#canvas", this, EM_TRUE, onMouseClick);

    emscripten_set_main_loop_arg([](void* arg) {
        static_cast<Application*>(arg)->renderFrame();
    }, this, 0, false);
}

void Application::onClick()
{        
    if (selectedPlaneHover < 0)
    {
        selectedPlaneClick = -1;
        airplaneRenderer.clearHistory();
        hidePanel();
        return;
    }
    selectedPlaneClick = selectedPlaneHover;
    
    auto [origin, dest] = airplaneRenderer.getRoute(selectedPlaneHover);
    AirportInfo originInfo = airplaneRenderer.getAirport(origin);
    AirportInfo destInfo = airplaneRenderer.getAirport(dest);
    PlaneInstanceAttributes planeData = airplaneRenderer.getAirplaneData(selectedPlaneHover);
    std::string callSign = airplaneRenderer.getCallSign(selectedPlaneHover);
    showPanel(
        callSign.c_str(),
        static_cast<uint32_t>(selectedPlaneHover),
        originInfo.iata.c_str(),
        originInfo.name.c_str(),
        destInfo.iata.c_str(),
        destInfo.name.c_str(),
        planeData.alt,
        planeData.speed * REAL_EARTH_RADIUS_METERS * APP_CLOCK_TICKS_PER_SECOND,
        fromRadians(planeData.heading)
    );
    fetchHistoryOnDemand(selectedPlaneHover);
    loadPhoto(selectedPlaneHover);
}

void Application::renderFrame()
{
    assert(device);
    glfwPollEvents();

    double currentTime = emscripten_get_now();
    if (lastFrameTime == 0.0) lastFrameTime = currentTime;

    float dt = static_cast<float>((currentTime - lastFrameTime) / 1000.0);
    lastFrameTime = currentTime;
    if (dt > 0.1f) dt = 0.1f;
    fetchCooldown -= dt;

    processInput(dt);

    glm::mat4x4 V = glm::lookAt(cameraPos, CENTER_POINT, CAMERA_UP);
    glm::mat4 VP = projectionMatrix * V;
    selectedPlaneHover = airplaneRenderer.pick(mouseNdc, VP, cameraPos, float(winWidth), float(winHeight), PLANE_IMAGE_SIZE*0.5f);
    int selectedPlane = (selectedPlaneClick >= 0) ? selectedPlaneClick : selectedPlaneHover; 

    MyUniforms uniformValues {
        .projectionMatrix = projectionMatrix,
        .viewMatrix = V,
        .cameraPos = cameraPos,
        .time = AppClock::now(),
        .viewportHeight = static_cast<float>(winHeight),
        .viewPortWidth = static_cast<float>(winWidth),
        .planeSizePx = PLANE_IMAGE_SIZE,
        .selectedPlane = ((selectedPlane < 0) ? UINT32_MAX : selectedPlane) 
    };
    device.GetQueue().WriteBuffer(uniformBuffer, 0, &uniformValues, sizeof(MyUniforms));

    if (fetchCooldown < 0.0)
    {
        fetchPlanesOnDemand();
    }

    auto encoder = device.CreateCommandEncoder();
    wgpu::SurfaceTexture surfaceTexture;
    surface.GetCurrentTexture(&surfaceTexture);

    auto backbufferView = surfaceTexture.texture.CreateView();

    wgpu::RenderPassColorAttachment attachment {
        .view = backbufferView,
        .loadOp = wgpu::LoadOp::Clear,
        .storeOp = wgpu::StoreOp::Store,
        .clearValue = {0.2, 0.2, 0.2, 1.},
    };

    wgpu::RenderPassDescriptor renderPass {
        .colorAttachmentCount = 1,
        .colorAttachments = &attachment,
        .depthStencilAttachment = depthManager.getDepthAttachment(),
    };

    auto pass = encoder.BeginRenderPass(&renderPass);
    pass.SetPipeline(planetRenderer.getPipeline());

    glm::mat4x4 M = projectionMatrix * V;
    planetRenderer.render(pass, device, cameraPos, M, winHeight);

    pass.SetPipeline(airplaneRenderer.getPipeline());
    airplaneRenderer.render(pass, device, cameraPos, selectedPlaneClick);

    pass.End();

    auto commands = encoder.Finish();
    device.GetQueue().Submit(1, &commands);
}

void Application::fetchPlanesOnDemand()
{
    Timer t("fetchPlanes");
    emscripten_fetch_attr_t attr;
    emscripten_fetch_attr_init(&attr);
    strcpy(attr.requestMethod, "GET");
    attr.attributes = EMSCRIPTEN_FETCH_LOAD_TO_MEMORY;
    attr.userData = this;
    attr.onsuccess = [](emscripten_fetch_t* fetch) {
        auto app = static_cast<Application*>(fetch->userData);
        const float* planeData = reinterpret_cast<const float*>(fetch->data);
        app->updatePlanes(planeData, fetch->numBytes);
        emscripten_fetch_close(fetch);
    };
    attr.onerror = [](emscripten_fetch_t* fetch) {
        std::cerr << "[Fetch Error] Data cannot be imported from API HTTP (status: " << fetch->status << ")\n";
        emscripten_fetch_close(fetch);
    };
    emscripten_fetch(&attr, "https://planes.sateli.win/api/planes");
}

void Application::fetchHistoryOnDemand(uint32_t icao)
{
    Timer t("fetchHistory");
    emscripten_fetch_attr_t attr;
    emscripten_fetch_attr_init(&attr);
    strcpy(attr.requestMethod, "GET");
    attr.attributes = EMSCRIPTEN_FETCH_LOAD_TO_MEMORY;
    attr.userData = this;
    attr.onsuccess = [](emscripten_fetch_t* fetch) {
        auto app = static_cast<Application*>(fetch->userData);
        const float* historyData = reinterpret_cast<const float*>(fetch->data);
        app->updateHistory(historyData, fetch->numBytes);
        emscripten_fetch_close(fetch);

    };
    attr.onerror = [](emscripten_fetch_t* fetch) {
        std::cerr << "[Fetch Error] History Data cannot be imported from API HTTP (status: " << fetch->status << ")\n";
        emscripten_fetch_close(fetch);
    };
    emscripten_fetch(&attr, ("https://planes.sateli.win/api/history/" + std::to_string(icao)).c_str());
}


void Application::updatePlanes(const float* data, int sizeInBytes)
{
    /* Full data layout
     | header - 12 bytes | airplane array | airport array |
    */
    uint32_t newBatchId = reinterpret_cast<const uint32_t*>(data)[0];
    if (newBatchId == lastBatchId)
    {
        std::cout << "[Fetch] No change detected. Retry in 3 seconds..." << std::endl;
        fetchCooldown = SHORT_FETCH_COOLDOWN;
        return;
    }

    lastBatchId = newBatchId;
    fetchCooldown = LONG_FETCH_COOLDOWN;
    airplaneRenderer.update(data, sizeInBytes);
    std::cout << "[Fetch] New data loaded. New fetch in 2 minutes..." << std::endl;
}

void Application::onResize(uint32_t width, uint32_t height)
{
    if (width == 0 || height == 0 || !device)
    {
        std::cout << "Resize failed!" << std::endl;
        return;
    }

    wgpu::SurfaceConfiguration config {
        .device = device,
        .format = surfaceFormat,
        .width = width,
        .height = height,
        .presentMode = wgpu::PresentMode::Fifo,
    };
    surface.Configure(&config);
    winHeight = height;
    winWidth = width;
    depthManager = DepthManager(DEPTH_TEXTURE_FORMAT, device, width, height);
    float aspect = static_cast<float>(width) / static_cast<float>(height);
    projectionMatrix = glm::perspective(FOV, aspect, 0.01f, 1000.0f);
}

void Application::processInput(float dt)
{
    // There has to be some minimum altitude because tile resolution is limited too
    // And the sphere is not perfectfly uniform so on 0 altitude tiles cannot be seen
    float h = cameraDistance - PLANET_RADIUS;
       
    if (glfwGetKey(window, GLFW_KEY_K) == GLFW_PRESS)
    {
        /*
        We assume that the speed of a camera should be proportional to the distance from the
        planet surface, so:

        v = K * h
        dh/h = K * h

        And by solving the equation
        h = e^(Kt) * h0
        */ 
        h *= glm::exp(-ZOOM_FACTOR * dt);
    }
        
    if (glfwGetKey(window, GLFW_KEY_L) == GLFW_PRESS)
    {
        h *= glm::exp(ZOOM_FACTOR * dt);
    }

    h = glm::clamp(h, 0.0f, MAX_ALTITUDE);
    cameraDistance = PLANET_RADIUS + h;

    float rotFactor = glm::clamp(h / PLANET_RADIUS, 0.0002f, 1.0f);
    float rotSpeed = CAMERA_SPEED * dt * rotFactor;

    if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS)
    {
        yaw += rotSpeed;
    }
        
    if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS)
    {
        yaw -= rotSpeed;
    }
        
    if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS)
    {
        pitch += rotSpeed;
    }
        
    if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS)
    {
        pitch -= rotSpeed;
    }
        
    pitch = glm::clamp(pitch, -MAX_PITCH, MAX_PITCH);
    updateCameraPosition();
}

void Application::updateCameraPosition()
{
    float x = cameraDistance * cos(pitch) * cos(yaw);
    float y = cameraDistance * sin(pitch);
    float z = cameraDistance * cos(pitch) * sin(yaw);
    cameraPos = glm::vec3(x, y, z);
}