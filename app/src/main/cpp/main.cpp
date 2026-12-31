#include <android/log.h>
#include <android/asset_manager.h>
#include <android/native_window.h>
#include <jni.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl32.h>

#include "game-activity/native_app_glue/android_native_app_glue.h"
#include "AssetLoader.h"
#include "AudioEngine.h"
#include "StreamingMp3.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <fcntl.h>
#include <string>
#include <thread>
#include <unistd.h>
#include <utility>
#include <vector>

#define LOG_TAG "NeonDrift"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGW(...) __android_log_print(ANDROID_LOG_WARN, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

namespace {
constexpr float kPi = 3.14159265358979323846f;

std::atomic<float> gThrottle{0.0f};
std::atomic<float> gReverse{0.0f};
std::atomic<float> gSteering{0.0f};
std::atomic<float> gHandbrake{0.0f};
std::atomic<int> gSelectedCarIndex{5};
std::atomic<int> gVehiclePaintIndex{0};
std::atomic<int> gVehicleWheelIndex{0};
std::atomic<int> gVehicleNeonIndex{0};
std::atomic<int> gEngineUpgradeLevel{0};
std::atomic<int> gGripUpgradeLevel{0};
std::atomic<int> gSelectedMapIndex{1}; // 0=flat, 1=race circuit, 2=procedural city.
std::atomic<int> gSelectedDriveMode{0}; // 0=free roam, 1=60-second time attack, 2=drift score.
std::atomic<int> gHudDriftScore{0}, gHudDriftCombo{1}, gHudSpeedKph{0};
std::atomic<std::int64_t> gHudModeElapsedMillis{0};
std::atomic<bool> gHudTimeAttackComplete{false};
std::atomic<float> gMusicVolume{0.72f}, gGameVolume{0.88f};
std::atomic<float> gCameraOffsetX{0.0f}, gCameraOffsetZ{0.0f};
std::atomic<bool> gUserPaused{false}, gFxaaEnabled{true}, gMsaaEnabled{false};
std::atomic<int> gShadowQuality{1}; // Low=0, Medium=1, High=2.
std::atomic<bool> gSgsrEnabled{false}; // Vendor SGSR request; portable GSR1 is the fallback.
struct CarHandling { float acceleration, maxSpeed, steering, grip, mass, braking; };
constexpr std::array<CarHandling, 25> kCarHandling = {{
 {9.6f,25.0f,.43f,.90f,1.25f,18.0f},{7.6f,21.0f,.34f,.72f,1.55f,15.0f},
 {8.4f,23.0f,.38f,.78f,1.38f,16.0f},{7.2f,20.0f,.31f,.68f,1.85f,14.0f},
 {6.8f,18.0f,.29f,.62f,2.00f,13.0f},{11.6f,33.0f,.55f,1.04f,.96f,21.0f},
 {12.8f,29.0f,.64f,1.10f,.68f,19.0f},{12.4f,28.0f,.62f,1.08f,.70f,19.0f},
 {12.6f,30.0f,.66f,1.12f,.67f,19.0f},{12.2f,29.0f,.61f,1.06f,.71f,19.0f},
 {12.5f,30.0f,.65f,1.11f,.68f,19.0f},{10.4f,29.0f,.48f,.98f,1.08f,20.0f},
 {13.4f,37.0f,.60f,1.05f,.90f,22.0f},{12.9f,35.0f,.59f,1.04f,.93f,22.0f},
 {11.3f,31.0f,.51f,1.00f,1.02f,21.0f},{9.5f,26.0f,.44f,.93f,1.20f,18.0f},
 {9.4f,27.0f,.42f,.95f,1.42f,18.0f},{9.1f,25.0f,.41f,.91f,1.38f,17.0f},
 {9.0f,25.0f,.44f,.91f,1.22f,18.0f},{7.7f,22.0f,.33f,.72f,1.55f,15.0f},
 {7.0f,19.0f,.30f,.66f,1.82f,14.0f},{7.2f,20.0f,.32f,.70f,1.72f,14.0f},
 {7.4f,21.0f,.33f,.72f,1.68f,15.0f},{7.1f,20.0f,.32f,.69f,1.76f,14.0f},
 {8.0f,23.0f,.37f,.80f,1.42f,16.0f}
}};

constexpr std::array<const char*, 25> kCarModelNames = {
    "ambulance", "delivery-flat", "delivery", "firetruck", "garbage-truck",
    "hatchback-sports", "kart-oobi", "kart-oodi", "kart-ooli", "kart-oopi",
    "kart-oozi", "police", "race-future", "race", "sedan-sports", "sedan",
    "suv-luxury", "suv", "taxi", "tractor-police", "tractor-shovel",
    "tractor", "truck-flat", "truck", "van"
};

std::string carAssetPath(int index) {
    const int safeIndex = std::max(0, std::min(
        static_cast<int>(kCarModelNames.size()) - 1, index));
    return std::string("models/cars/") + kCarModelNames[safeIndex] + ".glb";
}

std::string gStartupStagePath;

void writeStartupStage(const char* stage) {
    if (gStartupStagePath.empty() || stage == nullptr) return;
    const int fd = open(gStartupStagePath.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) return;
    const std::size_t length = std::strlen(stage);
    const char newline = '\n';
    (void)write(fd, stage, length);
    (void)write(fd, &newline, 1);
    (void)fsync(fd);
    (void)close(fd);
}

struct EglState {
    EGLDisplay display = EGL_NO_DISPLAY;
    EGLSurface surface = EGL_NO_SURFACE;
    EGLContext context = EGL_NO_CONTEXT;
};

struct VehicleState {
    float x = 0.0f;
    float z = 0.0f;
    float yaw = 0.0f;
    // Body yaw is independent from the world-space velocity vector.
    float speed = 0.0f; // Signed longitudinal speed; negative means reverse.
    float velocityX = 0.0f, velocityZ = 0.0f;
    float driftAngle = 0.0f;
    float bodyRoll = 0.0f;
    float skidAmount = 0.0f;
    float steerAngle = 0.0f;
    std::array<float, 4> wheelSpin{};
};

constexpr std::size_t kParticleCount = 256;
constexpr std::size_t kSkidMarkCount = 1024;

struct GpuParticle {
    float positionLife[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    float velocitySize[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    // x = effect type (0 smoke, 1 spark, 2 tire dust), y = stable visual variation.
    float effectData[4] = {0.0f, 0.0f, 0.0f, 0.0f};
};

struct SkidMark {
    float startX = 0.0f;
    float startZ = 0.0f;
    float endX = 0.0f;
    float endZ = 0.0f;
    float age = 99.0f;
};

struct MarkVertex {
    float position[3];
    float alpha;
};

struct RoadTriangleXZ {
    float ax = 0.0f, az = 0.0f;
    float bx = 0.0f, bz = 0.0f;
    float cx = 0.0f, cz = 0.0f;
    float minX = 0.0f, maxX = 0.0f;
    float minZ = 0.0f, maxZ = 0.0f;
};

struct StaticCollisionBox {
    float x = 0.0f, z = 0.0f;
    float halfX = 1.0f, halfZ = 1.0f;
};

struct VehicleFootprint {
    float minX = -0.65f, maxX = 0.65f;
    float minZ = -1.45f, maxZ = 1.45f;
    float collisionRadius = 1.60f;
};

struct PlacedModel {
    ModelAsset asset;
    float transform[16] = {
        1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1
    };
};

struct SceneGpuModel {
    GLuint vertexBuffer = 0;
    GLuint indexBuffer = 0;
    GLuint texture = 0;
};

struct RendererState {
    GLuint program = 0;
    GLuint vertexBuffer = 0;
    GLuint indexBuffer = 0;
    GLuint texture = 0;
    GLuint trackVertexBuffer = 0, trackIndexBuffer = 0, trackTexture = 0;
    std::vector<SceneGpuModel> mapObjectGpu;
    GLuint groundVertexBuffer = 0;
    GLuint groundIndexBuffer = 0;
    GLuint particleBuffer = 0;
    GLuint particleComputeProgram = 0;
    GLuint particleDrawProgram = 0;
    GLint particleVpLocation = -1;
    GLint particleDeltaLocation = -1;
    bool computeParticles = false;
    bool supportsEs32 = false;
    GLuint skidMarkBuffer = 0;
    std::size_t skidMarkVertexCount = 0;
    GLuint proceduralBuffer = 0;
    std::size_t proceduralVertexCount = 0;
    GLuint markProgram = 0;
    GLint markVpLocation = -1;
    GLint markColorLocation = -1;
    GLint viewProjectionLocation = -1;
    GLint modelLocation = -1;
    GLint hasTextureLocation = -1;
    GLint tintLocation = -1;
    GLint playerPaintLocation = -1;
    GLint playerPaintMixLocation = -1;
    GLint playerWheelLocation = -1;
    GLint playerWheelMixLocation = -1;
    GLint samplerLocation = -1;
    GLint floorModeLocation = -1;
    GLuint sceneFramebuffer = 0, sceneColorTexture = 0, sceneDepthBuffer = 0;
    GLuint msaaFramebuffer = 0, msaaColorBuffer = 0, msaaDepthBuffer = 0;
    GLuint fxaaProgram = 0, fxaaVertexBuffer = 0;
    GLint fxaaTextureLocation = -1, fxaaTexelSizeLocation = -1;
    GLuint gsrProgram = 0;
    GLint gsrTextureLocation = -1, gsrTexelSizeLocation = -1;
    GLint gsrSharpnessLocation = -1, gsrFxaaLocation = -1;
    GLint cameraPositionLocation = -1, metallicLocation = -1, roughnessLocation = -1;
    int frameWidth = 0, frameHeight = 0, renderWidth = 0, renderHeight = 0;
    float frameRenderScale = 1.0f;
    bool isPowerVR = false, isAdreno = false;
    bool msaaActive = false, frameMsaaRequested = false;
    bool ready = false;
};

struct EngineState {
    EglState egl;
    RendererState renderer;
    bool hasWindow = false;
    bool paused = true;
    ModelAsset playerCar;
    ModelAsset trackMap;
    bool trackMapLoaded = false;
    float trackScale = 1.0f;
    float trackCenterX = 0.0f, trackBaseY = 0.0f, trackCenterZ = 0.0f;
    std::vector<RoadTriangleXZ> roadSurface;
    std::vector<PlacedModel> mapObjects;
    std::vector<StaticCollisionBox> mapCollisionBoxes;
    VehicleFootprint vehicleFootprint;
    int selectedMapIndex = 1;
    int selectedDriveMode = 0;
    float modeElapsedSeconds = 0.0f;
    float comboBuildSeconds = 0.0f;
    float comboGraceSeconds = 0.0f;
    float scoreFraction = 0.0f;
    int driftScore = 0;
    int driftCombo = 1;
    bool modeRunStarted = false;
    bool timeAttackComplete = false;
    float arenaMinX = -84.0f, arenaMaxX = 84.0f;
    float arenaMinZ = -84.0f, arenaMaxZ = 84.0f;
    std::array<float, 2> rearWheelLocalX{{-0.52f, 0.52f}};
    std::array<float, 2> rearWheelLocalZ{{-0.72f, -0.72f}};
    std::array<float, 2> previousRearWheelX{};
    std::array<float, 2> previousRearWheelZ{};
    std::array<bool, 2> rearWheelHistoryValid{};
    int selectedCarIndex = 5;
    VehicleState vehicle;
    // Spring rig; world Y is locked so the 2.5D pitch cannot be dragged.
    float cameraX = 0.0f, cameraY = 15.5f, cameraZ = -10.0f;
    float cameraVelocityX = 0.0f, cameraVelocityZ = 0.0f;
    float cameraRollRadians = 0.0f, cameraFovDegrees = 42.0f;
    bool cameraInitialized = false;
    float physicsAccumulator = 0.0f;
    // Anti-stuck recovery remembers a safe point, away from the rails.
    float lastSafeX = 0.0f, lastSafeZ = 0.0f;
    float blockedSeconds = 0.0f, respawnElapsed = 0.0f;
    float respawnStartX = 0.0f, respawnStartZ = 0.0f;
    bool respawning = false;
    // Empty in current single-player-car mode; supports future traffic actors.
    std::vector<VehicleState> trafficVehicles;
    std::array<GpuParticle, kParticleCount> particles{};
    std::array<bool, kParticleCount> particleDirty{};
    std::size_t nextParticle = 0;
    float particleEmitTimer = 0.0f;
    std::array<SkidMark, kSkidMarkCount> skidMarks{};
    std::vector<MarkVertex> markVertices;
    std::size_t nextSkidMark = 0;
    float skidEmitTimer = 0.0f;
    float frameDeltaSeconds = 0.0f;
    std::array<AudioClip, 6> engineLayers;
    AudioClip tireSkid;
    AudioEngine audio;
    StreamingMp3 menuMusic;
    StreamingMp3 driftMusic;
    std::array<StreamingMp3, 7> raceCues;
};

void publishDriveModeTelemetry(const EngineState& engine) {
    gHudDriftScore.store(engine.driftScore, std::memory_order_relaxed);
    gHudDriftCombo.store(engine.driftCombo, std::memory_order_relaxed);
    gHudSpeedKph.store(static_cast<int>(std::lround(
        std::abs(engine.vehicle.speed) * 3.6f)), std::memory_order_relaxed);
    gHudModeElapsedMillis.store(static_cast<std::int64_t>(std::lround(
        engine.modeElapsedSeconds * 1000.0f)), std::memory_order_relaxed);
    gHudTimeAttackComplete.store(engine.timeAttackComplete, std::memory_order_relaxed);
}

void resetDriveModeSession(EngineState& engine, int mode) {
    engine.selectedDriveMode = std::clamp(mode, 0, 2);
    engine.modeElapsedSeconds = 0.0f;
    engine.comboBuildSeconds = 0.0f;
    engine.comboGraceSeconds = 0.0f;
    engine.scoreFraction = 0.0f;
    engine.driftScore = 0;
    engine.driftCombo = 1;
    engine.modeRunStarted = false;
    engine.timeAttackComplete = false;
    publishDriveModeTelemetry(engine);
}

struct Vec3 {
    float x;
    float y;
    float z;
};

Vec3 subtract(const Vec3& a, const Vec3& b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
Vec3 cross(const Vec3& a, const Vec3& b) {
    return {a.y*b.z - a.z*b.y, a.z*b.x - a.x*b.z, a.x*b.y - a.y*b.x};
}
float dot(const Vec3& a, const Vec3& b) {
    return a.x*b.x + a.y*b.y + a.z*b.z;
}
Vec3 normalized(const Vec3& value) {
    const float length = std::sqrt(dot(value, value));
    if (length < 0.00001f) return {0.0f, 1.0f, 0.0f};
    return {value.x / length, value.y / length, value.z / length};
}

void mat4Identity(float output[16]) {
    std::fill(output, output + 16, 0.0f);
    output[0] = output[5] = output[10] = output[15] = 1.0f;
}

void mat4Multiply(const float a[16], const float b[16], float output[16]) {
    float result[16]{};
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            for (int k = 0; k < 4; ++k) {
                result[column * 4 + row] +=
                    a[k * 4 + row] * b[column * 4 + k];
            }
        }
    }
    std::copy(result, result + 16, output);
}

void mat4Translation(float x, float y, float z, float output[16]) {
    mat4Identity(output);
    output[12] = x;
    output[13] = y;
    output[14] = z;
}
void mat4Scale(float scale, float output[16]) {
    mat4Identity(output);
    output[0] = output[5] = output[10] = scale;
}

void mat4RotationY(float angle, float output[16]) {
    mat4Identity(output);
    const float c = std::cos(angle), s = std::sin(angle);
    output[0] = c; output[2] = -s; output[8] = s; output[10] = c;
}
void mat4RotationX(float angle, float output[16]) {
    mat4Identity(output);
    const float c = std::cos(angle), s = std::sin(angle);
    output[5] = c; output[6] = s; output[9] = -s; output[10] = c;
}
void mat4RotationZ(float angle, float output[16]) {
    mat4Identity(output);
    const float c = std::cos(angle), s = std::sin(angle);
    output[0] = c; output[1] = s; output[4] = -s; output[5] = c;
}

// Runtime tuning values: world-unit distances, radians for angles, seconds for time.
namespace tuning {
constexpr float kFixedPhysicsStep = 1.0f / 60.0f;
constexpr int kMaxPhysicsStepsPerFrame = 12;
constexpr float kMaxFrameDelta = 0.20f;
constexpr float kCameraHeight = 8.8f;               // 2.5D camera after course normalization.
constexpr float kCameraFollowDistance = 13.5f;      // More trailing room behind the vehicle.
constexpr float kCameraLookAhead = 2.8f;
constexpr float kCameraSpeedLookAhead = 2.0f;
constexpr float kCameraLagSeconds = 0.055f;         // Less velocity-induced camera swing.
constexpr float kCameraSpringStrength = 17.0f;      // Softer follow response.
constexpr float kCameraDampingRatio = 1.08f;        // Extra damping reduces twitching.
constexpr float kCameraRollMaxRadians = 2.8f * kPi / 180.0f;
constexpr float kCameraRollDamping = 6.0f;
constexpr float kCameraBaseFov = 42.0f;
constexpr float kCameraSpeedFov = 6.0f;
constexpr float kCameraFovDamping = 4.5f;
constexpr float kCollisionStepDistance = 0.20f;     // Smaller protects thin barriers.
constexpr float kVehicleCollisionRadius = 1.45f;
constexpr float kArenaHalfExtent = 84.0f;
constexpr float kStuckSpeedThreshold = 2.0f;
constexpr float kStuckThrottleThreshold = 0.55f;
constexpr float kStuckCollisionSeconds = 1.35f;
constexpr float kRespawnDuration = 0.70f;
} // namespace tuning

void mat4Perspective(float fovRadians, float aspect,
                     float nearPlane, float farPlane, float output[16]) {
    std::fill(output, output + 16, 0.0f);
    const float f = 1.0f / std::tan(fovRadians * 0.5f);
    output[0] = f / std::max(0.01f, aspect);
    output[5] = f;
    output[10] = (farPlane + nearPlane) / (nearPlane - farPlane);
    output[11] = -1.0f;
    output[14] = (2.0f * farPlane * nearPlane) / (nearPlane - farPlane);
}

// Derive world X/Z bounds from all transformed vertices in the loaded map.
bool calculateModelBoundsXZ(const ModelAsset& model,
                            float& minX, float& maxX,
                            float& minZ, float& maxZ) {
    bool found = false;
    minX = minZ = std::numeric_limits<float>::max();
    maxX = maxZ = std::numeric_limits<float>::lowest();
    for (const ModelPart& part : model.parts) {
        const std::size_t begin = std::min<std::size_t>(part.firstIndex, model.indices.size());
        const std::size_t end = std::min<std::size_t>(
            model.indices.size(), begin + static_cast<std::size_t>(part.indexCount));
        for (std::size_t i = begin; i < end; ++i) {
            const std::uint32_t index = model.indices[i];
            if (index >= model.vertices.size()) continue;
            const ModelVertex& v = model.vertices[index];
            const float x = part.nodeTransform[0] * v.position[0] +
                            part.nodeTransform[4] * v.position[1] +
                            part.nodeTransform[8] * v.position[2] + part.nodeTransform[12];
            const float z = part.nodeTransform[2] * v.position[0] +
                            part.nodeTransform[6] * v.position[1] +
                            part.nodeTransform[10] * v.position[2] + part.nodeTransform[14];
            if (!std::isfinite(x) || !std::isfinite(z)) continue;
            minX = std::min(minX, x); maxX = std::max(maxX, x);
            minZ = std::min(minZ, z); maxZ = std::max(maxZ, z);
            found = true;
        }
    }
    return found && maxX - minX > 4.0f && maxZ - minZ > 4.0f;
}

bool pointInRoadTriangle(const RoadTriangleXZ& triangle, float x, float z) {
    if (x < triangle.minX - 0.02f || x > triangle.maxX + 0.02f ||
        z < triangle.minZ - 0.02f || z > triangle.maxZ + 0.02f) return false;
    const float v0x = triangle.cx - triangle.ax, v0z = triangle.cz - triangle.az;
    const float v1x = triangle.bx - triangle.ax, v1z = triangle.bz - triangle.az;
    const float v2x = x - triangle.ax, v2z = z - triangle.az;
    const float d00 = v0x * v0x + v0z * v0z, d01 = v0x * v1x + v0z * v1z;
    const float d02 = v0x * v2x + v0z * v2z, d11 = v1x * v1x + v1z * v1z;
    const float d12 = v1x * v2x + v1z * v2z;
    const float denominator = d00 * d11 - d01 * d01;
    if (std::abs(denominator) < 0.000001f) return false;
    const float u = (d11 * d02 - d01 * d12) / denominator;
    const float v = (d00 * d12 - d01 * d02) / denominator;
    return u >= -0.001f && v >= -0.001f && u + v <= 1.001f;
}

bool pointOnRoad(const EngineState& engine, float x, float z) {
    for (const RoadTriangleXZ& triangle : engine.roadSurface)
        if (pointInRoadTriangle(triangle, x, z)) return true;
    return false;
}

bool vehicleFootprintOnRoad(const EngineState& engine, float x, float z, float yaw) {
    const VehicleFootprint& footprint = engine.vehicleFootprint;
    const float centerX = (footprint.minX + footprint.maxX) * 0.5f;
    const float centerZ = (footprint.minZ + footprint.maxZ) * 0.5f;
    const float c = std::cos(yaw), s = std::sin(yaw);
    const float points[9][2] = {
        {centerX, centerZ},
        {footprint.minX, footprint.minZ}, {footprint.maxX, footprint.minZ},
        {footprint.minX, footprint.maxZ}, {footprint.maxX, footprint.maxZ},
        {centerX, footprint.minZ}, {centerX, footprint.maxZ},
        {footprint.minX, centerZ}, {footprint.maxX, centerZ}
    };
    for (const auto& point : points) {
        const float worldX = x + c * point[0] + s * point[1];
        const float worldZ = z - s * point[0] + c * point[1];
        if (!pointOnRoad(engine, worldX, worldZ)) return false;
    }
    return true;
}

bool calculateVehicleFootprint(const ModelAsset& model, VehicleFootprint& output) {
    float minX = std::numeric_limits<float>::max();
    float maxX = std::numeric_limits<float>::lowest();
    float minZ = std::numeric_limits<float>::max();
    float maxZ = std::numeric_limits<float>::lowest();
    bool found = false;
    for (const ModelPart& part : model.parts) {
        const std::size_t begin = std::min<std::size_t>(
            part.firstIndex, model.indices.size());
        const std::size_t end = std::min<std::size_t>(
            model.indices.size(),
            begin + static_cast<std::size_t>(part.indexCount));
        for (std::size_t i = begin; i < end; ++i) {
            const std::uint32_t index = model.indices[i];
            if (index >= model.vertices.size()) continue;
            const ModelVertex& vertex = model.vertices[index];
            const float* m = part.nodeTransform;
            const float x = m[0] * vertex.position[0] +
                            m[4] * vertex.position[1] +
                            m[8] * vertex.position[2] + m[12];
            const float z = m[2] * vertex.position[0] +
                            m[6] * vertex.position[1] +
                            m[10] * vertex.position[2] + m[14];
            if (!std::isfinite(x) || !std::isfinite(z)) continue;
            minX = std::min(minX, x); maxX = std::max(maxX, x);
            minZ = std::min(minZ, z); maxZ = std::max(maxZ, z);
            found = true;
        }
    }
    if (!found || maxX - minX < 0.5f || maxZ - minZ < 0.5f) return false;
    constexpr float kCollisionMargin = 0.055f;
    output.minX = minX - kCollisionMargin;
    output.maxX = maxX + kCollisionMargin;
    output.minZ = minZ - kCollisionMargin;
    output.maxZ = maxZ + kCollisionMargin;
    const float halfX = (output.maxX - output.minX) * 0.5f;
    const float halfZ = (output.maxZ - output.minZ) * 0.5f;
    output.collisionRadius = std::sqrt(halfX * halfX + halfZ * halfZ);
    return true;
}

bool vehicleIntersectsStaticBox(const EngineState& engine,
                                float x, float z, float yaw,
                                const StaticCollisionBox& obstacle) {
    const VehicleFootprint& footprint = engine.vehicleFootprint;
    const float c = std::cos(yaw), s = std::sin(yaw);
    const float corners[4][2] = {
        {footprint.minX, footprint.minZ}, {footprint.maxX, footprint.minZ},
        {footprint.minX, footprint.maxZ}, {footprint.maxX, footprint.maxZ}
    };
    float minX = std::numeric_limits<float>::max();
    float maxX = std::numeric_limits<float>::lowest();
    float minZ = std::numeric_limits<float>::max();
    float maxZ = std::numeric_limits<float>::lowest();
    for (const auto& corner : corners) {
        const float wx = x + c * corner[0] + s * corner[1];
        const float wz = z - s * corner[0] + c * corner[1];
        minX = std::min(minX, wx); maxX = std::max(maxX, wx);
        minZ = std::min(minZ, wz); maxZ = std::max(maxZ, wz);
    }
    return maxX >= obstacle.x - obstacle.halfX &&
           minX <= obstacle.x + obstacle.halfX &&
           maxZ >= obstacle.z - obstacle.halfZ &&
           minZ <= obstacle.z + obstacle.halfZ;
}

void buildRoadSurfaceCollision(EngineState& engine) {
    engine.roadSurface.clear();
    for (const ModelPart& part : engine.trackMap.parts) {
        const std::size_t begin = std::min<std::size_t>(
            part.firstIndex, engine.trackMap.indices.size());
        const std::size_t end = std::min<std::size_t>(
            engine.trackMap.indices.size(),
            begin + static_cast<std::size_t>(part.indexCount));
        for (std::size_t i = begin; i + 2 < end; i += 3) {
            const std::uint32_t ia = engine.trackMap.indices[i];
            const std::uint32_t ib = engine.trackMap.indices[i + 1];
            const std::uint32_t ic = engine.trackMap.indices[i + 2];
            if (ia >= engine.trackMap.vertices.size() ||
                ib >= engine.trackMap.vertices.size() ||
                ic >= engine.trackMap.vertices.size()) continue;
            const auto convert = [&part, &engine](const ModelVertex& vertex) {
                const float* p = vertex.position;
                const float wx = part.nodeTransform[0] * p[0] +
                    part.nodeTransform[4] * p[1] + part.nodeTransform[8] * p[2] +
                    part.nodeTransform[12];
                const float wy = part.nodeTransform[1] * p[0] +
                    part.nodeTransform[5] * p[1] + part.nodeTransform[9] * p[2] +
                    part.nodeTransform[13];
                const float wz = part.nodeTransform[2] * p[0] +
                    part.nodeTransform[6] * p[1] + part.nodeTransform[10] * p[2] +
                    part.nodeTransform[14];
                return Vec3{(wx - engine.trackCenterX) * engine.trackScale,
                            (wy - engine.trackBaseY) * engine.trackScale,
                            (wz - engine.trackCenterZ) * engine.trackScale};
            };
            const Vec3 a = convert(engine.trackMap.vertices[ia]);
            const Vec3 b = convert(engine.trackMap.vertices[ib]);
            const Vec3 c = convert(engine.trackMap.vertices[ic]);
            const Vec3 normal = cross(subtract(b, a), subtract(c, a));
            const float normalLength = std::sqrt(dot(normal, normal));
            const float averageHeight = (a.y + b.y + c.y) / 3.0f;
            // Keep walkable upward-facing surfaces; discard vertical rails/undersides.
            if (normalLength < 0.00001f || normal.y / normalLength < 0.68f ||
                averageHeight < 0.015f || averageHeight > 3.0f) continue;
            RoadTriangleXZ t{};
            t.ax = a.x; t.az = a.z; t.bx = b.x; t.bz = b.z; t.cx = c.x; t.cz = c.z;
            t.minX = std::min({a.x, b.x, c.x}); t.maxX = std::max({a.x, b.x, c.x});
            t.minZ = std::min({a.z, b.z, c.z}); t.maxZ = std::max({a.z, b.z, c.z});
            engine.roadSurface.push_back(t);
        }
    }
    LOGI("Race road collision mesh: %zu walkable triangles", engine.roadSurface.size());
}

void addSceneObject(EngineState& engine, AAssetManager* assets, const char* path,
                    float x, float z, float yaw, float scale, bool solid = false) {
    ModelAsset model;
    if (!loadGlbModel(assets, path, model)) {
        LOGW("Optional city prop unavailable: %s", path);
        return;
    }
    float translation[16], rotation[16], scaleMatrix[16], rotateScale[16];
    mat4Translation(x, 0.0f, z, translation);
    mat4RotationY(yaw, rotation);
    mat4Scale(scale, scaleMatrix);
    mat4Multiply(rotation, scaleMatrix, rotateScale);
    PlacedModel placed;
    placed.asset = std::move(model);
    mat4Multiply(translation, rotateScale, placed.transform);

    if (solid) {
        float minX = std::numeric_limits<float>::max();
        float maxX = std::numeric_limits<float>::lowest();
        float minZ = std::numeric_limits<float>::max();
        float maxZ = std::numeric_limits<float>::lowest();
        bool found = false;
        for (const ModelPart& part : placed.asset.parts) {
            const std::size_t begin = std::min<std::size_t>(
                part.firstIndex, placed.asset.indices.size());
            const std::size_t end = std::min<std::size_t>(
                placed.asset.indices.size(),
                begin + static_cast<std::size_t>(part.indexCount));
            float modelTransform[16];
            mat4Multiply(placed.transform, part.nodeTransform, modelTransform);
            for (std::size_t i = begin; i < end; ++i) {
                const std::uint32_t index = placed.asset.indices[i];
                if (index >= placed.asset.vertices.size()) continue;
                const ModelVertex& vertex = placed.asset.vertices[index];
                const float px = modelTransform[0] * vertex.position[0] +
                                 modelTransform[4] * vertex.position[1] +
                                 modelTransform[8] * vertex.position[2] +
                                 modelTransform[12];
                const float pz = modelTransform[2] * vertex.position[0] +
                                 modelTransform[6] * vertex.position[1] +
                                 modelTransform[10] * vertex.position[2] +
                                 modelTransform[14];
                minX = std::min(minX, px); maxX = std::max(maxX, px);
                minZ = std::min(minZ, pz); maxZ = std::max(maxZ, pz);
                found = true;
            }
        }
        if (found) {
            constexpr float kPropCollisionMargin = 0.08f;
            engine.mapCollisionBoxes.push_back({
                (minX + maxX) * 0.5f, (minZ + maxZ) * 0.5f,
                std::max(0.12f, (maxX - minX) * 0.5f + kPropCollisionMargin),
                std::max(0.12f, (maxZ - minZ) * 0.5f + kPropCollisionMargin)
            });
        }
    }
    engine.mapObjects.push_back(std::move(placed));
}

void loadMapSelection(EngineState& engine, AAssetManager* assets, int mapIndex) {
    engine.selectedMapIndex = std::clamp(mapIndex, 0, 2);
    engine.trackMap = ModelAsset{};
    engine.trackMapLoaded = false;
    engine.roadSurface.clear();
    engine.mapObjects.clear();
    engine.mapCollisionBoxes.clear();
    engine.trackScale = 1.0f;
    engine.trackCenterX = engine.trackBaseY = engine.trackCenterZ = 0.0f;

    if (engine.selectedMapIndex == 1) {
        engine.trackMapLoaded = loadGlbModel(assets, "low_poly_race_track.glb",
                                             engine.trackMap);
        if (engine.trackMapLoaded) {
            auto& parts = engine.trackMap.parts;
            parts.erase(std::remove_if(parts.begin(), parts.end(),
                [](const ModelPart& part) {
                    return part.name.find("TRII9") == std::string::npos;
                }), parts.end());
            float minX = 0.0f, maxX = 0.0f, minZ = 0.0f, maxZ = 0.0f;
            if (!parts.empty() &&
                calculateModelBoundsXZ(engine.trackMap, minX, maxX, minZ, maxZ)) {
                const ModelPart& course = parts.front();
                const float importedScale = std::sqrt(
                    course.nodeTransform[0] * course.nodeTransform[0] +
                    course.nodeTransform[1] * course.nodeTransform[1] +
                    course.nodeTransform[2] * course.nodeTransform[2]);
                if (importedScale > 0.001f) {
                    engine.trackScale = 1.0f / importedScale;
                    engine.trackCenterX = (minX + maxX) * 0.5f;
                    engine.trackCenterZ = (minZ + maxZ) * 0.5f;
                    engine.trackBaseY = course.nodeTransform[13];
                    engine.arenaMinX = (minX - engine.trackCenterX) * engine.trackScale;
                    engine.arenaMaxX = (maxX - engine.trackCenterX) * engine.trackScale;
                    engine.arenaMinZ = (minZ - engine.trackCenterZ) * engine.trackScale;
                    engine.arenaMaxZ = (maxZ - engine.trackCenterZ) * engine.trackScale;
                    buildRoadSurfaceCollision(engine);
                    // The imported start straight runs along world +X.
                    engine.vehicle.x = -2.10f;
                    engine.vehicle.z = 1.00f;
                    engine.vehicle.yaw = kPi * 0.5f;
                    if (!vehicleFootprintOnRoad(engine, engine.vehicle.x,
                                                engine.vehicle.z, engine.vehicle.yaw)) {
                        bool foundOrientation = false;
                        for (int direction = 0; direction < 16 && !foundOrientation; ++direction) {
                            const float yaw = static_cast<float>(direction) *
                                              (2.0f * kPi / 16.0f);
                            if (vehicleFootprintOnRoad(engine, -2.10f, 1.00f, yaw)) {
                                engine.vehicle.yaw = yaw;
                                foundOrientation = true;
                            }
                        }
                        if (!foundOrientation)
                            LOGW("Race spawn footprint did not validate for the selected car");
                    }
                    LOGI("Race track normalized: scale=%.4f bounds X[%.2f, %.2f] Z[%.2f, %.2f] spawn=(%.2f, %.2f, %.2f)",
                         engine.trackScale, engine.arenaMinX, engine.arenaMaxX,
                         engine.arenaMinZ, engine.arenaMaxZ, engine.vehicle.x,
                         engine.vehicle.z, engine.vehicle.yaw);
                } else {
                    engine.trackMapLoaded = false;
                }
            } else {
                engine.trackMapLoaded = false;
            }
        }
        if (!engine.trackMapLoaded) {
            engine.roadSurface.clear();
            engine.arenaMinX = -84.0f; engine.arenaMaxX = 84.0f;
            engine.arenaMinZ = -84.0f; engine.arenaMaxZ = 84.0f;
            engine.vehicle.x = 0.0f; engine.vehicle.z = 0.0f;
            LOGW("Race GLB unavailable; bounded practice fallback enabled");
        }
    } else if (engine.selectedMapIndex == 2) {
        engine.arenaMinX = -72.0f; engine.arenaMaxX = 72.0f;
        engine.arenaMinZ = -72.0f; engine.arenaMaxZ = 72.0f;

        // Four-way city centre with 14 m road tiles. Repeated road pieces join
        // edge-to-edge, so the player does not hit invisible gaps between models.
        addSceneObject(engine, assets, "citykit/roads/road-crossroad.glb",
                       0.0f, 0.0f, 0.0f, 14.0f);
        for (int offset : {-28, -14, 14, 28}) {
            addSceneObject(engine, assets, "citykit/roads/road-straight.glb",
                           0.0f, static_cast<float>(offset), 0.0f, 14.0f);
            addSceneObject(engine, assets, "citykit/roads/road-straight.glb",
                           static_cast<float>(offset), 0.0f, kPi * 0.5f, 14.0f);
        }
        addSceneObject(engine, assets, "citykit/roads/road-roundabout.glb",
                       42.0f, 0.0f, 0.0f, 10.0f);
        addSceneObject(engine, assets, "citykit/roads/road-straight.glb",
                       42.0f, 18.0f, 0.0f, 14.0f);

        // City Kit blocks. Collision extents are measured from placed GLB geometry.
        addSceneObject(engine, assets, "citykit/commercial/building-a.glb",
                       -23.0f, 23.0f, 0.3f, 9.0f, true);
        addSceneObject(engine, assets, "citykit/commercial/building-f.glb",
                       -60.0f, 23.0f, -0.4f, 8.5f, true);
        addSceneObject(engine, assets, "citykit/commercial/building-skyscraper-a.glb",
                       -23.0f, -23.0f, 0.0f, 8.0f, true);
        addSceneObject(engine, assets, "citykit/industrial/building-b.glb",
                       23.0f, -23.0f, 0.2f, 7.0f, true);
        addSceneObject(engine, assets, "citykit/industrial/shipping-container-a.glb",
                       39.0f, -24.0f, 0.0f, 6.0f, true);
        addSceneObject(engine, assets, "citykit/suburban/building-type-a.glb",
                       -42.0f, 23.0f, 0.0f, 8.0f, true);
        addSceneObject(engine, assets, "citykit/suburban/tree-small.glb",
                       62.0f, 60.0f, 0.0f, 9.0f, true);
        addSceneObject(engine, assets, "citykit/suburban/tree-large.glb",
                       -60.0f, -50.0f, 0.0f, 9.0f, true);
        addSceneObject(engine, assets, "citykit/suburban/fence.glb",
                       -43.0f, 13.0f, 0.0f, 16.0f, true);
        addSceneObject(engine, assets, "citykit/suburban/fence.glb",
                       -43.0f, 31.0f, 0.0f, 16.0f, true);

        addSceneObject(engine, assets, "citykit/roads/traffic-light-object-vertical.glb",
                       -7.5f, 7.5f, 0.0f, 30.0f, true);
        addSceneObject(engine, assets, "citykit/roads/traffic-light-object-vertical.glb",
                       7.5f, -7.5f, kPi, 30.0f, true);
        addSceneObject(engine, assets, "citykit/roads/light-square.glb",
                       -8.0f, -8.0f, 0.0f, 12.0f, true);
        addSceneObject(engine, assets, "citykit/roads/light-square.glb",
                       8.0f, 8.0f, 0.0f, 12.0f, true);

        // The available Roads Kit cones/barriers create a temporary drift-parking slalom.
        for (int i = 0; i < 6; ++i) {
            const float x = 32.0f + static_cast<float>(i % 3) * 9.0f;
            const float z = (i < 3) ? -12.0f : 12.0f;
            addSceneObject(engine, assets, "citykit/roads/construction-cone.glb",
                           x, z, 0.0f, 12.0f, true);
        }
        addSceneObject(engine, assets, "citykit/roads/construction-barrier.glb",
                       24.0f, 47.0f, 0.0f, 10.0f, true);
        addSceneObject(engine, assets, "citykit/roads/construction-barrier.glb",
                       60.0f, 47.0f, 0.0f, 10.0f, true);

        engine.vehicle.x = 0.0f;
        engine.vehicle.z = -18.0f;
        engine.vehicle.yaw = 0.0f;
        LOGI("City/drift map loaded: %zu City Kit objects, %zu model-derived collisions",
             engine.mapObjects.size(), engine.mapCollisionBoxes.size());
    } else {
        // Infinity Flat Sandbox stays open, with no nearby prop or artificial wall.
        engine.arenaMinX = -100000.0f; engine.arenaMaxX = 100000.0f;
        engine.arenaMinZ = -100000.0f; engine.arenaMaxZ = 100000.0f;
        engine.vehicle.x = 0.0f; engine.vehicle.z = 0.0f;
        engine.vehicle.yaw = 0.0f;
    }

    engine.vehicle.speed = 0.0f;
    engine.vehicle.velocityX = engine.vehicle.velocityZ = 0.0f;
    engine.vehicle.driftAngle = engine.vehicle.bodyRoll = 0.0f;
    engine.vehicle.skidAmount = 0.0f;
    engine.lastSafeX = engine.vehicle.x; engine.lastSafeZ = engine.vehicle.z;
    engine.cameraInitialized = false;
    engine.rearWheelHistoryValid.fill(false);
    for (SkidMark& mark : engine.skidMarks) mark.age = 99.0f;
    for (GpuParticle& particle : engine.particles) particle.positionLife[3] = 0.0f;
    engine.particleDirty.fill(false);
}
void cacheRearWheelOffsets(EngineState& engine) {
    std::array<bool, 2> found{{false, false}};
    for (const ModelPart& part : engine.playerCar.parts) {
        if (!part.isWheel || part.isFrontWheel) continue;
        const int side = part.isLeftWheel ? 0 : 1;
        engine.rearWheelLocalX[static_cast<std::size_t>(side)] = part.nodeTransform[12];
        engine.rearWheelLocalZ[static_cast<std::size_t>(side)] = part.nodeTransform[14];
        found[static_cast<std::size_t>(side)] = true;
    }
    if (found[0] && !found[1]) {
        engine.rearWheelLocalX[1] = -engine.rearWheelLocalX[0];
        engine.rearWheelLocalZ[1] = engine.rearWheelLocalZ[0];
    } else if (found[1] && !found[0]) {
        engine.rearWheelLocalX[0] = -engine.rearWheelLocalX[1];
        engine.rearWheelLocalZ[0] = engine.rearWheelLocalZ[1];
    }
    engine.rearWheelHistoryValid.fill(false);
}

void refreshVehicleFootprint(EngineState& engine) {
    if (!calculateVehicleFootprint(engine.playerCar, engine.vehicleFootprint)) {
        engine.vehicleFootprint = VehicleFootprint{};
        LOGW("Vehicle bounds unavailable; conservative fallback footprint active");
        return;
    }
    LOGI("Vehicle footprint X[%.2f, %.2f] Z[%.2f, %.2f]",
         engine.vehicleFootprint.minX, engine.vehicleFootprint.maxX,
         engine.vehicleFootprint.minZ, engine.vehicleFootprint.maxZ);
}

void rearWheelWorldPositions(const EngineState& engine,
                             float outX[2], float outZ[2]) {
    const float c = std::cos(engine.vehicle.yaw);
    const float s = std::sin(engine.vehicle.yaw);
    for (int side = 0; side < 2; ++side) {
        const std::size_t i = static_cast<std::size_t>(side);
        outX[side] = engine.vehicle.x + c * engine.rearWheelLocalX[i] +
                     s * engine.rearWheelLocalZ[i];
        outZ[side] = engine.vehicle.z - s * engine.rearWheelLocalX[i] +
                     c * engine.rearWheelLocalZ[i];
    }
}

void mat4LookAt(const Vec3& eye, const Vec3& center,
                const Vec3& worldUp, float output[16]) {
    const Vec3 forward = normalized(subtract(center, eye));
    const Vec3 side = normalized(cross(forward, worldUp));
    const Vec3 up = cross(side, forward);
    mat4Identity(output);
    output[0] = side.x;
    output[1] = up.x;
    output[2] = -forward.x;
    output[4] = side.y;
    output[5] = up.y;
    output[6] = -forward.y;
    output[8] = side.z;
    output[9] = up.z;
    output[10] = -forward.z;
    output[12] = -dot(side, eye);
    output[13] = -dot(up, eye);
    output[14] = dot(forward, eye);
}

GLuint compileShader(GLenum type, const char* source) {
    writeStartupStage(type == GL_VERTEX_SHADER
        ? "native: vertex shader compilation started"
        : "native: fragment shader compilation started");
    const GLuint shader = glCreateShader(type);
    if (shader == 0) return 0;
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint compiled = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
    if (compiled != GL_TRUE) {
        char log[1024]{};
        GLsizei length = 0;
        glGetShaderInfoLog(shader, static_cast<GLsizei>(sizeof(log)), &length, log);
        LOGE("Shader compilation failed: %.*s", static_cast<int>(length), log);
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

void releaseRenderer(RendererState& renderer) {
    if (renderer.texture != 0) glDeleteTextures(1, &renderer.texture);
    if (renderer.trackTexture != 0) glDeleteTextures(1, &renderer.trackTexture);
    if (renderer.trackVertexBuffer != 0) glDeleteBuffers(1, &renderer.trackVertexBuffer);
    if (renderer.trackIndexBuffer != 0) glDeleteBuffers(1, &renderer.trackIndexBuffer);
    for (SceneGpuModel& object : renderer.mapObjectGpu) {
        if (object.texture != 0) glDeleteTextures(1, &object.texture);
        if (object.vertexBuffer != 0) glDeleteBuffers(1, &object.vertexBuffer);
        if (object.indexBuffer != 0) glDeleteBuffers(1, &object.indexBuffer);
    }
    renderer.mapObjectGpu.clear();
    if (renderer.vertexBuffer != 0) glDeleteBuffers(1, &renderer.vertexBuffer);
    if (renderer.indexBuffer != 0) glDeleteBuffers(1, &renderer.indexBuffer);
    if (renderer.groundVertexBuffer != 0)
        glDeleteBuffers(1, &renderer.groundVertexBuffer);
    if (renderer.groundIndexBuffer != 0)
        glDeleteBuffers(1, &renderer.groundIndexBuffer);
    if (renderer.particleBuffer != 0) glDeleteBuffers(1, &renderer.particleBuffer);
    if (renderer.particleComputeProgram != 0)
        glDeleteProgram(renderer.particleComputeProgram);
    if (renderer.particleDrawProgram != 0)
        glDeleteProgram(renderer.particleDrawProgram);
    if (renderer.skidMarkBuffer != 0) glDeleteBuffers(1, &renderer.skidMarkBuffer);
    if (renderer.proceduralBuffer != 0) glDeleteBuffers(1, &renderer.proceduralBuffer);
    if (renderer.markProgram != 0) glDeleteProgram(renderer.markProgram);
    if (renderer.fxaaProgram != 0) glDeleteProgram(renderer.fxaaProgram);
    if (renderer.gsrProgram != 0) glDeleteProgram(renderer.gsrProgram);
    if (renderer.fxaaVertexBuffer != 0) glDeleteBuffers(1, &renderer.fxaaVertexBuffer);
    if (renderer.sceneFramebuffer != 0) glDeleteFramebuffers(1, &renderer.sceneFramebuffer);
    if (renderer.sceneColorTexture != 0) glDeleteTextures(1, &renderer.sceneColorTexture);
    if (renderer.sceneDepthBuffer != 0) glDeleteRenderbuffers(1, &renderer.sceneDepthBuffer);
    if (renderer.msaaFramebuffer != 0) glDeleteFramebuffers(1, &renderer.msaaFramebuffer);
    if (renderer.msaaColorBuffer != 0) glDeleteRenderbuffers(1, &renderer.msaaColorBuffer);
    if (renderer.msaaDepthBuffer != 0) glDeleteRenderbuffers(1, &renderer.msaaDepthBuffer);
    if (renderer.program != 0) glDeleteProgram(renderer.program);
    renderer = RendererState{};
}

bool initializeRenderer(const ModelAsset& model, const ModelAsset& trackMap,
                        const std::vector<PlacedModel>& mapObjects,
                        const std::array<GpuParticle, kParticleCount>& initialParticles,
                        int selectedMapIndex, RendererState& renderer) {
    writeStartupStage("native: renderer and shader initialization started");
    const char* rendererNameRaw = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
    const char* vendorNameRaw = reinterpret_cast<const char*>(glGetString(GL_VENDOR));
    std::string gpuName = rendererNameRaw ? rendererNameRaw : "unknown";
    std::string gpuVendor = vendorNameRaw ? vendorNameRaw : "unknown";
    std::transform(gpuName.begin(), gpuName.end(), gpuName.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    std::transform(gpuVendor.begin(), gpuVendor.end(), gpuVendor.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    renderer.isPowerVR = gpuName.find("powervr") != std::string::npos ||
                         gpuVendor.find("imagination") != std::string::npos ||
                         gpuVendor.find("powervr") != std::string::npos;
    renderer.isAdreno = gpuName.find("adreno") != std::string::npos ||
                        gpuVendor.find("qualcomm") != std::string::npos;
    LOGI("GPU detected: vendor=%s renderer=%s; PowerVR=%s Adreno=%s",
         vendorNameRaw ? vendorNameRaw : "unknown",
         rendererNameRaw ? rendererNameRaw : "unknown",
         renderer.isPowerVR ? "yes" : "no", renderer.isAdreno ? "yes" : "no");
    static const char* vertexSource = R"(
        #version 300 es
        layout(location = 0) in vec3 aPosition;
        layout(location = 1) in vec3 aNormal;
        layout(location = 2) in vec2 aTexCoord;
        uniform mat4 uViewProjection;
        uniform mat4 uModel;
        out vec3 vNormal;
        out vec2 vTexCoord;
        out vec3 vWorldPosition;
        void main() {
            vec4 worldPosition = uModel * vec4(aPosition, 1.0);
            gl_Position = uViewProjection * worldPosition;
            vNormal = mat3(uModel) * aNormal;
            vTexCoord = aTexCoord;
            vWorldPosition = worldPosition.xyz;
        }
    )";
    static const char* fragmentSource = R"(
        #version 300 es
        precision mediump float;
        in vec3 vNormal;
        in vec2 vTexCoord;
        in vec3 vWorldPosition;
        uniform sampler2D uTexture;
        uniform int uHasTexture;
        uniform int uFloorMode;
        uniform vec3 uTint;
        uniform vec3 uPlayerPaintTint;
        uniform float uPlayerPaintMix;
        uniform vec3 uPlayerWheelTint;
        uniform float uPlayerWheelMix;
        uniform vec3 uCameraPosition;
        uniform float uMetallic;
        uniform float uRoughness;
        out vec4 outColor;
        const float PI = 3.14159265359;
        void main() {
            if (uFloorMode == 1) {
                vec2 gridUv = vWorldPosition.xz * 0.12;
                vec2 grid = abs(fract(gridUv - 0.5) - 0.5) / max(fwidth(gridUv), vec2(0.001));
                float line = 1.0 - min(min(grid.x, grid.y), 1.0);
                float reflection = 0.012 * (0.5 + 0.5 * sin(vWorldPosition.x * 0.11 + vWorldPosition.z * 0.07));
                outColor = vec4(uTint - vec3(line * 0.018) + vec3(reflection), 1.0);
                return;
            }
            vec3 sampled = uHasTexture == 1 ? texture(uTexture, vTexCoord).rgb : uTint;
            float textureDetail = dot(sampled, vec3(0.2126, 0.7152, 0.0722));
            vec3 painted = uPlayerPaintTint * (0.48 + 0.52 * textureDetail);
            vec3 rimmed = uPlayerWheelTint * (0.58 + 0.42 * textureDetail);
            sampled = mix(sampled, painted, clamp(uPlayerPaintMix, 0.0, 1.0));
            sampled = mix(sampled, rimmed, clamp(uPlayerWheelMix, 0.0, 1.0));
            vec3 albedo = pow(max(sampled, vec3(0.001)), vec3(2.2));
            vec3 N = normalize(vNormal), V = normalize(uCameraPosition - vWorldPosition);
            vec3 L = normalize(vec3(-0.35, 0.85, 0.42)), H = normalize(V + L);
            float metallic = clamp(uMetallic, 0.0, 1.0), roughness = clamp(uRoughness, 0.08, 1.0);
            float nl = max(dot(N,L),0.0), nv = max(dot(N,V),0.001);
            float nh = max(dot(N,H),0.0), vh = max(dot(V,H),0.0);
            float a = roughness*roughness, a2 = a*a;
            float d0 = nh*nh*(a2-1.0)+1.0;
            float D = a2 / max(PI*d0*d0,0.001);
            float k = (roughness+1.0)*(roughness+1.0)*0.125;
            float Gv = nv/(nv*(1.0-k)+k), Gl = nl/(nl*(1.0-k)+k);
            vec3 F0 = mix(vec3(0.04),albedo,metallic);
            vec3 F = F0+(1.0-F0)*pow(1.0-vh,5.0);
            vec3 spec = D*Gv*Gl*F/max(4.0*nv*max(nl,0.001),0.001);
            vec3 diffuse = (1.0-F)*(1.0-metallic)*albedo/PI;
            vec3 color = albedo*0.25 + (diffuse+spec)*nl*2.4;
            color = floor(color*32.0+0.5)/32.0;
            outColor = vec4(pow(max(color,vec3(0.0)),vec3(1.0/2.2)),1.0);
        }
    )";

    const GLuint vertexShader = compileShader(GL_VERTEX_SHADER, vertexSource);
    const GLuint fragmentShader = compileShader(GL_FRAGMENT_SHADER, fragmentSource);
    if (vertexShader == 0 || fragmentShader == 0) {
        writeStartupStage("native: shader compilation failed");
        if (vertexShader != 0) glDeleteShader(vertexShader);
        if (fragmentShader != 0) glDeleteShader(fragmentShader);
        return false;
    }

    renderer.program = glCreateProgram();
    glAttachShader(renderer.program, vertexShader);
    glAttachShader(renderer.program, fragmentShader);
    glLinkProgram(renderer.program);
    glDeleteShader(vertexShader);
    glDeleteShader(fragmentShader);

    GLint linked = GL_FALSE;
    glGetProgramiv(renderer.program, GL_LINK_STATUS, &linked);
    if (linked != GL_TRUE) {
        char log[1024]{};
        GLsizei length = 0;
        glGetProgramInfoLog(renderer.program, static_cast<GLsizei>(sizeof(log)),
                            &length, log);
        LOGE("Shader link failed: %.*s", static_cast<int>(length), log);
        releaseRenderer(renderer);
        return false;
    }

    writeStartupStage("native: shader program linked");
    renderer.viewProjectionLocation =
        glGetUniformLocation(renderer.program, "uViewProjection");
    renderer.modelLocation = glGetUniformLocation(renderer.program, "uModel");
    renderer.hasTextureLocation =
        glGetUniformLocation(renderer.program, "uHasTexture");
    renderer.tintLocation = glGetUniformLocation(renderer.program, "uTint");
    renderer.playerPaintLocation =
        glGetUniformLocation(renderer.program, "uPlayerPaintTint");
    renderer.playerPaintMixLocation =
        glGetUniformLocation(renderer.program, "uPlayerPaintMix");
    renderer.playerWheelLocation =
        glGetUniformLocation(renderer.program, "uPlayerWheelTint");
    renderer.playerWheelMixLocation =
        glGetUniformLocation(renderer.program, "uPlayerWheelMix");
    renderer.samplerLocation = glGetUniformLocation(renderer.program, "uTexture");
    renderer.floorModeLocation = glGetUniformLocation(renderer.program, "uFloorMode");
    renderer.cameraPositionLocation = glGetUniformLocation(renderer.program, "uCameraPosition");
    renderer.metallicLocation = glGetUniformLocation(renderer.program, "uMetallic");
    renderer.roughnessLocation = glGetUniformLocation(renderer.program, "uRoughness");

    glGenBuffers(1, &renderer.vertexBuffer);
    glBindBuffer(GL_ARRAY_BUFFER, renderer.vertexBuffer);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(model.vertices.size() * sizeof(ModelVertex)),
                 model.vertices.data(), GL_STATIC_DRAW);

    glGenBuffers(1, &renderer.indexBuffer);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, renderer.indexBuffer);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(model.indices.size() * sizeof(std::uint32_t)),
                 model.indices.data(), GL_STATIC_DRAW);

