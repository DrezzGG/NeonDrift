#include <android/log.h>
#include <android/asset_manager.h>
#include <android/native_window.h>
#include <jni.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>

#include "game-activity/native_app_glue/android_native_app_glue.h"
#include "AssetLoader.h"
#include "AudioEngine.h"
#include "StreamingMp3.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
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
std::atomic<float> gBrake{0.0f};
std::atomic<float> gSteering{0.0f};
std::atomic<float> gHandbrake{0.0f};

std::string gStartupStagePath;

void writeStartupStage(const char* stage) {
    if (gStartupStagePath.empty() || stage == nullptr) return;
    const int fd = open(gStartupStagePath.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) return;
    const std::size_t length = std::strlen(stage);
    const char newline = '\\n';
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
    float speed = 0.0f;
    float driftAngle = 0.0f;
    float skidAmount = 0.0f;
};

struct RendererState {
    GLuint program = 0;
    GLuint vertexBuffer = 0;
    GLuint indexBuffer = 0;
    GLuint texture = 0;
    std::vector<GLuint> showcaseVertexBuffers;
    std::vector<GLuint> showcaseIndexBuffers;
    GLuint groundVertexBuffer = 0;
    GLuint groundIndexBuffer = 0;
    GLint viewProjectionLocation = -1;
    GLint modelLocation = -1;
    GLint hasTextureLocation = -1;
    GLint tintLocation = -1;
    GLint samplerLocation = -1;
    bool ready = false;
};

struct EngineState {
    EglState egl;
    RendererState renderer;
    bool hasWindow = false;
    bool paused = true;
    ModelAsset playerCar;
    std::vector<ModelAsset> showcaseCars;
    VehicleState vehicle;
    std::array<AudioClip, 6> engineLayers;
    AudioClip tireSkid;
    AudioEngine audio;
    StreamingMp3 menuMusic;
    StreamingMp3 driftMusic;
    std::array<StreamingMp3, 7> raceCues;
};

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

void mat4RotationY(float angle, float output[16]) {
    mat4Identity(output);
    const float c = std::cos(angle);
    const float s = std::sin(angle);
    output[0] = c;
    output[2] = -s;
    output[8] = s;
    output[10] = c;
}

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
    if (renderer.vertexBuffer != 0) glDeleteBuffers(1, &renderer.vertexBuffer);
    if (renderer.indexBuffer != 0) glDeleteBuffers(1, &renderer.indexBuffer);
    for (GLuint buffer : renderer.showcaseVertexBuffers) {
        if (buffer != 0) glDeleteBuffers(1, &buffer);
    }
    for (GLuint buffer : renderer.showcaseIndexBuffers) {
        if (buffer != 0) glDeleteBuffers(1, &buffer);
    }
    if (renderer.groundVertexBuffer != 0)
        glDeleteBuffers(1, &renderer.groundVertexBuffer);
    if (renderer.groundIndexBuffer != 0)
        glDeleteBuffers(1, &renderer.groundIndexBuffer);
    if (renderer.program != 0) glDeleteProgram(renderer.program);
    renderer = RendererState{};
}

