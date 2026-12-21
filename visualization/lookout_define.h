#pragma once
#include <glm/glm.hpp>
#include "webgpu/webgpu_cpp.h"
#include <cstdint>

constexpr float PI = 3.14159265358979323846f;
constexpr uint32_t WIN_WIDTH = 512;
constexpr uint32_t WIN_HEIGHT = 512;
constexpr wgpu::TextureFormat DEPTH_TEXTURE_FORMAT = wgpu::TextureFormat::Depth24Plus;

constexpr float CAMERA_SPEED = 1.0f;
constexpr glm::vec3 CAMERA_UP {0.0f, 1.0f, 0.0f};
constexpr glm::vec3 CENTER_POINT {0.0f, 0.0f, 0.0f};
constexpr float FOV = 1.047198f;
constexpr uint32_t MAX_PLANES = 30000;
constexpr float LONG_FETCH_COOLDOWN = 122.0f;
constexpr float SHORT_FETCH_COOLDOWN = 3.0f;
constexpr uint32_t HEADER_OFFSET = 12;
constexpr float PLANET_RADIUS = 100.0f;
constexpr float ROTATION_SPEED = PI / 2.0f;
constexpr float MAX_PITCH = PI / 2.0f - 0.01f;
constexpr float ORBIT_RADIUS = 100.0f;
constexpr float REAL_EARTH_RADIUS_METERS = 6'371'000.0f;
constexpr glm::vec3 WORLD_NORTH {0.0f, 1.0f, 0.0f};

constexpr uint32_t RESOLUTION = 33;
constexpr uint32_t MAX_TILES = 256;
constexpr uint32_t TEX_SIZE = 256;
constexpr uint32_t TEST_ZOOM = 5;
constexpr uint32_t TILES_PER_SIDE = 1u << TEST_ZOOM;

constexpr double DIVIDE_THRESHOLD = 1.2;
constexpr double MERGE_THRESHOLD = 0.9;

constexpr uint32_t MIN_ZOOM = 3;
constexpr uint32_t MAX_ZOOM = 13;

constexpr float ZOOM_FACTOR = 1.3f;
constexpr float MAX_ALTITUDE = 500.0f;

constexpr uint32_t MAX_NODES = 30000;

constexpr uint32_t FACE_COUNT = 6;

constexpr std::array<glm::dvec3, 6> FACE_UP = {
    glm::dvec3(0, 1, 0),   // Top
    glm::dvec3(0, -1, 0),  // Bottom
    glm::dvec3(1, 0, 0),   // Right
    glm::dvec3(-1, 0, 0),  // Left
    glm::dvec3(0, 0, 1),   // Front
    glm::dvec3(0, 0, -1)   // Back
};

constexpr float PLANE_IMAGE_SIZE = 24.0f;

constexpr float APP_CLOCK_TICKS_PER_SECOND = 1000.0f;