    if (model.hasTexture && model.textureWidth > 0 && model.textureHeight > 0 &&
        !model.textureRgba.empty()) {
        glGenTextures(1, &renderer.texture);
        glBindTexture(GL_TEXTURE_2D, renderer.texture);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA,
                     model.textureWidth, model.textureHeight, 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, model.textureRgba.data());
        LOGI("Uploaded vehicle colormap to OpenGL: %dx%d",
             model.textureWidth, model.textureHeight);
    } else {
        LOGW("Vehicle texture unavailable; renderer will use its fallback material");
    }

    // Upload static City Kit and procedural-map props in independent low-poly batches.
    renderer.mapObjectGpu.resize(mapObjects.size());
    for (std::size_t i = 0; i < mapObjects.size(); ++i) {
        const ModelAsset& object = mapObjects[i].asset;
        SceneGpuModel& gpu = renderer.mapObjectGpu[i];
        if (object.vertices.empty() || object.indices.empty()) continue;
        glGenBuffers(1, &gpu.vertexBuffer);
        glBindBuffer(GL_ARRAY_BUFFER, gpu.vertexBuffer);
        glBufferData(GL_ARRAY_BUFFER,
            static_cast<GLsizeiptr>(object.vertices.size() * sizeof(ModelVertex)),
            object.vertices.data(), GL_STATIC_DRAW);
        glGenBuffers(1, &gpu.indexBuffer);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gpu.indexBuffer);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER,
            static_cast<GLsizeiptr>(object.indices.size() * sizeof(std::uint32_t)),
            object.indices.data(), GL_STATIC_DRAW);
        if (object.hasTexture && object.textureWidth > 0 && object.textureHeight > 0 &&
            !object.textureRgba.empty()) {
            glGenTextures(1, &gpu.texture);
            glBindTexture(GL_TEXTURE_2D, gpu.texture);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, object.textureWidth,
                object.textureHeight, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                object.textureRgba.data());
        }
    }

    // Upload the selected low-poly map GLB and its embedded texture.
    if (!trackMap.vertices.empty() && !trackMap.indices.empty()) {
        glGenBuffers(1, &renderer.trackVertexBuffer);
        glBindBuffer(GL_ARRAY_BUFFER, renderer.trackVertexBuffer);
        glBufferData(GL_ARRAY_BUFFER,
                     static_cast<GLsizeiptr>(trackMap.vertices.size() * sizeof(ModelVertex)),
                     trackMap.vertices.data(), GL_STATIC_DRAW);
        glGenBuffers(1, &renderer.trackIndexBuffer);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, renderer.trackIndexBuffer);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                     static_cast<GLsizeiptr>(trackMap.indices.size() * sizeof(std::uint32_t)),
                     trackMap.indices.data(), GL_STATIC_DRAW);
        if (trackMap.hasTexture && trackMap.textureWidth > 0 &&
            trackMap.textureHeight > 0 && !trackMap.textureRgba.empty()) {
            glGenTextures(1, &renderer.trackTexture);
            glBindTexture(GL_TEXTURE_2D, renderer.trackTexture);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA,
                         trackMap.textureWidth, trackMap.textureHeight, 0,
                         GL_RGBA, GL_UNSIGNED_BYTE, trackMap.textureRgba.data());
        }
        LOGI("Track GLB uploaded: vertices=%zu parts=%zu texture=%s",
             trackMap.vertices.size(), trackMap.parts.size(),
             renderer.trackTexture ? "embedded PNG" : "flat fallback");
    } else {
        LOGW("Map unavailable; procedural practice-floor fallback remains active");
    }

    const ModelVertex ground[4] = {
        {{-250.0f, -0.16f, -250.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f}},
        {{ 250.0f, -0.16f, -250.0f}, {0.0f, 1.0f, 0.0f}, {1.0f, 0.0f}},
        {{ 250.0f, -0.16f,  250.0f}, {0.0f, 1.0f, 0.0f}, {1.0f, 1.0f}},
        {{-250.0f, -0.16f,  250.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 1.0f}}
    };
    const std::uint32_t groundIndices[6] = {0, 2, 1, 0, 3, 2};
    glGenBuffers(1, &renderer.groundVertexBuffer);
    glBindBuffer(GL_ARRAY_BUFFER, renderer.groundVertexBuffer);
    glBufferData(GL_ARRAY_BUFFER, sizeof(ground), ground, GL_STATIC_DRAW);
    glGenBuffers(1, &renderer.groundIndexBuffer);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, renderer.groundIndexBuffer);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(groundIndices),
                 groundIndices, GL_STATIC_DRAW);

    // GLES 3.2 is requested first; compute-particle support is enabled on ES 3.1+.
    GLint glMajor = 3;
    GLint glMinor = 0;
    glGetIntegerv(GL_MAJOR_VERSION, &glMajor);
    glGetIntegerv(GL_MINOR_VERSION, &glMinor);
    renderer.supportsEs32 = glMajor > 3 || (glMajor == 3 && glMinor >= 2);
    LOGI("GLES capability: %d.%d; ES3.2=%s; compute path=%s",
         glMajor, glMinor,
         renderer.supportsEs32 ? "yes" : "no",
         (glMajor > 3 || (glMajor == 3 && glMinor >= 1)) ? "available" : "CPU fallback");

    // Build the dynamic smoke SSBO/VBO once; ES 3.0 falls back to CPU updates.
    glGenBuffers(1, &renderer.particleBuffer);
    glBindBuffer(GL_ARRAY_BUFFER, renderer.particleBuffer);
    glBufferData(GL_ARRAY_BUFFER, sizeof(GpuParticle) * kParticleCount,
                 initialParticles.data(), GL_DYNAMIC_DRAW);

    if (glMajor > 3 || (glMajor == 3 && glMinor >= 1)) {
        static const char* computeSource = R"ND_COMPUTE(
            #version 310 es
            layout(local_size_x = 64) in;
            struct Particle { vec4 positionLife; vec4 velocitySize; vec4 effectData; };
            layout(std430, binding = 0) buffer ParticleBuffer { Particle particles[]; };
            uniform float uDeltaSeconds;
            void main() {
                uint i = gl_GlobalInvocationID.x;
                if (i >= 256u) return;
                if (particles[i].positionLife.w <= 0.0) return;
                float dt = clamp(uDeltaSeconds, 0.0, 0.05);
                float kind = particles[i].effectData.x;
                float gravity = kind > 0.5 && kind < 1.5 ? -2.6 :
                                (kind > 1.5 ? -0.15 : 0.42);
                float airDrag = kind > 0.5 && kind < 1.5 ? 0.08 :
                                (kind > 1.5 ? 1.15 : 0.78);
                particles[i].positionLife.xyz += particles[i].velocitySize.xyz * dt;
                particles[i].velocitySize.xz *= exp(-airDrag * dt);
                particles[i].velocitySize.y += gravity * dt;
                particles[i].positionLife.w -= dt;
            }
        )ND_COMPUTE";
        const GLuint computeShader = glCreateShader(GL_COMPUTE_SHADER);
        glShaderSource(computeShader, 1, &computeSource, nullptr);
        glCompileShader(computeShader);
        GLint compiled = GL_FALSE;
        glGetShaderiv(computeShader, GL_COMPILE_STATUS, &compiled);
        if (compiled == GL_TRUE) {
            renderer.particleComputeProgram = glCreateProgram();
            glAttachShader(renderer.particleComputeProgram, computeShader);
            glLinkProgram(renderer.particleComputeProgram);
            GLint linked = GL_FALSE;
            glGetProgramiv(renderer.particleComputeProgram, GL_LINK_STATUS, &linked);
            renderer.computeParticles = linked == GL_TRUE;
            renderer.particleDeltaLocation =
                glGetUniformLocation(renderer.particleComputeProgram, "uDeltaSeconds");
        }
        glDeleteShader(computeShader);
    }

    static const char* particleVertex = R"ND_PV(
        #version 300 es
        layout(location=0) in vec4 aPositionLife;
        layout(location=1) in vec4 aVelocitySize;
        layout(location=2) in vec4 aEffectData;
        uniform mat4 uViewProjection;
        out float vLife;
        out float vType;
        out float vSeed;
        void main() {
            gl_Position = uViewProjection * vec4(aPositionLife.xyz, 1.0);
            gl_PointSize = clamp(aVelocitySize.w, 2.0, 24.0);
            vLife = clamp(aPositionLife.w, 0.0, 1.0);
            vType = aEffectData.x;
            vSeed = aEffectData.y;
        }
    )ND_PV";
    static const char* particleFragment = R"ND_PF(
        #version 300 es
        precision mediump float;
        in float vLife;
        in float vType;
        in float vSeed;
        out vec4 outColor;
        void main() {
            vec2 point = gl_PointCoord - vec2(0.5);
            float lifeFade = smoothstep(0.0, 0.12, vLife) *
                             clamp(vLife * 1.35, 0.0, 1.0);
            if (vType > 0.5 && vType < 1.5) {
                vec2 sparkPoint = vec2(point.x * 1.55, point.y * 0.72);
                float streak = 1.0 - smoothstep(0.035, 0.48, length(sparkPoint));
                outColor = vec4(1.0, 0.56 + 0.12 * vSeed, 0.16,
                                streak * lifeFade * 0.88);
            } else if (vType > 1.5) {
                float ripple = sin(point.x * 18.0 + vSeed * 6.28318) *
                               cos(point.y * 14.0 + vSeed * 4.1) * 0.035;
                float edge = length(point) + ripple;
                float dust = 1.0 - smoothstep(0.12, 0.52, edge);
                float alpha = dust * lifeFade * 0.20;
                outColor = vec4(0.63, 0.55, 0.42, alpha);
            } else {
                // Irregular overlapping soft sprites suggest a thicker plume without
                // expensive ray-marching or geometry-shader work on mobile GPUs.
                float ripple = sin(point.x * 17.0 + vSeed * 6.28318) *
                               cos(point.y * 13.0 - vSeed * 3.7) * 0.045;
                float edge = length(point) + ripple;
                float shell = 1.0 - smoothstep(0.16, 0.54, edge);
                float core = exp(-edge * edge * 10.5);
                float alpha = (shell * 0.18 + core * 0.055) * lifeFade;
                outColor = vec4(0.54, 0.57, 0.60, alpha);
            }
        }
    )ND_PF";
    const GLuint particleVs = compileShader(GL_VERTEX_SHADER, particleVertex);
    const GLuint particleFs = compileShader(GL_FRAGMENT_SHADER, particleFragment);
    if (particleVs != 0 && particleFs != 0) {
        renderer.particleDrawProgram = glCreateProgram();
        glAttachShader(renderer.particleDrawProgram, particleVs);
        glAttachShader(renderer.particleDrawProgram, particleFs);
        glLinkProgram(renderer.particleDrawProgram);
    }
    if (particleVs != 0) glDeleteShader(particleVs);
    if (particleFs != 0) glDeleteShader(particleFs);
    renderer.particleVpLocation =
        glGetUniformLocation(renderer.particleDrawProgram, "uViewProjection");

    static const char* markVertex = R"(
        #version 300 es
        layout(location=0) in vec3 aPosition;
        layout(location=1) in float aAlpha;
        uniform mat4 uViewProjection;
        out float vAlpha;
        void main() {
            gl_Position = uViewProjection * vec4(aPosition, 1.0);
            vAlpha = aAlpha;
        }
    )";
    static const char* markFragment = R"(
        #version 300 es
        precision mediump float;
        in float vAlpha;
        uniform vec3 uColor;
        out vec4 outColor;
        void main() { outColor = vec4(uColor, vAlpha); }
    )";
    const GLuint markVs = compileShader(GL_VERTEX_SHADER, markVertex);
    const GLuint markFs = compileShader(GL_FRAGMENT_SHADER, markFragment);
    if (markVs != 0 && markFs != 0) {
        renderer.markProgram = glCreateProgram();
        glAttachShader(renderer.markProgram, markVs);
        glAttachShader(renderer.markProgram, markFs);
        glLinkProgram(renderer.markProgram);
    }
    if (markVs != 0) glDeleteShader(markVs);
    if (markFs != 0) glDeleteShader(markFs);
    renderer.markVpLocation = glGetUniformLocation(renderer.markProgram, "uViewProjection");
    renderer.markColorLocation = glGetUniformLocation(renderer.markProgram, "uColor");
    static const char* fxaaVsSource = R"(
        #version 300 es
        layout(location=0) in vec2 aPosition;
        layout(location=1) in vec2 aTexCoord;
        out vec2 vTexCoord;
        void main(){gl_Position=vec4(aPosition,0.0,1.0);vTexCoord=aTexCoord;}
    )";
    static const char* fxaaFsSource = R"(
        #version 300 es
        precision highp float;
        in vec2 vTexCoord; uniform sampler2D uScene; uniform vec2 uTexelSize;
        out vec4 outColor;
        float luma(vec3 c){return dot(c,vec3(0.299,0.587,0.114));}
        void main(){
            vec3 m=texture(uScene,vTexCoord).rgb;
            float lm=luma(m);
            float ln=luma(texture(uScene,vTexCoord+vec2(0.0,-uTexelSize.y)).rgb);
            float ls=luma(texture(uScene,vTexCoord+vec2(0.0,uTexelSize.y)).rgb);
            float lw=luma(texture(uScene,vTexCoord+vec2(-uTexelSize.x,0.0)).rgb);
            float le=luma(texture(uScene,vTexCoord+vec2(uTexelSize.x,0.0)).rgb);
            float lo=min(lm,min(min(ln,ls),min(lw,le)));
            float hi=max(lm,max(max(ln,ls),max(lw,le)));
            if(hi-lo<max(0.035,hi*0.10)){outColor=vec4(m,1.0);return;}
            vec2 d=vec2(-((ln+ls)-2.0*lm),(lw+le)-2.0*lm);
            float reduce=max((ln+ls+lw+le)*0.03125,0.0078125);
            d=clamp(d/(min(abs(d.x),abs(d.y))+reduce),vec2(-8.0),vec2(8.0))*uTexelSize;
            vec3 a=0.5*(texture(uScene,vTexCoord+d*(-0.166667)).rgb+texture(uScene,vTexCoord+d*0.166667).rgb);
            vec3 b=a*0.5+0.25*(texture(uScene,vTexCoord+d*(-0.5)).rgb+texture(uScene,vTexCoord+d*0.5).rgb);
            float lb=luma(b);
            outColor=vec4((lb<lo||lb>hi)?a:b,1.0);
        }
    )";
    const GLuint fxaaVs = compileShader(GL_VERTEX_SHADER, fxaaVsSource);
    const GLuint fxaaFs = compileShader(GL_FRAGMENT_SHADER, fxaaFsSource);
    if(fxaaVs && fxaaFs){
        renderer.fxaaProgram=glCreateProgram();
        glAttachShader(renderer.fxaaProgram,fxaaVs);glAttachShader(renderer.fxaaProgram,fxaaFs);
        glLinkProgram(renderer.fxaaProgram);
        GLint linked=GL_FALSE;glGetProgramiv(renderer.fxaaProgram,GL_LINK_STATUS,&linked);
        if(linked!=GL_TRUE){glDeleteProgram(renderer.fxaaProgram);renderer.fxaaProgram=0;}
    }
    if(fxaaVs)glDeleteShader(fxaaVs);if(fxaaFs)glDeleteShader(fxaaFs);
    if(renderer.fxaaProgram){
        renderer.fxaaTextureLocation=glGetUniformLocation(renderer.fxaaProgram,"uScene");
        renderer.fxaaTexelSizeLocation=glGetUniformLocation(renderer.fxaaProgram,"uTexelSize");
    }

    // Neon GSR 1.0: portable GLES 3.0 spatial reconstruction + edge sharpening.
    // No compute shaders, temporal motion vectors, or vendor-only extensions are used.
    static const char* gsrFsSource = R"(
        #version 300 es
        precision highp float;
        in vec2 vTexCoord;
        uniform sampler2D uScene;
        uniform vec2 uTexelSize;
        uniform float uSharpness;
        uniform int uApplyFxaa;
        out vec4 outColor;
        float luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }
        void main() {
            vec3 c = texture(uScene, vTexCoord).rgb;
            vec3 n = texture(uScene, vTexCoord + vec2(0.0, -uTexelSize.y)).rgb;
            vec3 s = texture(uScene, vTexCoord + vec2(0.0,  uTexelSize.y)).rgb;
            vec3 w = texture(uScene, vTexCoord + vec2(-uTexelSize.x, 0.0)).rgb;
            vec3 e = texture(uScene, vTexCoord + vec2( uTexelSize.x, 0.0)).rgb;
            float contrast = max(max(abs(luma(c)-luma(n)), abs(luma(c)-luma(s))),
                                 max(abs(luma(c)-luma(w)), abs(luma(c)-luma(e))));
            vec3 neighborhood = (n + s + w + e) * 0.25;
            float edge = smoothstep(0.025, 0.18, contrast);
            vec3 reconstructed = clamp(c + (c - neighborhood) * uSharpness * edge,
                                       0.0, 1.0);
            if (uApplyFxaa == 1 && edge > 0.15)
                reconstructed = mix(reconstructed, neighborhood, 0.08 * edge);
            outColor = vec4(reconstructed, 1.0);
        }
    )";
    const GLuint gsrVs = compileShader(GL_VERTEX_SHADER, fxaaVsSource);
    const GLuint gsrFs = compileShader(GL_FRAGMENT_SHADER, gsrFsSource);
    if (gsrVs != 0 && gsrFs != 0) {
        renderer.gsrProgram = glCreateProgram();
        glAttachShader(renderer.gsrProgram, gsrVs);
        glAttachShader(renderer.gsrProgram, gsrFs);
        glLinkProgram(renderer.gsrProgram);
        GLint gsrLinked = GL_FALSE;
        glGetProgramiv(renderer.gsrProgram, GL_LINK_STATUS, &gsrLinked);
        if (gsrLinked != GL_TRUE) {
            char gsrLog[768]{};
            GLsizei gsrLength = 0;
            glGetProgramInfoLog(renderer.gsrProgram, static_cast<GLsizei>(sizeof(gsrLog)),
                                &gsrLength, gsrLog);
            LOGW("GSR1 shader link failed: %.*s; linear fallback remains",
                 static_cast<int>(gsrLength), gsrLog);
            glDeleteProgram(renderer.gsrProgram);
            renderer.gsrProgram = 0;
        }
    }
    if (gsrVs != 0) glDeleteShader(gsrVs);
    if (gsrFs != 0) glDeleteShader(gsrFs);
    if (renderer.gsrProgram != 0) {
        renderer.gsrTextureLocation = glGetUniformLocation(renderer.gsrProgram, "uScene");
        renderer.gsrTexelSizeLocation = glGetUniformLocation(renderer.gsrProgram, "uTexelSize");
        renderer.gsrSharpnessLocation = glGetUniformLocation(renderer.gsrProgram, "uSharpness");
        renderer.gsrFxaaLocation = glGetUniformLocation(renderer.gsrProgram, "uApplyFxaa");
    }

    // Shared fullscreen quad for both post-processing programs.
    const float quad[] = {-1,-1,0,0, 1,-1,1,0, 1,1,1,1,
                          -1,-1,0,0, 1,1,1,1, -1,1,0,1};
    glGenBuffers(1, &renderer.fxaaVertexBuffer);
    glBindBuffer(GL_ARRAY_BUFFER, renderer.fxaaVertexBuffer);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);


    // Procedural geometry: a faint square guide grid generated at runtime.
    std::vector<MarkVertex> guides;
    auto appendGuideQuad = [&guides](float x0, float z0, float x1, float z1,
                                     float halfWidth, float alpha) {
        const float dx = x1 - x0;
        const float dz = z1 - z0;
        const float length = std::sqrt(dx * dx + dz * dz);
        if (length < 0.0001f) return;
        const float nx = -dz / length * halfWidth;
        const float nz = dx / length * halfWidth;
        const MarkVertex a{{x0 + nx, -0.145f, z0 + nz}, alpha};
        const MarkVertex b{{x0 - nx, -0.145f, z0 - nz}, alpha};
        const MarkVertex c{{x1 - nx, -0.145f, z1 - nz}, alpha};
        const MarkVertex d{{x1 + nx, -0.145f, z1 + nz}, alpha};
        guides.insert(guides.end(), {a, b, c, a, c, d});
    };
    if (trackMap.vertices.empty()) {
        for (int coordinate = -80; coordinate <= 80; coordinate += 10) {
            appendGuideQuad(static_cast<float>(coordinate), -85.0f,
                            static_cast<float>(coordinate), 85.0f, 0.018f, 0.22f);
            appendGuideQuad(-85.0f, static_cast<float>(coordinate),
                            85.0f, static_cast<float>(coordinate), 0.018f, 0.22f);
        }
        if (selectedMapIndex == 2) {
            // Marked drift-parking stalls beside the City Kit roundabout.
            for (int bay = 0; bay <= 5; ++bay) {
                const float x = 27.0f + static_cast<float>(bay) * 6.0f;
                appendGuideQuad(x, 27.0f, x, 45.0f, 0.055f, 0.86f);
            }
            appendGuideQuad(24.0f, 27.0f, 60.0f, 27.0f, 0.055f, 0.86f);
            appendGuideQuad(24.0f, 45.0f, 60.0f, 45.0f, 0.055f, 0.86f);
            appendGuideQuad(24.0f, 36.0f, 60.0f, 36.0f, 0.035f, 0.52f);
        } else {
            constexpr float rail = tuning::kArenaHalfExtent;
            appendGuideQuad(-rail, -rail, rail, -rail, 0.10f, 0.72f);
            appendGuideQuad(-rail, rail, rail, rail, 0.10f, 0.72f);
            appendGuideQuad(-rail, -rail, -rail, rail, 0.10f, 0.72f);
            appendGuideQuad(rail, -rail, rail, rail, 0.10f, 0.72f);
        }
    }
    renderer.proceduralVertexCount = guides.size();
    glGenBuffers(1, &renderer.proceduralBuffer);
    glBindBuffer(GL_ARRAY_BUFFER, renderer.proceduralBuffer);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(guides.size() * sizeof(MarkVertex)),
                 guides.data(), GL_STATIC_DRAW);

    glGenBuffers(1, &renderer.skidMarkBuffer);
    glBindBuffer(GL_ARRAY_BUFFER, renderer.skidMarkBuffer);
    glBufferData(GL_ARRAY_BUFFER, sizeof(MarkVertex) * 6 * kSkidMarkCount,
                 nullptr, GL_DYNAMIC_DRAW);

    renderer.ready = renderer.program != 0 &&
                     renderer.vertexBuffer != 0 &&
                     renderer.indexBuffer != 0 &&
                     renderer.particleBuffer != 0;
    writeStartupStage(renderer.ready
        ? "native: renderer initialized"
        : "native: renderer initialization incomplete");
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glClearDepthf(1.0f);
    glDisable(GL_CULL_FACE);
    return renderer.ready;
}