bool initializeRenderer(const ModelAsset& model,
                        const std::vector<ModelAsset>& showcaseCars,
                        RendererState& renderer) {
    writeStartupStage("native: renderer and shader initialization started");
    static const char* vertexSource = R"(
        #version 300 es
        layout(location = 0) in vec3 aPosition;
        layout(location = 1) in vec3 aNormal;
        layout(location = 2) in vec2 aTexCoord;
        uniform mat4 uViewProjection;
        uniform mat4 uModel;
        out vec3 vNormal;
        out vec2 vTexCoord;
        void main() {
            vec4 worldPosition = uModel * vec4(aPosition, 1.0);
            gl_Position = uViewProjection * worldPosition;
            vNormal = mat3(uModel) * aNormal;
            vTexCoord = aTexCoord;
        }
    )";
    static const char* fragmentSource = R"(
        #version 300 es
        precision mediump float;
        in vec3 vNormal;
        in vec2 vTexCoord;
        uniform sampler2D uTexture;
        uniform int uHasTexture;
        uniform vec3 uTint;
        out vec4 outColor;
        void main() {
            vec3 baseColor = uHasTexture == 1
                ? texture(uTexture, vTexCoord).rgb
                : uTint;
            float light = 0.34 + 0.66 * max(
                dot(normalize(vNormal), normalize(vec3(-0.35, 0.85, 0.42))), 0.0);
            outColor = vec4(
                uHasTexture == 1 ? baseColor * light : baseColor,
                1.0);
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
    renderer.samplerLocation = glGetUniformLocation(renderer.program, "uTexture");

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

    renderer.showcaseVertexBuffers.assign(showcaseCars.size(), 0);
    renderer.showcaseIndexBuffers.assign(showcaseCars.size(), 0);
    for (std::size_t i = 0; i < showcaseCars.size(); ++i) {
        const ModelAsset& displayCar = showcaseCars[i];
        if (displayCar.vertices.empty() || displayCar.indices.empty()) continue;

        glGenBuffers(1, &renderer.showcaseVertexBuffers[i]);
        glBindBuffer(GL_ARRAY_BUFFER, renderer.showcaseVertexBuffers[i]);
        glBufferData(GL_ARRAY_BUFFER,
                     static_cast<GLsizeiptr>(
                         displayCar.vertices.size() * sizeof(ModelVertex)),
                     displayCar.vertices.data(), GL_STATIC_DRAW);

        glGenBuffers(1, &renderer.showcaseIndexBuffers[i]);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, renderer.showcaseIndexBuffers[i]);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                     static_cast<GLsizeiptr>(
                         displayCar.indices.size() * sizeof(std::uint32_t)),
                     displayCar.indices.data(), GL_STATIC_DRAW);
    }

    if (model.hasTexture && model.textureWidth > 0 && model.textureHeight > 0 &&
        !model.textureRgba.empty()) {
        glGenTextures(1, &renderer.texture);
        glBindTexture(GL_TEXTURE_2D, renderer.texture);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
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

    renderer.ready = renderer.program != 0 &&
                     renderer.vertexBuffer != 0 &&
                     renderer.indexBuffer != 0;
    writeStartupStage(renderer.ready
        ? "native: renderer initialized"
        : "native: renderer initialization incomplete");
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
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
                       RendererState& renderer) {
    if (vertexBuffer == 0 || indexBuffer == 0) return;
    glBindBuffer(GL_ARRAY_BUFFER, vertexBuffer);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, indexBuffer);
    bindVertexLayout();

    for (const ModelPart& part : model.parts) {
        float modelTransform[16];
        mat4Multiply(transform, part.nodeTransform, modelTransform);
        glUniformMatrix4fv(renderer.modelLocation, 1, GL_FALSE,
                           modelTransform);
        const std::uintptr_t byteOffset =
            static_cast<std::uintptr_t>(part.firstIndex) * sizeof(std::uint32_t);
        glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(part.indexCount),
                       GL_UNSIGNED_INT,
                       reinterpret_cast<const void*>(byteOffset));
    }
}

void drawFrame(EglState& egl, RendererState& renderer,
               const ModelAsset& car,
               const std::vector<ModelAsset>& showcaseCars,
               const VehicleState& vehicle) {
    EGLint width = 0;
    EGLint height = 0;
    eglQuerySurface(egl.display, egl.surface, EGL_WIDTH, &width);
    eglQuerySurface(egl.display, egl.surface, EGL_HEIGHT, &height);
    if (width <= 0 || height <= 0) return;

    glViewport(0, 0, width, height);
    glClearColor(0.985f, 0.99f, 1.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (!renderer.ready) return;

    const float forwardX = std::sin(vehicle.yaw);
    const float forwardZ = std::cos(vehicle.yaw);
    const Vec3 eye{
        vehicle.x - forwardX * 7.2f,
        4.0f,
        vehicle.z - forwardZ * 7.2f
    };
    const Vec3 target{
        vehicle.x + forwardX * 1.2f,
        0.52f,
        vehicle.z + forwardZ * 1.2f
    };
    const Vec3 up{0.0f, 1.0f, 0.0f};
    float projection[16], view[16], viewProjection[16];
    mat4Perspective(52.0f * kPi / 180.0f,
                    static_cast<float>(width) / static_cast<float>(height),
                    0.1f, 180.0f, projection);
    mat4LookAt(eye, target, up, view);
    mat4Multiply(projection, view, viewProjection);

    glUseProgram(renderer.program);
    glUniformMatrix4fv(renderer.viewProjectionLocation, 1, GL_FALSE,
                       viewProjection);
    glUniform1i(renderer.samplerLocation, 0);
    glActiveTexture(GL_TEXTURE0);

    // A simple asphalt pad keeps the first playable test scene grounded.
    glBindBuffer(GL_ARRAY_BUFFER, renderer.groundVertexBuffer);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, renderer.groundIndexBuffer);
    bindVertexLayout();
    float groundModel[16];
    mat4Translation(vehicle.x, 0.0f, vehicle.z, groundModel);
    glUniformMatrix4fv(renderer.modelLocation, 1, GL_FALSE, groundModel);
    glUniform1i(renderer.hasTextureLocation, 0);
    glUniform3f(renderer.tintLocation, 0.985f, 0.99f, 1.0f);
    glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, nullptr);

    if (renderer.texture != 0) glBindTexture(GL_TEXTURE_2D, renderer.texture);
    glUniform1i(renderer.hasTextureLocation, renderer.texture != 0 ? 1 : 0);
    glUniform3f(renderer.tintLocation, 1.0f, 1.0f, 1.0f);

    float translation[16], rotation[16], carTransform[16];
    mat4Translation(vehicle.x, 0.0f, vehicle.z, translation);
    mat4RotationY(vehicle.yaw + vehicle.driftAngle, rotation);
    mat4Multiply(translation, rotation, carTransform);
    drawModelGeometry(car, renderer.vertexBuffer, renderer.indexBuffer,
                      carTransform, renderer);

    // Display the remaining Kenney vehicles in two showroom lanes.
    const float columnPositions[4] = {-14.0f, -7.0f, 7.0f, 14.0f};
    for (std::size_t i = 0; i < showcaseCars.size(); ++i) {
        if (i >= renderer.showcaseVertexBuffers.size() ||
            i >= renderer.showcaseIndexBuffers.size()) {
            break;
        }
        const float x = columnPositions[i % 4];
        const float z = 12.0f + static_cast<float>(i / 4) * 10.5f;
        float displayTranslation[16], displayRotation[16], displayTransform[16];
        mat4Translation(x, 0.0f, z, displayTranslation);
        mat4RotationY(0.0f, displayRotation);
        mat4Multiply(displayTranslation, displayRotation, displayTransform);
        drawModelGeometry(showcaseCars[i],
                          renderer.showcaseVertexBuffers[i],
                          renderer.showcaseIndexBuffers[i],
                          displayTransform, renderer);
    }
}