void bindVertexLayout() {
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(ModelVertex),
                          reinterpret_cast<const void*>(offsetof(ModelVertex, position)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(ModelVertex),
                          reinterpret_cast<const void*>(offsetof(ModelVertex, normal)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(ModelVertex),
                          reinterpret_cast<const void*>(offsetof(ModelVertex, texCoord)));
}

void drawModelGeometry(const ModelAsset& model, GLuint vertexBuffer,
                       GLuint indexBuffer, const float transform[16],
                       const VehicleState& vehicle, RendererState& renderer,
                       bool playerVehicle = false) {
    if(!vertexBuffer||!indexBuffer)return;
    glBindBuffer(GL_ARRAY_BUFFER,vertexBuffer);glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,indexBuffer);
    bindVertexLayout();
    for(const ModelPart& part:model.parts){
        float partTransform[16];
        if(part.isWheel){
            const std::size_t wi=part.isFrontWheel?(part.isLeftWheel?0u:1u):(part.isLeftWheel?2u:3u);
            float roll[16],steer[16],local[16];
            mat4RotationX(vehicle.wheelSpin[wi],roll);
            mat4RotationY(part.isFrontWheel?vehicle.steerAngle:0.0f,steer);
            mat4Multiply(steer,roll,local);mat4Multiply(part.nodeTransform,local,partTransform);
        }else std::copy(part.nodeTransform,part.nodeTransform+16,partTransform);
        float modelTransform[16];mat4Multiply(transform,partTransform,modelTransform);
        glUniformMatrix4fv(renderer.modelLocation,1,GL_FALSE,modelTransform);
        if (playerVehicle && part.isWheel) {
            const int wheelStyle = std::clamp(
                gVehicleWheelIndex.load(std::memory_order_relaxed), 0, 4);
            static constexpr float wheelColors[5][3] = {
                {1.0f, 1.0f, 1.0f}, {0.72f, 0.78f, 0.84f},
                {0.78f, 0.49f, 0.12f}, {0.07f, 0.76f, 0.90f},
                {0.16f, 0.19f, 0.24f}
            };
            glUniform1f(renderer.playerPaintMixLocation, 0.0f);
            glUniform1f(renderer.playerWheelMixLocation,
                         wheelStyle == 0 ? 0.0f : 0.48f);
            glUniform3f(renderer.playerWheelLocation,
                        wheelColors[wheelStyle][0],
                        wheelColors[wheelStyle][1],
                        wheelColors[wheelStyle][2]);
        } else if (playerVehicle) {
            const int paintStyle = std::clamp(
                gVehiclePaintIndex.load(std::memory_order_relaxed), 0, 5);
            static constexpr float paintColors[6][3] = {
                {1.0f, 1.0f, 1.0f}, {0.08f, 0.36f, 0.88f},
                {0.88f, 0.055f, 0.10f}, {0.48f, 0.12f, 0.86f},
                {0.92f, 0.65f, 0.045f}, {0.82f, 0.88f, 0.95f}
            };
            glUniform1f(renderer.playerWheelMixLocation, 0.0f);
            glUniform1f(renderer.playerPaintMixLocation,
                         paintStyle == 0 ? 0.0f : 0.82f);
            glUniform3f(renderer.playerPaintLocation,
                        paintColors[paintStyle][0],
                        paintColors[paintStyle][1],
                        paintColors[paintStyle][2]);
        } else {
            glUniform1f(renderer.playerPaintMixLocation, 0.0f);
            glUniform1f(renderer.playerWheelMixLocation, 0.0f);
        }
        const std::uintptr_t offset=static_cast<std::uintptr_t>(part.firstIndex)*sizeof(std::uint32_t);
        glDrawElements(GL_TRIANGLES,static_cast<GLsizei>(part.indexCount),GL_UNSIGNED_INT,
                       reinterpret_cast<const void*>(offset));
    }
}