void updateVehicle(EngineState& engine, float deltaSeconds) {
    const float dt = std::max(0.0f, std::min(0.05f, deltaSeconds));
    if (dt <= 0.0f) return;

    const float throttle = std::max(0.0f, std::min(1.0f,
        gThrottle.load(std::memory_order_relaxed)));
    const float brake = std::max(0.0f, std::min(1.0f,
        gBrake.load(std::memory_order_relaxed)));
    const float steering = std::max(-1.0f, std::min(1.0f,
        gSteering.load(std::memory_order_relaxed)));
    const float handbrake = std::max(0.0f, std::min(1.0f,
        gHandbrake.load(std::memory_order_relaxed)));

    VehicleState& car = engine.vehicle;
    const float rollingDrag = 0.65f + car.speed * 0.075f;
    const float acceleration = throttle * 10.5f - brake * 18.0f - rollingDrag;
    car.speed = std::max(0.0f, std::min(30.0f,
        car.speed + acceleration * dt));

    const float steeringAngle = steering * 0.52f;
    const float handbrakeYawBoost = handbrake > 0.5f ? 1.45f : 1.0f;
    const float yawRate =
        (car.speed / 2.75f) * std::tan(steeringAngle) * handbrakeYawBoost;
    car.yaw += yawRate * dt;

    const float speedFactor = std::min(1.0f, car.speed / 8.0f);
    const float targetDrift = steering * speedFactor *
        (handbrake > 0.5f ? 0.55f : 0.065f);
    const float driftResponse = handbrake > 0.5f ? 4.5f : 7.0f;
    car.driftAngle += (targetDrift - car.driftAngle) *
        std::min(1.0f, dt * driftResponse);

    const float travelHeading = car.yaw + car.driftAngle;
    car.x += std::sin(travelHeading) * car.speed * dt;
    car.z += std::cos(travelHeading) * car.speed * dt;

    const float turnSlip = std::abs(steering) * car.speed / 24.0f;
    const float handbrakeSlip = handbrake * std::abs(steering) * car.speed / 22.0f;
    car.skidAmount = std::max(0.0f, std::min(1.0f,
        (turnSlip * 0.18f + handbrakeSlip) * speedFactor));

    engine.audio.setEngineSpeed(car.speed / 30.0f);
    engine.audio.setSkidAmount(car.skidAmount);
    engine.audio.setMusicScene(
        car.skidAmount > 0.16f && car.speed > 6.0f
            ? AudioMusicScene::Drift
            : AudioMusicScene::Menu);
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
        EGL_ALPHA_SIZE, 8, EGL_NONE
    };
    EGLConfig config = nullptr;
    EGLint configCount = 0;
    if (!eglChooseConfig(state.display, configAttributes,
                         &config, 1, &configCount) || configCount < 1) {
        LOGE("No EGL ES3 window config: 0x%x", eglGetError());
        destroyEgl(state);
        return false;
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
        LOGI("OpenGL ES 3.2 unavailable; trying ES 3.0");
        const EGLint context30[] = {
            EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE
        };
        state.context = eglCreateContext(
            state.display, config, EGL_NO_CONTEXT, context30);
    }
    if (state.context == EGL_NO_CONTEXT) {
        LOGE("Could not create ES 3.2 or ES 3.0 context: 0x%x", eglGetError());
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
    LOGI("EGL initialized. OpenGL: %s", version ? version : "unknown");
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
            gBrake.store(0.0f);
            gSteering.store(0.0f);
            gHandbrake.store(0.0f);
            engine->audio.setPaused(true);
            releaseRenderer(engine->renderer);
            destroyEgl(engine->egl);
            LOGI("Game paused; EGL released and audio muted");
            break;
        case APP_CMD_RESUME:
            engine->paused = false;
            engine->audio.setPaused(false);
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
    const bool modelLoaded =
        loadGlbModel(assets, "models/cars/hatchback-sports.glb", engine.playerCar);
    static const std::array<const char*, 24> showcasePaths = {
        "models/cars/ambulance.glb",
        "models/cars/delivery-flat.glb",
        "models/cars/delivery.glb",
        "models/cars/firetruck.glb",
        "models/cars/garbage-truck.glb",
        "models/cars/kart-oobi.glb",
        "models/cars/kart-oodi.glb",
        "models/cars/kart-ooli.glb",
        "models/cars/kart-oopi.glb",
        "models/cars/kart-oozi.glb",
        "models/cars/police.glb",
        "models/cars/race-future.glb",
        "models/cars/race.glb",
        "models/cars/sedan-sports.glb",
        "models/cars/sedan.glb",
        "models/cars/suv-luxury.glb",
        "models/cars/suv.glb",
        "models/cars/taxi.glb",
        "models/cars/tractor-police.glb",
        "models/cars/tractor-shovel.glb",
        "models/cars/tractor.glb",
        "models/cars/truck-flat.glb",
        "models/cars/truck.glb",
        "models/cars/van.glb"
    };
    engine.showcaseCars.reserve(showcasePaths.size());
    int loadedShowcaseCars = 0;
    for (const char* modelPath : showcasePaths) {
        ModelAsset displayCar;
        if (loadGlbModel(assets, modelPath, displayCar)) {
            engine.showcaseCars.push_back(std::move(displayCar));
            ++loadedShowcaseCars;
        } else {
            LOGW("Showroom vehicle could not be loaded: %s", modelPath);
        }
    }
    writeStartupStage(modelLoaded
        ? "native: player model and showroom models loaded"
        : "native: player model fallback; showroom loading attempted");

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
    engine.audio.setMusicVolume(0.72f);
    engine.audio.setSfxVolume(0.88f);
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
    engine.audio.setPaused(true);
    writeStartupStage("native: audio output starting");
    const bool audioOutputStarted = engine.audio.start();
    writeStartupStage("native: audio initialization completed");

    LOGI("Asset startup: model=%s vertices=%zu parts=%zu texture=%s (%dx%d), showroom=%d/24, engine=%d/6, skid=%s, menu=%s, drift=%s, race_cues=%d/6, sfx_bank=%s, oboe=%s",
         modelLoaded ? "Kenney hatchback-sports GLB" : "primitive fallback",
         engine.playerCar.vertices.size(),
         engine.playerCar.parts.size(),
         engine.playerCar.hasTexture ? "loaded" : "fallback",
         engine.playerCar.textureWidth,
         engine.playerCar.textureHeight,
         loadedShowcaseCars,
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
            if (!initializeRenderer(engine.playerCar, engine.showcaseCars,
                                    engine.renderer)) {
                writeStartupStage("native: shader or renderer initialization failed");
                LOGE("Vehicle renderer initialization failed; clear-only fallback active");
            }
        }

        const auto now = std::chrono::steady_clock::now();
        const float deltaSeconds =
            std::chrono::duration<float>(now - previousFrame).count();
        previousFrame = now;
        updateVehicle(engine, deltaSeconds);
        drawFrame(engine.egl, engine.renderer, engine.playerCar,
                  engine.showcaseCars, engine.vehicle);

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
    JNIEnv*, jclass, jfloat throttle, jfloat brake,
    jfloat steering, jfloat handbrake) {
    gThrottle.store(std::max(0.0f, std::min(1.0f, throttle)),
                    std::memory_order_relaxed);
    gBrake.store(std::max(0.0f, std::min(1.0f, brake)),
                 std::memory_order_relaxed);
    gSteering.store(std::max(-1.0f, std::min(1.0f, steering)),
                    std::memory_order_relaxed);
    gHandbrake.store(std::max(0.0f, std::min(1.0f, handbrake)),
                     std::memory_order_relaxed);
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