bool ensureFrameTargets(RendererState& r, int width, int height,
                        bool requestMsaa, float requestedScale) {
    const float scale = std::clamp(requestedScale, 0.55f, 1.0f);
    const int targetWidth = std::max(1, static_cast<int>(std::lround(width * scale)));
    const int targetHeight = std::max(1, static_cast<int>(std::lround(height * scale)));
    if (r.frameWidth == width && r.frameHeight == height && r.sceneFramebuffer != 0 &&
        r.frameMsaaRequested == requestMsaa &&
        std::abs(r.frameRenderScale - scale) < 0.001f) return true;

    if (r.sceneFramebuffer) glDeleteFramebuffers(1, &r.sceneFramebuffer);
    if (r.sceneColorTexture) glDeleteTextures(1, &r.sceneColorTexture);
    if (r.sceneDepthBuffer) glDeleteRenderbuffers(1, &r.sceneDepthBuffer);
    if (r.msaaFramebuffer) glDeleteFramebuffers(1, &r.msaaFramebuffer);
    if (r.msaaColorBuffer) glDeleteRenderbuffers(1, &r.msaaColorBuffer);
    if (r.msaaDepthBuffer) glDeleteRenderbuffers(1, &r.msaaDepthBuffer);
    r.sceneFramebuffer = r.sceneColorTexture = r.sceneDepthBuffer = 0;
    r.msaaFramebuffer = r.msaaColorBuffer = r.msaaDepthBuffer = 0;
    r.msaaActive = false;
    r.frameWidth = r.frameHeight = 0;

    glGenFramebuffers(1, &r.sceneFramebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, r.sceneFramebuffer);
    glGenTextures(1, &r.sceneColorTexture);
    glBindTexture(GL_TEXTURE_2D, r.sceneColorTexture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, targetWidth, targetHeight,
                 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                           GL_TEXTURE_2D, r.sceneColorTexture, 0);
    glGenRenderbuffers(1, &r.sceneDepthBuffer);
    glBindRenderbuffer(GL_RENDERBUFFER, r.sceneDepthBuffer);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, targetWidth, targetHeight);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
                               GL_RENDERBUFFER, r.sceneDepthBuffer);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, targetWidth, targetHeight);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            LOGW("Scene FBO incomplete at %dx%d", targetWidth, targetHeight);
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glDeleteFramebuffers(1, &r.sceneFramebuffer);
            glDeleteTextures(1, &r.sceneColorTexture);
            glDeleteRenderbuffers(1, &r.sceneDepthBuffer);
            r.sceneFramebuffer = r.sceneColorTexture = r.sceneDepthBuffer = 0;
            return false;
        }
        LOGI("Scene FBO falling back to 16-bit depth");
    }

    if (requestMsaa) {
        GLint maxSamples = 1;
        glGetIntegerv(GL_MAX_SAMPLES, &maxSamples);
        const GLsizei samples = static_cast<GLsizei>(std::max(1, std::min(4, maxSamples)));
        if (samples > 1) {
            glGenFramebuffers(1, &r.msaaFramebuffer);
            glBindFramebuffer(GL_FRAMEBUFFER, r.msaaFramebuffer);
            glGenRenderbuffers(1, &r.msaaColorBuffer);
            glBindRenderbuffer(GL_RENDERBUFFER, r.msaaColorBuffer);
            glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_RGBA8,
                                             targetWidth, targetHeight);
            glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                       GL_RENDERBUFFER, r.msaaColorBuffer);
            glGenRenderbuffers(1, &r.msaaDepthBuffer);
            glBindRenderbuffer(GL_RENDERBUFFER, r.msaaDepthBuffer);
            glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_DEPTH_COMPONENT24,
                                             targetWidth, targetHeight);
            glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
                                       GL_RENDERBUFFER, r.msaaDepthBuffer);
            r.msaaActive = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
            if (!r.msaaActive) {
                glDeleteFramebuffers(1, &r.msaaFramebuffer);
                glDeleteRenderbuffers(1, &r.msaaColorBuffer);
                glDeleteRenderbuffers(1, &r.msaaDepthBuffer);
                r.msaaFramebuffer = r.msaaColorBuffer = r.msaaDepthBuffer = 0;
            }
        }
    }

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    r.frameWidth = width; r.frameHeight = height;
    r.renderWidth = targetWidth; r.renderHeight = targetHeight;
    r.frameRenderScale = scale;
    r.frameMsaaRequested = requestMsaa;
    LOGI("Frame targets %dx%d -> %dx%d @ %.2f; MSAA=%s",
         width, height, targetWidth, targetHeight, scale,
         r.msaaActive ? "4x" : "off");
    return true;
}

void presentFrame(RendererState& r, int width, int height, bool fxaa, bool gsr1) {
    const int sourceWidth = std::max(1, r.renderWidth);
    const int sourceHeight = std::max(1, r.renderHeight);
    if (r.msaaActive) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, r.msaaFramebuffer);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, r.sceneFramebuffer);
        glBlitFramebuffer(0, 0, sourceWidth, sourceHeight,
                          0, 0, sourceWidth, sourceHeight,
                          GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, width, height);
    if (gsr1 && r.gsrProgram && r.fxaaVertexBuffer) {
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_BLEND);
        glDepthMask(GL_FALSE);
        glUseProgram(r.gsrProgram);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, r.sceneColorTexture);
        glUniform1i(r.gsrTextureLocation, 0);
        glUniform2f(r.gsrTexelSizeLocation,
                    1.0f / static_cast<float>(sourceWidth),
                    1.0f / static_cast<float>(sourceHeight));
        glUniform1f(r.gsrSharpnessLocation, r.isPowerVR ? 0.22f : 0.18f);
        glUniform1i(r.gsrFxaaLocation, fxaa ? 1 : 0);
        glBindBuffer(GL_ARRAY_BUFFER, r.fxaaVertexBuffer);
        glEnableVertexAttribArray(0); glEnableVertexAttribArray(1);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(float) * 4, nullptr);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(float) * 4,
                              reinterpret_cast<const void*>(sizeof(float) * 2));
        glDrawArrays(GL_TRIANGLES, 0, 6);
        glDepthMask(GL_TRUE);
        glEnable(GL_DEPTH_TEST);
    } else if (fxaa && r.fxaaProgram && r.fxaaVertexBuffer) {
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_BLEND);
        glDepthMask(GL_FALSE);
        glUseProgram(r.fxaaProgram);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, r.sceneColorTexture);
        glUniform1i(r.fxaaTextureLocation, 0);
        glUniform2f(r.fxaaTexelSizeLocation,
                    1.0f / static_cast<float>(sourceWidth),
                    1.0f / static_cast<float>(sourceHeight));
        glBindBuffer(GL_ARRAY_BUFFER, r.fxaaVertexBuffer);
        glEnableVertexAttribArray(0); glEnableVertexAttribArray(1);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(float) * 4, nullptr);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(float) * 4,
                              reinterpret_cast<const void*>(sizeof(float) * 2));
        glDrawArrays(GL_TRIANGLES, 0, 6);
        glDepthMask(GL_TRUE);
        glEnable(GL_DEPTH_TEST);
    } else {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, r.sceneFramebuffer);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
        glBlitFramebuffer(0, 0, sourceWidth, sourceHeight,
                          0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_LINEAR);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
}

void drawFrame(EglState& egl, RendererState& renderer,
               const ModelAsset& car, const VehicleState& vehicle,
               EngineState& engine) {
    EGLint width = 0;
    EGLint height = 0;
    eglQuerySurface(egl.display, egl.surface, EGL_WIDTH, &width);
    eglQuerySurface(egl.display, egl.surface, EGL_HEIGHT, &height);
    if (width <= 0 || height <= 0) return;

    if(!renderer.ready){glBindFramebuffer(GL_FRAMEBUFFER,0);glViewport(0,0,width,height);glClearColor(0.985f,0.99f,1.0f,1.0f);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);return;}
    // PowerVR automatically selects the portable GSR1 path at reduced resolution.
    // Qualcomm SGSR is not linked in this build; the switch therefore chooses our GSR1 fallback.
    const bool gsrShaderReady = renderer.gsrProgram != 0 &&
                                renderer.fxaaVertexBuffer != 0;
    const bool useGsr1 = gsrShaderReady && (renderer.isPowerVR ||
        gSgsrEnabled.load(std::memory_order_relaxed));
    const float renderScale = useGsr1
        ? (renderer.isPowerVR ? 0.75f : 0.82f) : 1.0f;
    const bool targetsReady = ensureFrameTargets(
        renderer, width, height, gMsaaEnabled.load(std::memory_order_relaxed), renderScale);
    const int activeWidth = targetsReady ? renderer.renderWidth : width;
    const int activeHeight = targetsReady ? renderer.renderHeight : height;
    glBindFramebuffer(GL_FRAMEBUFFER,
        targetsReady ? (renderer.msaaActive ? renderer.msaaFramebuffer : renderer.sceneFramebuffer) : 0);
    glViewport(0, 0, activeWidth, activeHeight);
    glClearColor(0.985f, 0.99f, 1.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    // The spring advances in updateCameraRig() using deltaTime.
    const Vec3 eye{engine.cameraX, tuning::kCameraHeight, engine.cameraZ};
    const float forwardX = std::sin(vehicle.yaw);
    const float forwardZ = std::cos(vehicle.yaw);
    const float speedRatio = std::min(1.0f,
        std::abs(vehicle.speed) / kCarHandling[static_cast<std::size_t>(engine.selectedCarIndex)].maxSpeed);
    const Vec3 target{
        vehicle.x + forwardX * (tuning::kCameraLookAhead +
                                tuning::kCameraSpeedLookAhead * speedRatio),
        0.75f,
        vehicle.z + forwardZ * (tuning::kCameraLookAhead +
                                tuning::kCameraSpeedLookAhead * speedRatio)
    };
    const Vec3 up{std::sin(engine.cameraRollRadians),
                  std::cos(engine.cameraRollRadians), 0.0f};
    float projection[16], view[16], viewProjection[16];
    mat4Perspective(engine.cameraFovDegrees * kPi / 180.0f,
                    static_cast<float>(width) / static_cast<float>(height),
                    0.25f, 180.0f, projection);
    mat4LookAt(eye, target, up, view);
    mat4Multiply(projection, view, viewProjection);

    glUseProgram(renderer.program);
    glUniformMatrix4fv(renderer.viewProjectionLocation,1,GL_FALSE,viewProjection);
    glUniform3f(renderer.cameraPositionLocation,eye.x,eye.y,eye.z);
    glUniform1f(renderer.metallicLocation,0.22f);glUniform1f(renderer.roughnessLocation,0.48f);
    glUniform1i(renderer.samplerLocation,0);
    glActiveTexture(GL_TEXTURE0);

    // Clean white floor: subtle procedural grid keeps spatial depth readable.
    glBindBuffer(GL_ARRAY_BUFFER, renderer.groundVertexBuffer);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, renderer.groundIndexBuffer);
    bindVertexLayout();
    float groundModel[16];
    const float backgroundY = engine.trackMapLoaded ? -1.0f : 0.0f;
    mat4Translation(vehicle.x, backgroundY, vehicle.z, groundModel);
    glUniformMatrix4fv(renderer.modelLocation, 1, GL_FALSE, groundModel);
    glUniform1i(renderer.hasTextureLocation, 0);
    glUniform1i(renderer.floorModeLocation, 1);
    if (engine.selectedMapIndex == 2) {
        glUniform3f(renderer.tintLocation, 0.17f, 0.19f, 0.22f);
    } else if (engine.selectedMapIndex == 1) {
        glUniform3f(renderer.tintLocation, 0.52f, 0.55f, 0.59f);
    } else {
        glUniform3f(renderer.tintLocation, 0.985f, 0.99f, 1.0f);
    }
    glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, nullptr);
    glUniform1i(renderer.floorModeLocation, 0);

    // Render the committed map GLB and embedded base-color texture.
    if (engine.trackMapLoaded && renderer.trackVertexBuffer != 0 &&
        renderer.trackIndexBuffer != 0) {
        float trackTransform[16], trackOffset[16], trackScaleMatrix[16];
        mat4Translation(-engine.trackCenterX, -engine.trackBaseY,
                        -engine.trackCenterZ, trackOffset);
        mat4Scale(engine.trackScale, trackScaleMatrix);
        mat4Multiply(trackScaleMatrix, trackOffset, trackTransform);
        glUseProgram(renderer.program);
        glUniformMatrix4fv(renderer.viewProjectionLocation, 1, GL_FALSE, viewProjection);
        glUniform3f(renderer.cameraPositionLocation, eye.x, eye.y, eye.z);
        glUniform1f(renderer.metallicLocation, 0.0f);
        glUniform1f(renderer.roughnessLocation, 0.82f);
        glUniform1i(renderer.samplerLocation, 0);
        glActiveTexture(GL_TEXTURE0);
        if (renderer.trackTexture != 0) glBindTexture(GL_TEXTURE_2D, renderer.trackTexture);
        glUniform1i(renderer.hasTextureLocation, renderer.trackTexture != 0 ? 1 : 0);
        glUniform1i(renderer.floorModeLocation, 0);
        glUniform3f(renderer.tintLocation, 0.72f, 0.74f, 0.78f);
        drawModelGeometry(engine.trackMap, renderer.trackVertexBuffer,
                          renderer.trackIndexBuffer, trackTransform, vehicle, renderer);
    }

    // Static City Kit props use the same GLB loader, vertex layout, and shared shader.
    for (std::size_t i = 0; i < engine.mapObjects.size() &&
                            i < renderer.mapObjectGpu.size(); ++i) {
        const PlacedModel& object = engine.mapObjects[i];
        const SceneGpuModel& gpu = renderer.mapObjectGpu[i];
        if (gpu.vertexBuffer == 0 || gpu.indexBuffer == 0) continue;
        glUseProgram(renderer.program);
        glUniformMatrix4fv(renderer.viewProjectionLocation, 1, GL_FALSE, viewProjection);
        glUniform3f(renderer.cameraPositionLocation, eye.x, eye.y, eye.z);
        glUniform1f(renderer.metallicLocation, 0.0f);
        glUniform1f(renderer.roughnessLocation, 0.86f);
        glUniform1i(renderer.samplerLocation, 0);
        glActiveTexture(GL_TEXTURE0);
        if (gpu.texture != 0) glBindTexture(GL_TEXTURE_2D, gpu.texture);
        glUniform1i(renderer.hasTextureLocation, gpu.texture != 0 ? 1 : 0);
        glUniform1i(renderer.floorModeLocation, 0);
        glUniform3f(renderer.tintLocation, 1.0f, 1.0f, 1.0f);
        drawModelGeometry(object.asset, gpu.vertexBuffer, gpu.indexBuffer,
                          object.transform, vehicle, renderer);
    }

    // Runtime-generated geometry and soft shadow/tire marks share one lightweight pass.
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glUseProgram(renderer.markProgram);
    glUniformMatrix4fv(renderer.markVpLocation, 1, GL_FALSE, viewProjection);
    glUniform3f(renderer.markColorLocation, 0.48f, 0.53f, 0.58f);
    glBindBuffer(GL_ARRAY_BUFFER, renderer.proceduralBuffer);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(MarkVertex),
                          reinterpret_cast<const void*>(offsetof(MarkVertex, position)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 1, GL_FLOAT, GL_FALSE, sizeof(MarkVertex),
                          reinterpret_cast<const void*>(offsetof(MarkVertex, alpha)));
    glDrawArrays(GL_TRIANGLES, 0,
                 static_cast<GLsizei>(renderer.proceduralVertexCount));

    std::vector<MarkVertex>& marks = engine.markVertices;
    marks.clear();
    if(marks.capacity()<kSkidMarkCount*6+160)
        marks.reserve(kSkidMarkCount*6+160);
    const float decalY = engine.trackMapLoaded ? 0.08f : -0.13f;
    auto appendMarkSegment=[&marks,decalY](float x0,float z0,float x1,float z1,float alpha){
        const float dx=x1-x0,dz=z1-z0;
        const float length=std::sqrt(dx*dx+dz*dz);
        if(length<0.002f)return;
        const float nx=-dz/length*0.085f,nz=dx/length*0.085f;
        const MarkVertex p0{{x0+nx,decalY,z0+nz},alpha};
        const MarkVertex p1{{x0-nx,decalY,z0-nz},alpha};
        const MarkVertex p2{{x1-nx,decalY,z1-nz},alpha};
        const MarkVertex p3{{x1+nx,decalY,z1+nz},alpha};
        marks.insert(marks.end(),{p0,p1,p2,p0,p2,p3});
    };
    std::array<const SkidMark*, kSkidMarkCount> sortedMarks{};
    std::size_t activeMarkCount = 0;
    for (const SkidMark& mark : engine.skidMarks) {
        if (mark.age < 14.0f) sortedMarks[activeMarkCount++] = &mark;
    }
    auto cameraDistanceSq = [&eye](const SkidMark* mark) {
        const float dx = (mark->startX + mark->endX) * 0.5f - eye.x;
        const float dz = (mark->startZ + mark->endZ) * 0.5f - eye.z;
        return dx * dx + dz * dz + eye.y * eye.y;
    };
    std::sort(sortedMarks.begin(), sortedMarks.begin() +
              static_cast<std::ptrdiff_t>(activeMarkCount),
              [&cameraDistanceSq](const SkidMark* left, const SkidMark* right) {
                  return cameraDistanceSq(left) > cameraDistanceSq(right);
              });
    for (std::size_t i = 0; i < activeMarkCount; ++i) {
        const SkidMark& mark = *sortedMarks[i];
        const float fade = (1.0f - mark.age / 14.0f) * 0.56f;
        appendMarkSegment(mark.startX, mark.startZ, mark.endX, mark.endZ, fade);
    }
    // Dynamic soft shadow follows yaw/drift and subtly stretches as the car gains speed.
    const int shadowQuality = std::clamp(gShadowQuality.load(std::memory_order_relaxed), 0, 2);
    const int shadowSegments = shadowQuality == 0 ? 12 : (shadowQuality == 1 ? 24 : 48);
    const float shadowOpacity = shadowQuality == 0 ? 0.13f :
                                (shadowQuality == 1 ? 0.17f : 0.21f);
    const float shadowSpeedRatio = std::clamp(
        vehicle.speed / kCarHandling[static_cast<std::size_t>(engine.selectedCarIndex)].maxSpeed,
        0.0f, 1.0f);
    const float shadowYaw = vehicle.yaw + vehicle.driftAngle;
    const float shadowForwardX = std::sin(shadowYaw);
    const float shadowForwardZ = std::cos(shadowYaw);
    const float shadowSideX = std::cos(shadowYaw);
    const float shadowSideZ = -std::sin(shadowYaw);
    const float shadowLength = 1.18f + shadowSpeedRatio * 0.42f;
    const float shadowWidth = 0.76f + vehicle.skidAmount * 0.12f;
    const float shadowX = vehicle.x - shadowForwardX * (0.12f + shadowSpeedRatio * 0.18f);
    const float shadowZ = vehicle.z - shadowForwardZ * (0.12f + shadowSpeedRatio * 0.18f);
    const float dynamicOpacity = shadowOpacity * (1.0f - shadowSpeedRatio * 0.10f);
    const MarkVertex shadowCenter{{shadowX, decalY + 0.008f, shadowZ}, dynamicOpacity};
    for (int segment = 0; segment < shadowSegments; ++segment) {
        const float angle = (static_cast<float>(segment) /
                             static_cast<float>(shadowSegments)) * 2.0f * kPi;
        const float nextAngle = (static_cast<float>(segment + 1) /
                                 static_cast<float>(shadowSegments)) * 2.0f * kPi;
        const MarkVertex outer0{{
            shadowX + shadowSideX * std::cos(angle) * shadowWidth +
                      shadowForwardX * std::sin(angle) * shadowLength,
            decalY + 0.008f,
            shadowZ + shadowSideZ * std::cos(angle) * shadowWidth +
                      shadowForwardZ * std::sin(angle) * shadowLength}, 0.0f};
        const MarkVertex outer1{{
            shadowX + shadowSideX * std::cos(nextAngle) * shadowWidth +
                      shadowForwardX * std::sin(nextAngle) * shadowLength,
            decalY + 0.008f,
            shadowZ + shadowSideZ * std::cos(nextAngle) * shadowWidth +
                      shadowForwardZ * std::sin(nextAngle) * shadowLength}, 0.0f};
        marks.insert(marks.end(), {shadowCenter, outer0, outer1});
    }
    glUniform3f(renderer.markColorLocation, 0.20f, 0.24f, 0.28f);
    glBindBuffer(GL_ARRAY_BUFFER, renderer.skidMarkBuffer);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(marks.size() * sizeof(MarkVertex)),
                 marks.data(), GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(MarkVertex),
                          reinterpret_cast<const void*>(offsetof(MarkVertex, position)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 1, GL_FLOAT, GL_FALSE, sizeof(MarkVertex),
                          reinterpret_cast<const void*>(offsetof(MarkVertex, alpha)));
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(marks.size()));
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);

    // Lightweight projected underglow: a soft elliptical ground decal, not
    // a fake point light. It follows the chassis heading and keeps the floor visible.
    const int neonStyle = std::clamp(
        gVehicleNeonIndex.load(std::memory_order_relaxed), 0, 4);
    if (neonStyle > 0) {
        static constexpr float neonColors[5][3] = {
            {0.0f, 0.0f, 0.0f}, {0.04f, 0.78f, 1.0f},
            {1.0f, 0.08f, 0.48f}, {1.0f, 0.36f, 0.045f},
            {0.12f, 1.0f, 0.30f}
        };
        constexpr int segments = 48;
        std::array<MarkVertex, segments * 3> glowVertices{};
        const float glowY = engine.trackMapLoaded ? 0.094f : -0.115f;
        const float forwardX = std::sin(vehicle.yaw);
        const float forwardZ = std::cos(vehicle.yaw);
        const float sideX = std::cos(vehicle.yaw);
        const float sideZ = -std::sin(vehicle.yaw);
        const MarkVertex center{{vehicle.x, glowY, vehicle.z}, 0.20f};
        for (int i = 0; i < segments; ++i) {
            const float a0 = (static_cast<float>(i) / segments) * 2.0f * kPi;
            const float a1 = (static_cast<float>(i + 1) / segments) * 2.0f * kPi;
            auto point = [&](float angle) {
                const float lateral = std::cos(angle) * 0.82f;
                const float longitudinal = std::sin(angle) * 1.52f;
                return MarkVertex{{
                    vehicle.x + sideX * lateral + forwardX * longitudinal,
                    glowY,
                    vehicle.z + sideZ * lateral + forwardZ * longitudinal
                }, 0.0f};
            };
            glowVertices[static_cast<std::size_t>(i) * 3u] = center;
            glowVertices[static_cast<std::size_t>(i) * 3u + 1u] = point(a0);
            glowVertices[static_cast<std::size_t>(i) * 3u + 2u] = point(a1);
        }
        glUseProgram(renderer.markProgram);
        glUniformMatrix4fv(renderer.markVpLocation, 1, GL_FALSE, viewProjection);
        glUniform3f(renderer.markColorLocation,
                    neonColors[neonStyle][0], neonColors[neonStyle][1],
                    neonColors[neonStyle][2]);
        glBindBuffer(GL_ARRAY_BUFFER, renderer.skidMarkBuffer);
        glBufferData(GL_ARRAY_BUFFER,
                     static_cast<GLsizeiptr>(glowVertices.size() * sizeof(MarkVertex)),
                     glowVertices.data(), GL_STREAM_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(MarkVertex),
                              reinterpret_cast<const void*>(offsetof(MarkVertex, position)));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 1, GL_FLOAT, GL_FALSE, sizeof(MarkVertex),
                              reinterpret_cast<const void*>(offsetof(MarkVertex, alpha)));
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(glowVertices.size()));
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
    }

    glUseProgram(renderer.program);
    glUniformMatrix4fv(renderer.viewProjectionLocation,1,GL_FALSE,viewProjection);
    glUniform3f(renderer.cameraPositionLocation,eye.x,eye.y,eye.z);
    glUniform1f(renderer.metallicLocation,0.22f);glUniform1f(renderer.roughnessLocation,0.48f);
    glUniform1i(renderer.samplerLocation,0);glActiveTexture(GL_TEXTURE0);
    if(renderer.texture!=0)glBindTexture(GL_TEXTURE_2D,renderer.texture);
    glUniform1i(renderer.hasTextureLocation, renderer.texture != 0 ? 1 : 0);
    glUniform1i(renderer.floorModeLocation, 0);
    glUniform3f(renderer.tintLocation, 1.0f, 1.0f, 1.0f);

    glDisable(GL_BLEND);glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LEQUAL);
    float translation[16],rotation[16],roll[16],bodyRotation[16],carTransform[16];
    mat4Translation(vehicle.x,0.0f,vehicle.z,translation);
    mat4RotationY(vehicle.yaw,rotation);
    mat4RotationZ(vehicle.bodyRoll,roll);
    mat4Multiply(rotation,roll,bodyRotation);
    mat4Multiply(translation,bodyRotation,carTransform);
    drawModelGeometry(car,renderer.vertexBuffer,renderer.indexBuffer,
                      carTransform,vehicle,renderer,true);

    // ES 3.1/3.2 compute path updates smoke on-GPU; ES 3.0 uploads CPU fallback.
    if (renderer.particleBuffer != 0 && renderer.particleDrawProgram != 0) {
        if (renderer.computeParticles) {
            glBindBuffer(GL_SHADER_STORAGE_BUFFER, renderer.particleBuffer);
            for (std::size_t i = 0; i < engine.particleDirty.size(); ++i) {
                if (!engine.particleDirty[i]) continue;
                glBufferSubData(GL_SHADER_STORAGE_BUFFER,
                    static_cast<GLintptr>(i * sizeof(GpuParticle)),
                    sizeof(GpuParticle), &engine.particles[i]);
                engine.particleDirty[i] = false;
            }
            glUseProgram(renderer.particleComputeProgram);
            glUniform1f(renderer.particleDeltaLocation,
                        std::max(0.0f, std::min(0.05f, engine.frameDeltaSeconds)));
            glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, renderer.particleBuffer);
            glDispatchCompute(static_cast<GLuint>((kParticleCount + 63) / 64), 1, 1);
            glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT |
                            GL_VERTEX_ATTRIB_ARRAY_BARRIER_BIT);
        } else {
            glBindBuffer(GL_ARRAY_BUFFER, renderer.particleBuffer);
            glBufferSubData(GL_ARRAY_BUFFER, 0,
                sizeof(GpuParticle) * kParticleCount, engine.particles.data());
        }
        glUseProgram(renderer.particleDrawProgram);
        glUniformMatrix4fv(renderer.particleVpLocation, 1, GL_FALSE, viewProjection);
        glBindBuffer(GL_ARRAY_BUFFER, renderer.particleBuffer);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(GpuParticle),
                              reinterpret_cast<const void*>(offsetof(GpuParticle, positionLife)));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(GpuParticle),
                              reinterpret_cast<const void*>(offsetof(GpuParticle, velocitySize)));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(GpuParticle),
                              reinterpret_cast<const void*>(offsetof(GpuParticle, effectData)));
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        glDrawArrays(GL_POINTS, 0, static_cast<GLsizei>(kParticleCount));
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
    }

    if (targetsReady) {
        presentFrame(renderer, width, height,
                     gFxaaEnabled.load(std::memory_order_relaxed), useGsr1);
    } else {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
}

void updateCameraRig(EngineState& engine, float deltaSeconds) {
    float remaining = std::clamp(deltaSeconds, 0.0f, tuning::kMaxFrameDelta);
    if (remaining <= 0.0f) return;
    const VehicleState& car = engine.vehicle;
    const CarHandling& handling =
        kCarHandling[static_cast<std::size_t>(engine.selectedCarIndex)];
    const float speedRatio = std::clamp(car.speed / handling.maxSpeed, 0.0f, 1.0f);
    const float heading = car.yaw + car.driftAngle;
    const float velocityX = std::sin(heading) * car.speed;
    const float velocityZ = std::cos(heading) * car.speed;

    // Camera lag is a velocity-based spring-arm offset, not a per-frame lerp.
    // X/Z may be panned; camera Y stays locked at kCameraHeight.
    const float desiredX = car.x - std::sin(car.yaw) * tuning::kCameraFollowDistance
        - velocityX * tuning::kCameraLagSeconds
        + gCameraOffsetX.load(std::memory_order_relaxed);
    const float desiredZ = car.z - std::cos(car.yaw) * tuning::kCameraFollowDistance
        - velocityZ * tuning::kCameraLagSeconds
        + gCameraOffsetZ.load(std::memory_order_relaxed);
    if (!engine.cameraInitialized) {
        engine.cameraX = desiredX;
        engine.cameraZ = desiredZ;
        engine.cameraVelocityX = 0.0f;
        engine.cameraVelocityZ = 0.0f;
        engine.cameraInitialized = true;
    }

    const float damping = 2.0f * std::sqrt(tuning::kCameraSpringStrength) *
                          tuning::kCameraDampingRatio;
    const float steering = gSteering.load(std::memory_order_relaxed);
    const float desiredRoll = std::clamp(
        (-steering * speedRatio - car.driftAngle * 0.65f) *
        tuning::kCameraRollMaxRadians, -0.075f, 0.075f);
    const float desiredFov = tuning::kCameraBaseFov +
                             tuning::kCameraSpeedFov * speedRatio * speedRatio;

    // Integrate long frame deltas in <=1/60-second steps to keep the spring stable.
    while (remaining > 0.0f) {
        const float dt = std::min(remaining, 1.0f / 60.0f);
        const float accelX = (desiredX - engine.cameraX) *
                             tuning::kCameraSpringStrength -
                             engine.cameraVelocityX * damping;
        const float accelZ = (desiredZ - engine.cameraZ) *
                             tuning::kCameraSpringStrength -
                             engine.cameraVelocityZ * damping;
        engine.cameraVelocityX += accelX * dt;
        engine.cameraVelocityZ += accelZ * dt;
        engine.cameraX += engine.cameraVelocityX * dt;
        engine.cameraZ += engine.cameraVelocityZ * dt;
        engine.cameraY = tuning::kCameraHeight;
        const float rollBlend = 1.0f - std::exp(-tuning::kCameraRollDamping * dt);
        engine.cameraRollRadians += (desiredRoll - engine.cameraRollRadians) * rollBlend;
        const float fovBlend = 1.0f - std::exp(-tuning::kCameraFovDamping * dt);
        engine.cameraFovDegrees += (desiredFov - engine.cameraFovDegrees) * fovBlend;
        remaining -= dt;
    }
}

void updateVehicle(EngineState& engine, float deltaSeconds) {
    const float dt = std::max(0.0f, deltaSeconds);
    if (dt <= 0.0f) return;

    const float throttle = std::clamp(gThrottle.load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float reverseInput = std::clamp(gReverse.load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float steering = std::clamp(gSteering.load(std::memory_order_relaxed), -1.0f, 1.0f);
    const float handbrake = std::clamp(gHandbrake.load(std::memory_order_relaxed), 0.0f, 1.0f);

    VehicleState& car = engine.vehicle;
    if (engine.respawning) {
        engine.respawnElapsed += dt;
        const float t = std::clamp(engine.respawnElapsed / tuning::kRespawnDuration, 0.0f, 1.0f);
        const float smooth = t * t * (3.0f - 2.0f * t);
        car.x = engine.respawnStartX + (engine.lastSafeX - engine.respawnStartX) * smooth;
        car.z = engine.respawnStartZ + (engine.lastSafeZ - engine.respawnStartZ) * smooth;
        car.speed = car.velocityX = car.velocityZ = 0.0f;
        car.driftAngle *= std::max(0.0f, 1.0f - dt * 4.0f);
        car.bodyRoll *= std::max(0.0f, 1.0f - dt * 5.0f);
        car.skidAmount = 0.0f;
        engine.rearWheelHistoryValid.fill(false);
        if (t >= 1.0f) {
            engine.respawning = false;
            engine.blockedSeconds = 0.0f;
        }
        engine.audio.setEngineSpeed(0.0f);
        engine.audio.setSkidAmount(0.0f);
        engine.audio.setMusicScene(AudioMusicScene::Menu);
        publishDriveModeTelemetry(engine);
        return;
    }

    if (engine.selectedDriveMode == 1 && !engine.timeAttackComplete) {
        if (!engine.modeRunStarted && (throttle > 0.05f || reverseInput > 0.05f))
            engine.modeRunStarted = true;
        if (engine.modeRunStarted) {
            engine.modeElapsedSeconds = std::min(60.0f,
                engine.modeElapsedSeconds + dt);
            if (engine.modeElapsedSeconds >= 60.0f) {
                engine.timeAttackComplete = true;
                LOGI("Time Attack complete: score=%d", engine.driftScore);
            }
        }
    }

    const CarHandling& h = kCarHandling[static_cast<std::size_t>(
        std::clamp(engine.selectedCarIndex, 0, 24))];
    const int engineLevel = std::clamp(
        gEngineUpgradeLevel.load(std::memory_order_relaxed), 0, 3);
    const int gripLevel = std::clamp(
        gGripUpgradeLevel.load(std::memory_order_relaxed), 0, 3);
    const float upgradedAcceleration = h.acceleration * (1.0f + 0.07f * engineLevel);
    const float upgradedMaxSpeed = h.maxSpeed * (1.0f + 0.045f * engineLevel);
    const float upgradedGrip = h.grip * (1.0f + 0.10f * gripLevel);
    const float oldForwardX = std::sin(car.yaw);
    const float oldForwardZ = std::cos(car.yaw);
    const float oldRightX = std::cos(car.yaw);
    const float oldRightZ = -std::sin(car.yaw);
    float longitudinal = car.velocityX * oldForwardX + car.velocityZ * oldForwardZ;
    float lateral = car.velocityX * oldRightX + car.velocityZ * oldRightZ;
    if (std::abs(car.velocityX) + std::abs(car.velocityZ) < 0.001f) {
        longitudinal = car.speed;
        lateral = 0.0f;
    }

    // Reverse first slows forward motion, then accelerates backwards.
    if (reverseInput > 0.001f) {
        const float acceleration = longitudinal > 0.35f
            ? h.braking : upgradedAcceleration * 0.58f;
        if (longitudinal > 0.35f) {
            longitudinal = std::max(0.0f, longitudinal - acceleration * reverseInput * dt);
        } else {
            longitudinal -= acceleration * reverseInput * dt;
        }
        car.velocityX = oldForwardX * longitudinal + oldRightX * lateral;
        car.velocityZ = oldForwardZ * longitudinal + oldRightZ * lateral;
    } else if (throttle > 0.001f) {
        car.velocityX += oldForwardX * throttle * upgradedAcceleration * dt;
        car.velocityZ += oldForwardZ * throttle * upgradedAcceleration * dt;
    }

    float velocityMagnitude = std::sqrt(
        car.velocityX * car.velocityX + car.velocityZ * car.velocityZ);
    const float dragFactor = std::exp(-(0.16f + velocityMagnitude * 0.010f) * dt);
    car.velocityX *= dragFactor;
    car.velocityZ *= dragFactor;
    if (throttle < 0.01f && reverseInput < 0.01f) {
        const float rollingFactor = std::exp(-1.20f * dt);
        car.velocityX *= rollingFactor;
        car.velocityZ *= rollingFactor;
    }

    const float steeringAngle = steering * h.steering;
    const float yawDirection = longitudinal < -0.05f ? -1.0f : 1.0f;
    const float handbrakeBoost = handbrake > 0.5f ? 1.40f : 1.0f;
    const float yawRate = yawDirection * (velocityMagnitude / (2.75f * h.mass)) *
                          std::tan(steeringAngle) * handbrakeBoost;
    car.yaw += yawRate * dt;

    // Body yaw and travel direction remain independent. BRAKE lowers rear grip;
    // counter-steer changes chassis direction while velocity retains inertia.
    const float forwardX = std::sin(car.yaw);
    const float forwardZ = std::cos(car.yaw);
    const float rightX = std::cos(car.yaw);
    const float rightZ = -std::sin(car.yaw);
    const float bodySpeed = car.velocityX * forwardX + car.velocityZ * forwardZ;
    float lateralSpeed = car.velocityX * rightX + car.velocityZ * rightZ;
    const float lateralGrip = std::max(
        0.16f, upgradedGrip * (handbrake > 0.5f ? 0.34f : 1.0f));
    lateralSpeed *= std::exp(-lateralGrip * 2.8f * dt);
    car.speed = std::clamp(bodySpeed, -upgradedMaxSpeed * 0.42f, upgradedMaxSpeed);
    car.velocityX = forwardX * car.speed + rightX * lateralSpeed;
    car.velocityZ = forwardZ * car.speed + rightZ * lateralSpeed;
    const float velocityHeading = std::atan2(car.velocityX, car.velocityZ) -
                                  (car.speed < -0.05f ? kPi : 0.0f);
    car.driftAngle = std::remainder(velocityHeading - car.yaw, 2.0f * kPi);
    const float speedFactor = std::clamp(velocityMagnitude / 8.0f, 0.0f, 1.0f);
    car.steerAngle = steeringAngle * (0.32f + 0.50f * speedFactor);
    const float targetBodyRoll = std::clamp(
        -steering * speedFactor * 0.075f - car.driftAngle * 0.19f,
        -0.16f, 0.16f);
    car.bodyRoll += (targetBodyRoll - car.bodyRoll) * std::min(1.0f, dt * 5.5f);
    for (std::size_t wheel = 0; wheel < 4; ++wheel) {
        const float side = (wheel == 0u || wheel == 2u) ? 1.0f : -1.0f;
        car.wheelSpin[wheel] += std::max(
            0.0f, velocityMagnitude + yawRate * side * 0.48f) * dt / 0.34f;
    }

    const float moveX = car.velocityX * dt;
    const float moveZ = car.velocityZ * dt;
    const float distance = std::sqrt(moveX * moveX + moveZ * moveZ);
    const int subSteps = std::max(1, std::min(16, static_cast<int>(
        std::ceil(distance / tuning::kCollisionStepDistance))));
    const float stepX = moveX / static_cast<float>(subSteps);
    const float stepZ = moveZ / static_cast<float>(subSteps);
    const float radius = engine.vehicleFootprint.collisionRadius;
    const float safeMinX = engine.arenaMinX + radius;
    const float safeMaxX = engine.arenaMaxX - radius;
    const float safeMinZ = engine.arenaMinZ + radius;
    const float safeMaxZ = engine.arenaMaxZ - radius;
    const bool raceSurfaceCollision = engine.selectedMapIndex == 1 &&
                                      !engine.roadSurface.empty();
    const bool boundedMapCollision = engine.selectedMapIndex == 2 ||
        (engine.selectedMapIndex == 1 && engine.roadSurface.empty());
    bool collided = false;
    bool boundaryCollision = false;
    bool trafficCollision = false;
    float reflectedX = std::sin(car.yaw) * (car.speed < 0.0f ? -1.0f : 1.0f);
    float reflectedZ = std::cos(car.yaw) * (car.speed < 0.0f ? -1.0f : 1.0f);

    for (int step = 0; step < subSteps; ++step) {
        float candidateX = car.x + stepX;
        float candidateZ = car.z + stepZ;
        if (raceSurfaceCollision) {
            if (!vehicleFootprintOnRoad(engine, candidateX, candidateZ, car.yaw)) {
                candidateX = car.x;
                candidateZ = car.z;
                boundaryCollision = true;
                collided = true;
            }
        } else if (boundedMapCollision) {
            if (candidateX > safeMaxX || candidateX < safeMinX) {
                const bool hitPositiveX = candidateX > safeMaxX;
                candidateX = std::clamp(candidateX, safeMinX, safeMaxX);
                reflectedX = hitPositiveX ? -std::abs(reflectedX) : std::abs(reflectedX);
                boundaryCollision = true;
                collided = true;
            }
            if (candidateZ > safeMaxZ || candidateZ < safeMinZ) {
                const bool hitPositiveZ = candidateZ > safeMaxZ;
                candidateZ = std::clamp(candidateZ, safeMinZ, safeMaxZ);
                reflectedZ = hitPositiveZ ? -std::abs(reflectedZ) : std::abs(reflectedZ);
                boundaryCollision = true;
                collided = true;
            }
        }
        if (!collided && engine.selectedMapIndex == 2) {
            for (const StaticCollisionBox& obstacle : engine.mapCollisionBoxes) {
                if (vehicleIntersectsStaticBox(engine, candidateX, candidateZ,
                                               car.yaw, obstacle)) {
                    candidateX = car.x;
                    candidateZ = car.z;
                    boundaryCollision = true;
                    collided = true;
                    break;
                }
            }
        }
        for (const VehicleState& other : engine.trafficVehicles) {
            const float dx = candidateX - other.x;
            const float dz = candidateZ - other.z;
            const float distanceSq = dx * dx + dz * dz;
            const float minDistance = tuning::kVehicleCollisionRadius * 2.0f;
            if (distanceSq < minDistance * minDistance) {
                const float dist = std::sqrt(std::max(0.0f, distanceSq));
                const float normalX = dist > 0.001f ? dx / dist : std::sin(car.yaw);
                const float normalZ = dist > 0.001f ? dz / dist : std::cos(car.yaw);
                candidateX = other.x + normalX * minDistance;
                candidateZ = other.z + normalZ * minDistance;
                trafficCollision = true;
                collided = true;
            }
        }
        car.x = candidateX;
        car.z = candidateZ;
        if (collided) break;
    }

    if (boundaryCollision) {
        if (raceSurfaceCollision || engine.selectedMapIndex == 2) {
            car.velocityX *= 0.12f;
            car.velocityZ *= 0.12f;
        } else {
            car.velocityX = reflectedX * velocityMagnitude * 0.30f;
            car.velocityZ = reflectedZ * velocityMagnitude * 0.30f;
        }
        car.speed *= 0.18f;
        car.driftAngle *= 0.45f;
        car.skidAmount = std::max(car.skidAmount, 0.42f);
    } else if (trafficCollision) {
        car.velocityX *= 0.35f;
        car.velocityZ *= 0.35f;
        car.speed *= 0.35f;
        car.driftAngle *= 0.40f;
        car.skidAmount = std::max(car.skidAmount, 0.48f);
    }

    if (!collided && car.x > safeMinX + 2.0f && car.x < safeMaxX - 2.0f &&
        car.z > safeMinZ + 2.0f && car.z < safeMaxZ - 2.0f) {
        engine.lastSafeX = car.x;
        engine.lastSafeZ = car.z;
    }
    if (trafficCollision && throttle >= tuning::kStuckThrottleThreshold &&
        std::abs(car.speed) <= tuning::kStuckSpeedThreshold) {
        engine.blockedSeconds += dt;
    } else if (!trafficCollision) {
        engine.blockedSeconds = 0.0f;
    }
    if (engine.blockedSeconds >= tuning::kStuckCollisionSeconds) {
        engine.respawning = true;
        engine.respawnElapsed = 0.0f;
        engine.respawnStartX = car.x;
        engine.respawnStartZ = car.z;
        car.speed = car.velocityX = car.velocityZ = 0.0f;
        car.driftAngle = 0.0f;
        engine.rearWheelHistoryValid.fill(false);
        LOGI("Anti-stuck recovery: easing vehicle to last safe lane point");
        return;
    }

    const float driftRatio = std::clamp(std::abs(car.driftAngle) / 0.62f, 0.0f, 1.0f);
    const float lateralRatio = std::clamp(std::abs(lateralSpeed) / 7.5f, 0.0f, 1.0f);
    car.skidAmount = std::clamp(
        std::max(driftRatio, lateralRatio) * speedFactor * (0.52f + handbrake * 0.48f),
        0.0f, 1.0f);

    const bool makingMarks = std::abs(car.speed) > 4.0f && car.skidAmount > 0.18f &&
        (handbrake > 0.18f || std::abs(car.driftAngle) > 0.13f);
    const bool scoreModeActive = engine.selectedDriveMode == 2 ||
        (engine.selectedDriveMode == 1 && !engine.timeAttackComplete);
    const bool scoringDrift = scoreModeActive && makingMarks &&
        std::abs(car.speed) > 7.0f && driftRatio > 0.16f;
    if (scoringDrift) {
        engine.comboGraceSeconds = 1.35f;
        engine.comboBuildSeconds += dt;
        if (engine.comboBuildSeconds >= 1.20f && engine.driftCombo < 8) {
            ++engine.driftCombo;
            engine.comboBuildSeconds -= 1.20f;
        }
        const float style = std::clamp(driftRatio * 0.68f +
                                       lateralRatio * 0.32f, 0.0f, 1.0f);
        const float pointsPerSecond =
            (std::abs(car.speed) * 0.34f + style * 18.0f +
             car.skidAmount * 11.0f) * style * static_cast<float>(engine.driftCombo);
        engine.scoreFraction += pointsPerSecond * dt;
        const int earned = static_cast<int>(engine.scoreFraction);
        if (earned > 0) {
            engine.driftScore = std::min(999999999, engine.driftScore + earned);
            engine.scoreFraction -= static_cast<float>(earned);
        }
    } else {
        engine.comboBuildSeconds = 0.0f;
        if (engine.comboGraceSeconds > 0.0f) {
            engine.comboGraceSeconds = std::max(0.0f, engine.comboGraceSeconds - dt);
        } else {
            engine.driftCombo = 1;
        }
        if (engine.selectedDriveMode == 0 || engine.timeAttackComplete)
            engine.driftCombo = 1;
    }
    float wheelX[2]{};
    float wheelZ[2]{};
    rearWheelWorldPositions(engine, wheelX, wheelZ);
    if (makingMarks) {
        for (int side = 0; side < 2; ++side) {
            const std::size_t i = static_cast<std::size_t>(side);
            if (engine.rearWheelHistoryValid[i]) {
                const float dx = wheelX[side] - engine.previousRearWheelX[i];
                const float dz = wheelZ[side] - engine.previousRearWheelZ[i];
                if (dx * dx + dz * dz > 0.000004f) {
                    SkidMark& mark = engine.skidMarks[engine.nextSkidMark];
                    mark.startX = engine.previousRearWheelX[i];
                    mark.startZ = engine.previousRearWheelZ[i];
                    mark.endX = wheelX[side];
                    mark.endZ = wheelZ[side];
                    mark.age = 0.0f;
                    engine.nextSkidMark = (engine.nextSkidMark + 1) %
                                          engine.skidMarks.size();
                }
            }
            engine.previousRearWheelX[i] = wheelX[side];
            engine.previousRearWheelZ[i] = wheelZ[side];
            engine.rearWheelHistoryValid[i] = true;
        }
    } else {
        engine.rearWheelHistoryValid.fill(false);
    }
    for (SkidMark& mark : engine.skidMarks) {
        if (mark.age < 30.0f) mark.age += dt;
    }

    auto emitParticle = [&engine](float x, float y, float z,
                                  float vx, float vy, float vz,
                                  float life, float size, int effectType, float seed) {
        const std::size_t index = engine.nextParticle;
        GpuParticle& particle = engine.particles[index];
        particle.positionLife[0] = x;
        particle.positionLife[1] = y;
        particle.positionLife[2] = z;
        particle.positionLife[3] = life;
        particle.velocitySize[0] = vx;
        particle.velocitySize[1] = vy;
        particle.velocitySize[2] = vz;
        particle.velocitySize[3] = size;
        particle.effectData[0] = static_cast<float>(effectType);
        particle.effectData[1] = seed;
        particle.effectData[2] = 0.0f;
        particle.effectData[3] = 0.0f;
        engine.particleDirty[index] = true;
        engine.nextParticle = (index + 1) % kParticleCount;
    };

    engine.particleEmitTimer += dt;
    if (makingMarks && engine.particleEmitTimer >= 0.040f) {
        engine.particleEmitTimer = 0.0f;
        for (int side = 0; side < 2; ++side) {
            const float sign = side == 0 ? -1.0f : 1.0f;
            const float kick = sign * (0.14f + driftRatio * 0.30f);
            const float seedBase = static_cast<float>(
                (engine.nextParticle * 37u + static_cast<std::size_t>(side) * 19u) % 100u) /
                100.0f;
            // Two slightly offset puffs per rear wheel create depth when their soft
            // sprites overlap, while keeping the emitter anchored to the tire contact.
            for (int layer = 0; layer < 2; ++layer) {
                const float layerOffset = static_cast<float>(layer) * 0.12f;
                const float spread = sign * (0.035f + layerOffset * 0.35f);
                emitParticle(wheelX[side] + std::cos(car.yaw) * spread,
                    0.16f + layerOffset, wheelZ[side] - std::sin(car.yaw) * spread,
                    -car.velocityX * 0.035f + std::cos(car.yaw) * kick,
                    0.30f + driftRatio * 0.18f + layerOffset * 0.45f,
                    -car.velocityZ * 0.035f - std::sin(car.yaw) * kick,
                    1.18f + layerOffset,
                    10.5f + static_cast<float>(layer) * 3.2f +
                        static_cast<float>((engine.nextParticle + 3u) % 4u),
                    0, seedBase + static_cast<float>(layer) * 0.17f);
            }
            emitParticle(wheelX[side], 0.08f, wheelZ[side],
                -car.velocityX * 0.018f + std::cos(car.yaw) * kick * 0.55f,
                0.12f + driftRatio * 0.08f,
                -car.velocityZ * 0.018f - std::sin(car.yaw) * kick * 0.55f,
                0.62f, 5.5f + static_cast<float>(engine.nextParticle % 3u),
                2, seedBase);
        }
    }
    if ((boundaryCollision || trafficCollision) && velocityMagnitude > 2.0f) {
        for (int i = 0; i < 4; ++i) {
            const float side = (i & 1) == 0 ? -1.0f : 1.0f;
            const float seed = static_cast<float>(
                (engine.nextParticle * 29u + static_cast<std::size_t>(i) * 13u) % 100u) /
                100.0f;
            emitParticle(car.x, 0.28f, car.z,
                side * (0.8f + static_cast<float>(i) * 0.22f),
                1.0f + static_cast<float>(i % 3) * 0.35f,
                (i < 2 ? -1.0f : 1.0f) * 0.9f,
                0.34f, 7.0f + static_cast<float>(i),
                1, seed);
        }
    }


    engine.audio.setEngineSpeed(std::abs(car.speed) / 30.0f);
    engine.audio.setSkidAmount(car.skidAmount);
    engine.audio.setMusicScene(
        car.skidAmount > 0.16f && std::abs(car.speed) > 6.0f
            ? AudioMusicScene::Drift
            : AudioMusicScene::Menu);
    publishDriveModeTelemetry(engine);
}
void destroyEgl(EglState& state) {
    if (state.display != EGL_NO_DISPLAY) {
        eglMakeCurrent(state.display, EGL_NO_SURFACE,
                       EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (state.context != EGL_NO_CONTEXT) {
            eglDestroyContext(state.display, state.context);
        }
        if (state.surface != EGL_NO_SURFACE) {
            eglDestroySurface(state.display, state.surface);
        }
        eglTerminate(state.display);
    }
    state = EglState{};
}

bool createEgl(ANativeWindow* window, EglState& state) {
    writeStartupStage("native: EGL initialization started");
    if (window == nullptr) {
        LOGE("Cannot create EGL without a native window");
        return false;
    }

    state.display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (state.display == EGL_NO_DISPLAY) {
        LOGE("eglGetDisplay failed: 0x%x", eglGetError());
        destroyEgl(state);
        return false;
    }
    if (!eglInitialize(state.display, nullptr, nullptr)) {
        LOGE("eglInitialize failed: 0x%x", eglGetError());
        destroyEgl(state);
        return false;
    }
    if (!eglBindAPI(EGL_OPENGL_ES_API)) {
        LOGE("eglBindAPI failed: 0x%x", eglGetError());
        destroyEgl(state);
        return false;
    }

    const EGLint configAttributes[] = {
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT_KHR,
        EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8,
        EGL_ALPHA_SIZE, 8,
        EGL_DEPTH_SIZE, 24, EGL_NONE
    };
    EGLConfig config = nullptr;
    EGLint configCount = 0;
    if (!eglChooseConfig(state.display, configAttributes,
                         &config, 1, &configCount) || configCount < 1) {
        // A few GLES 3 devices expose only 16-bit depth; retain depth testing there.
        const EGLint fallbackDepthAttributes[] = {
            EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT_KHR,
            EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
            EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8,
            EGL_ALPHA_SIZE, 8, EGL_DEPTH_SIZE, 16, EGL_NONE
        };
        if (!eglChooseConfig(state.display, fallbackDepthAttributes,
                             &config, 1, &configCount) || configCount < 1) {
            LOGE("No GLES3 window config with 24-bit or 16-bit depth: 0x%x", eglGetError());
            destroyEgl(state);
            return false;
        }
        LOGW("24-bit EGL depth unavailable; using 16-bit depth buffer");
    }

    state.surface = eglCreateWindowSurface(state.display, config, window, nullptr);
    if (state.surface == EGL_NO_SURFACE) {
        LOGE("eglCreateWindowSurface failed: 0x%x", eglGetError());
        destroyEgl(state);
        return false;
    }

    const EGLint context32[] = {
        EGL_CONTEXT_MAJOR_VERSION_KHR, 3,
        EGL_CONTEXT_MINOR_VERSION_KHR, 2,
        EGL_NONE
    };
    state.context = eglCreateContext(
        state.display, config, EGL_NO_CONTEXT, context32);
    if (state.context == EGL_NO_CONTEXT) {
        LOGI("OpenGL ES 3.2 unavailable; trying ES 3.1");
        const EGLint context31[] = {
            EGL_CONTEXT_MAJOR_VERSION_KHR, 3,
            EGL_CONTEXT_MINOR_VERSION_KHR, 1,
            EGL_NONE
        };
        state.context = eglCreateContext(
            state.display, config, EGL_NO_CONTEXT, context31);
    }
    if (state.context == EGL_NO_CONTEXT) {
        LOGI("OpenGL ES 3.1 unavailable; trying ES 3.0");
        const EGLint context30[] = {
            EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE
        };
        state.context = eglCreateContext(
            state.display, config, EGL_NO_CONTEXT, context30);
    }
    if (state.context == EGL_NO_CONTEXT) {
        LOGE("Could not create ES 3.2, ES 3.1 or ES 3.0 context: 0x%x", eglGetError());
        destroyEgl(state);
        return false;
    }
    if (!eglMakeCurrent(state.display, state.surface,
                        state.surface, state.context)) {
        LOGE("eglMakeCurrent failed: 0x%x", eglGetError());
        destroyEgl(state);
        return false;
    }

    const char* version = reinterpret_cast<const char*>(glGetString(GL_VERSION));
    EGLint depthBits = 0;
    eglGetConfigAttrib(state.display, config, EGL_DEPTH_SIZE, &depthBits);
    LOGI("EGL initialized. OpenGL: %s; depth=%d-bit",
         version ? version : "unknown", depthBits);
    writeStartupStage("native: EGL initialized");
    return true;
}

void handleAppCommand(android_app* app, std::int32_t command) {
    auto* engine = static_cast<EngineState*>(app->userData);
    if (engine == nullptr) return;

    switch (command) {
        case APP_CMD_INIT_WINDOW:
            engine->hasWindow = app->window != nullptr;
            LOGI("GameActivity window initialized");
            break;
        case APP_CMD_TERM_WINDOW:
            engine->hasWindow = false;
            releaseRenderer(engine->renderer);
            destroyEgl(engine->egl);
            LOGI("GameActivity window terminated; EGL released");
            break;
        case APP_CMD_PAUSE:
            engine->paused = true;
            gThrottle.store(0.0f);
            gReverse.store(0.0f);
            gSteering.store(0.0f);
            gHandbrake.store(0.0f);
            engine->audio.setPaused(true);
            engine->physicsAccumulator = 0.0f;
            releaseRenderer(engine->renderer);
            destroyEgl(engine->egl);
            LOGI("Game paused; EGL released and audio muted");
            break;
        case APP_CMD_RESUME:
            engine->paused = false;
            engine->audio.setPaused(gUserPaused.load(std::memory_order_relaxed));
            LOGI("Game resumed; EGL will be recreated if needed");
            break;
        default:
            break;
    }
}
} // namespace

extern "C" void android_main(android_app* app) {
    writeStartupStage("native: android_main entered");
    EngineState engine;
    app->userData = &engine;
    app->onAppCmd = handleAppCommand;

    AAssetManager* assets =
        app->activity != nullptr ? app->activity->assetManager : nullptr;
    writeStartupStage("native: model loading started");
    engine.selectedCarIndex = std::max(0, std::min(
        static_cast<int>(kCarModelNames.size()) - 1,
        gSelectedCarIndex.load(std::memory_order_relaxed)));
    const std::string initialCarPath = carAssetPath(engine.selectedCarIndex);
    const bool modelLoaded =
        loadGlbModel(assets, initialCarPath.c_str(), engine.playerCar);
    if (!modelLoaded) makeFallbackVehicle(engine.playerCar);
    cacheRearWheelOffsets(engine);
    refreshVehicleFootprint(engine);
    writeStartupStage(modelLoaded
        ? "native: selected vehicle loaded"
        : "native: selected vehicle fallback loaded");

    engine.selectedDriveMode = std::clamp(
        gSelectedDriveMode.load(std::memory_order_relaxed), 0, 2);
    engine.selectedMapIndex = std::clamp(
        gSelectedMapIndex.load(std::memory_order_relaxed), 0, 2);
    loadMapSelection(engine, assets, engine.selectedMapIndex);

    writeStartupStage("native: audio asset loading started");
    AudioAssetMap audioMap;
    (void)loadAudioAssetMap(assets, "audio/audio_map.json", audioMap);

    std::array<const AudioClip*, 6> engineClipPointers{};
    int loadedEngineLayers = 0;
    for (std::size_t i = 0; i < engine.engineLayers.size(); ++i) {
        if (loadAudioClip(assets, audioMap.engineLayers[i].c_str(),
                          engine.engineLayers[i])) {
            engineClipPointers[i] = &engine.engineLayers[i];
            ++loadedEngineLayers;
        }
    }

    const bool skidLoaded = !audioMap.tireSkidLoop.empty() &&
        loadAudioClip(assets, audioMap.tireSkidLoop.c_str(), engine.tireSkid);
    engine.audio.setEngineLayers(engineClipPointers);
    engine.audio.setSkidClip(skidLoaded ? &engine.tireSkid : nullptr);

    const bool menuMusicStarted =
        engine.menuMusic.start(assets, audioMap.menuMusic.c_str(), true);
    const bool driftMusicStarted =
        engine.driftMusic.start(assets, audioMap.driftMusic.c_str(), true);

    std::array<StreamingMp3*, 7> raceCuePointers{};
    int raceCuesStarted = 0;
    for (std::size_t i = 0; i < engine.raceCues.size(); ++i) {
        if (!audioMap.raceEvents[i].empty() &&
            engine.raceCues[i].start(assets, audioMap.raceEvents[i].c_str(), false)) {
            raceCuePointers[i] = &engine.raceCues[i];
            ++raceCuesStarted;
        }
    }

    engine.audio.setMusicStreams(&engine.menuMusic, &engine.driftMusic);
    engine.audio.setRaceCueStreams(raceCuePointers);
    engine.audio.setMusicVolume(gMusicVolume.load(std::memory_order_relaxed));
    engine.audio.setSfxVolume(gGameVolume.load(std::memory_order_relaxed));
    engine.audio.setMusicScene(AudioMusicScene::Menu);

    bool sfxBankAvailable = false;
    if (!audioMap.unassignedSfx.empty() && assets != nullptr) {
        AAsset* sfxBank = AAssetManager_open(
            assets, audioMap.unassignedSfx.c_str(), AASSET_MODE_STREAMING);
        if (sfxBank != nullptr) {
            sfxBankAvailable = true;
            LOGI("Scribe's CC0 SuperTuxKart SFX bank is packaged (%lld bytes); not auto-played",
                 static_cast<long long>(AAsset_getLength(sfxBank)));
            AAsset_close(sfxBank);
        }
    }

    engine.audio.setEngineSpeed(0.0f);
    engine.audio.setSkidAmount(0.0f);
    engine.audio.setPaused(gUserPaused.load(std::memory_order_relaxed));
    writeStartupStage("native: audio output starting");
    const bool audioOutputStarted = engine.audio.start();
    writeStartupStage("native: audio initialization completed");

    LOGI("Asset startup: vehicle=%s vertices=%zu parts=%zu texture=%s (%dx%d), engine=%d/6, skid=%s, menu=%s, drift=%s, race_cues=%d/6, sfx_bank=%s, oboe=%s",
         kCarModelNames[engine.selectedCarIndex],
         engine.playerCar.vertices.size(),
         engine.playerCar.parts.size(),
         engine.playerCar.hasTexture ? "loaded" : "fallback",
         engine.playerCar.textureWidth,
         engine.playerCar.textureHeight,
         loadedEngineLayers,
         skidLoaded ? "ready" : "silent",
         menuMusicStarted ? "streaming" : "silent",
         driftMusicStarted ? "streaming" : "silent",
         raceCuesStarted,
         sfxBankAvailable ? "available/not autoplayed" : "missing",
         audioOutputStarted ? "started" : "silent");

    writeStartupStage("native: startup completed; entering game loop");
    auto previousFrame = std::chrono::steady_clock::now();
    while (app->destroyRequested == 0) {
        int events = 0;
        android_poll_source* source = nullptr;
        const int timeoutMs =
            engine.hasWindow && !engine.paused && engine.egl.context != EGL_NO_CONTEXT
                ? 0 : 100;
        const int result = ALooper_pollOnce(
            timeoutMs, nullptr, &events, reinterpret_cast<void**>(&source));
        if (result >= 0 && source != nullptr) source->process(app, source);

        if (!engine.hasWindow || engine.paused || app->window == nullptr) {
            previousFrame = std::chrono::steady_clock::now();
            continue;
        }

        if (engine.egl.context == EGL_NO_CONTEXT) {
            if (!createEgl(app->window, engine.egl)) {
                writeStartupStage("native: EGL initialization failed");
                std::this_thread::sleep_for(std::chrono::milliseconds(150));
                continue;
            }
        }

        const int requestedMode = std::clamp(
            gSelectedDriveMode.load(std::memory_order_relaxed), 0, 2);
        if (requestedMode != engine.selectedDriveMode) {
            resetDriveModeSession(engine, requestedMode);
            LOGI("Drive mode changed to %d", requestedMode);
        }

        const int requestedMap = std::clamp(
            gSelectedMapIndex.load(std::memory_order_relaxed), 0, 2);
        if (requestedMap != engine.selectedMapIndex) {
            loadMapSelection(engine, assets, requestedMap);
            releaseRenderer(engine.renderer);
            LOGI("Selected map changed to %d", requestedMap);
        }

        const int requestedCar = std::max(0, std::min(
            static_cast<int>(kCarModelNames.size()) - 1,
            gSelectedCarIndex.load(std::memory_order_relaxed)));
        if (requestedCar != engine.selectedCarIndex) {
            const std::string requestedPath = carAssetPath(requestedCar);
            ModelAsset newCar;
            if (loadGlbModel(assets, requestedPath.c_str(), newCar)) {
                engine.playerCar = std::move(newCar);
                engine.selectedCarIndex = requestedCar;
                cacheRearWheelOffsets(engine);
                refreshVehicleFootprint(engine);
                engine.vehicle.speed = 0.0f;
                engine.vehicle.driftAngle = 0.0f;
                for (GpuParticle& particle : engine.particles) {
                    particle.positionLife[3] = 0.0f;
                }
                engine.particleDirty.fill(false);
                for (SkidMark& mark : engine.skidMarks) mark.age = 99.0f;
                releaseRenderer(engine.renderer);
                LOGI("Selected vehicle changed to %s",
                     kCarModelNames[engine.selectedCarIndex]);
                writeStartupStage("native: selected vehicle changed");
            } else {
                LOGW("Could not load selected vehicle: %s", requestedPath.c_str());
            }
        }

        if (!engine.renderer.ready && engine.egl.context != EGL_NO_CONTEXT) {
            if (!initializeRenderer(engine.playerCar, engine.trackMap,
                                    engine.mapObjects, engine.particles,
                                    engine.selectedMapIndex, engine.renderer)) {
                writeStartupStage("native: shader or renderer initialization failed");
                LOGE("Vehicle renderer initialization failed; clear-only fallback active");
            }
        }

        const auto now = std::chrono::steady_clock::now();
        const float rawDelta = std::chrono::duration<float>(now - previousFrame).count();
        previousFrame = now;
        const float frameDelta = std::clamp(rawDelta, 0.0f, tuning::kMaxFrameDelta);
        engine.frameDeltaSeconds = frameDelta;
        engine.audio.setMusicVolume(gMusicVolume.load(std::memory_order_relaxed));
        engine.audio.setSfxVolume(gGameVolume.load(std::memory_order_relaxed));
        const bool userPaused = gUserPaused.load(std::memory_order_relaxed);
        engine.audio.setPaused(userPaused);
        if (userPaused) {
            engine.physicsAccumulator = 0.0f;
        } else {
            engine.physicsAccumulator += frameDelta;
            int steps = 0;
            while (engine.physicsAccumulator >= tuning::kFixedPhysicsStep &&
                   steps < tuning::kMaxPhysicsStepsPerFrame) {
                updateVehicle(engine, tuning::kFixedPhysicsStep);
                engine.physicsAccumulator -= tuning::kFixedPhysicsStep;
                ++steps;
            }
            // Discard stale backlog after OS stalls to avoid a spiral of death.
            if (steps == tuning::kMaxPhysicsStepsPerFrame &&
                engine.physicsAccumulator >= tuning::kFixedPhysicsStep) {
                engine.physicsAccumulator = std::fmod(
                    engine.physicsAccumulator, tuning::kFixedPhysicsStep);
            }
        }
        updateCameraRig(engine, frameDelta);
        drawFrame(engine.egl, engine.renderer, engine.playerCar,
                  engine.vehicle, engine);

        if (!eglSwapBuffers(engine.egl.display, engine.egl.surface)) {
            const EGLint error = eglGetError();
            LOGE("eglSwapBuffers failed: 0x%x; rebuilding EGL", error);
            releaseRenderer(engine.renderer);
            destroyEgl(engine.egl);
            if (error != EGL_CONTEXT_LOST &&
                error != EGL_BAD_SURFACE &&
                error != EGL_BAD_NATIVE_WINDOW) {
                std::this_thread::sleep_for(std::chrono::milliseconds(150));
            }
        }
    }

    engine.audio.stop();
    engine.menuMusic.stop();
    engine.driftMusic.stop();
    for (auto& cue : engine.raceCues) cue.stop();
    releaseRenderer(engine.renderer);
    destroyEgl(engine.egl);
    app->userData = nullptr;
    writeStartupStage("native: clean shutdown");
    LOGI("NeonDrift native loop stopped");
}

extern "C" JNIEXPORT void JNICALL
Java_com_drezz_neondrift_MainActivity_nativeSetControls(
    JNIEnv*, jclass, jfloat throttle, jfloat reverse,
    jfloat steering, jfloat handbrake) {
    gThrottle.store(std::max(0.0f, std::min(1.0f, throttle)),
                    std::memory_order_relaxed);
    gReverse.store(std::max(0.0f, std::min(1.0f, reverse)),
                 std::memory_order_relaxed);
    gSteering.store(std::max(-1.0f, std::min(1.0f, steering)),
                    std::memory_order_relaxed);
    gHandbrake.store(std::max(0.0f, std::min(1.0f, handbrake)),
                     std::memory_order_relaxed);
}

extern "C" JNIEXPORT void JNICALL
Java_com_drezz_neondrift_MainActivity_nativeSelectCar(
    JNIEnv*, jclass, jint index) {
    gSelectedCarIndex.store(std::max(0, std::min(
        static_cast<int>(kCarModelNames.size()) - 1, static_cast<int>(index))),
        std::memory_order_relaxed);
}

extern "C" JNIEXPORT void JNICALL
Java_com_drezz_neondrift_MainActivity_nativeSelectMap(
    JNIEnv*, jclass, jint index) {
    gSelectedMapIndex.store(std::clamp(static_cast<int>(index), 0, 2),
                            std::memory_order_relaxed);
}

extern "C" JNIEXPORT void JNICALL
Java_com_drezz_neondrift_MainActivity_nativeSelectDriveMode(
    JNIEnv*, jclass, jint index) {
    gSelectedDriveMode.store(std::clamp(static_cast<int>(index), 0, 2),
                             std::memory_order_relaxed);
}

extern "C" JNIEXPORT jint JNICALL
Java_com_drezz_neondrift_MainActivity_nativeGetDriftScore(JNIEnv*, jclass) {
    return gHudDriftScore.load(std::memory_order_relaxed);
}

extern "C" JNIEXPORT jint JNICALL
Java_com_drezz_neondrift_MainActivity_nativeGetDriftCombo(JNIEnv*, jclass) {
    return gHudDriftCombo.load(std::memory_order_relaxed);
}

extern "C" JNIEXPORT jint JNICALL
Java_com_drezz_neondrift_MainActivity_nativeGetSpeedKph(JNIEnv*, jclass) {
    return gHudSpeedKph.load(std::memory_order_relaxed);
}

extern "C" JNIEXPORT jlong JNICALL
Java_com_drezz_neondrift_MainActivity_nativeGetModeElapsedMillis(JNIEnv*, jclass) {
    return static_cast<jlong>(
        gHudModeElapsedMillis.load(std::memory_order_relaxed));
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_drezz_neondrift_MainActivity_nativeIsTimeAttackComplete(JNIEnv*, jclass) {
    return gHudTimeAttackComplete.load(std::memory_order_relaxed)
        ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT void JNICALL
Java_com_drezz_neondrift_MainActivity_nativeSetPaused(JNIEnv*,jclass,jboolean paused){
    gUserPaused.store(paused==JNI_TRUE,std::memory_order_relaxed);
    if(paused==JNI_TRUE){gThrottle.store(0.0f);gReverse.store(0.0f);gSteering.store(0.0f);gHandbrake.store(0.0f);}
}
extern "C" JNIEXPORT void JNICALL
Java_com_drezz_neondrift_MainActivity_nativeSetAudioVolumes(JNIEnv*,jclass,jfloat music,jfloat game){
    gMusicVolume.store(std::max(0.0f,std::min(1.0f,music)),std::memory_order_relaxed);
    gGameVolume.store(std::max(0.0f,std::min(1.0f,game)),std::memory_order_relaxed);
}
extern "C" JNIEXPORT void JNICALL
Java_com_drezz_neondrift_MainActivity_nativeSetGraphicsOptions(JNIEnv*,jclass,jboolean fxaa,jboolean msaa){
    gFxaaEnabled.store(fxaa==JNI_TRUE,std::memory_order_relaxed);
    gMsaaEnabled.store(msaa==JNI_TRUE,std::memory_order_relaxed);
}
extern "C" JNIEXPORT void JNICALL
Java_com_drezz_neondrift_MainActivity_nativeSetVisualOptions(
    JNIEnv*, jclass, jint shadowQuality, jboolean sgsrEnabled) {
    gShadowQuality.store(std::clamp(static_cast<int>(shadowQuality), 0, 2),
                         std::memory_order_relaxed);
    gSgsrEnabled.store(sgsrEnabled == JNI_TRUE, std::memory_order_relaxed);
}
extern "C" JNIEXPORT void JNICALL
Java_com_drezz_neondrift_MainActivity_nativeSetVehicleCustomization(
    JNIEnv*, jclass, jint paintIndex, jint wheelIndex, jint neonIndex,
    jint engineLevel, jint gripLevel) {
    gVehiclePaintIndex.store(std::clamp(static_cast<int>(paintIndex), 0, 5),
                             std::memory_order_relaxed);
    gVehicleWheelIndex.store(std::clamp(static_cast<int>(wheelIndex), 0, 4),
                             std::memory_order_relaxed);
    gVehicleNeonIndex.store(std::clamp(static_cast<int>(neonIndex), 0, 4),
                            std::memory_order_relaxed);
    gEngineUpgradeLevel.store(std::clamp(static_cast<int>(engineLevel), 0, 3),
                              std::memory_order_relaxed);
    gGripUpgradeLevel.store(std::clamp(static_cast<int>(gripLevel), 0, 3),
                            std::memory_order_relaxed);
}

extern "C" JNIEXPORT void JNICALL
Java_com_drezz_neondrift_MainActivity_nativeSetCameraOffset(JNIEnv*,jclass,jfloat x,jfloat z){
    gCameraOffsetX.store(std::max(-10.0f,std::min(10.0f,x)),std::memory_order_relaxed);
    gCameraOffsetZ.store(std::max(-10.0f,std::min(10.0f,z)),std::memory_order_relaxed);
}
extern "C" JNIEXPORT void JNICALL
Java_com_drezz_neondrift_MainActivity_nativeSetCrashStagePath(
    JNIEnv* env, jclass, jstring path) {
    if (env == nullptr || path == nullptr) return;
    const char* utfPath = env->GetStringUTFChars(path, nullptr);
    if (utfPath == nullptr) return;
    gStartupStagePath.assign(utfPath);
    env->ReleaseStringUTFChars(path, utfPath);
    writeStartupStage("native: library loaded; awaiting android_main");
}
