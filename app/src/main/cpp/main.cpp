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
std::atomic<int> gSelectedCarIndex{5};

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
    float speed = 0.0f;
    float driftAngle = 0.0f;
    float skidAmount = 0.0f;
};

constexpr std::size_t kParticleCount = 128;
constexpr std::size_t kSkidMarkCount = 120;

struct GpuParticle {
    float positionLife[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    float velocitySize[4] = {0.0f, 0.0f, 0.0f, 0.0f};
};

struct SkidMark {
    float x = 0.0f;
    float z = 0.0f;
    float yaw = 0.0f;
    float age = 99.0f;
};

struct MarkVertex {
    float position[3];
    float alpha;
};

struct RendererState {
    GLuint program = 0;
    GLuint vertexBuffer = 0;
    GLuint indexBuffer = 0;
    GLuint texture = 0;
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
    GLint samplerLocation = -1;
    GLint floorModeLocation = -1;
    bool ready = false;
};

struct EngineState {
    EglState egl;
    RendererState renderer;
    bool hasWindow = false;
    bool paused = true;
    ModelAsset playerCar;
    int selectedCarIndex = 5;
    VehicleState vehicle;
    float cameraX = 0.0f;
    float cameraY = 14.0f;
    float cameraZ = -7.0f;
    bool cameraInitialized = false;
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
    if (renderer.program != 0) glDeleteProgram(renderer.program);
    renderer = RendererState{};
}

bool initializeRenderer(const ModelAsset& model,
                        const std::array<GpuParticle, kParticleCount>& initialParticles,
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
        out vec4 outColor;
        void main() {
            if (uFloorMode == 1) {
                vec2 gridUv = vWorldPosition.xz * 0.12;
                vec2 grid = abs(fract(gridUv - 0.5) - 0.5) / max(fwidth(gridUv), vec2(0.001));
                float line = 1.0 - min(min(grid.x, grid.y), 1.0);
                float reflection = 0.012 * (0.5 + 0.5 * sin(vWorldPosition.x * 0.11 + vWorldPosition.z * 0.07));
                vec3 floorColor = uTint - vec3(line * 0.018) + vec3(reflection);
                outColor = vec4(floorColor, 1.0);
                return;
            }
            vec3 baseColor = uHasTexture == 1
                ? texture(uTexture, vTexCoord).rgb
                : uTint;
            vec3 normal = normalize(vNormal);
            float light = 0.34 + 0.66 * max(
                dot(normal, normalize(vec3(-0.35, 0.85, 0.42))), 0.0);
            vec3 viewDirection = normalize(vec3(0.2, 10.0, -8.0) - vWorldPosition);
            float fresnel = pow(1.0 - max(dot(normal, viewDirection), 0.0), 3.0);
            vec3 reflected = mix(baseColor, vec3(0.48, 0.62, 0.76), fresnel * 0.13);
            // Nearest sampling plus mild color quantization gives a crisp pixel-art material.
            vec3 pixelColor = floor(reflected * 20.0 + 0.5) / 20.0;
            outColor = vec4(pixelColor * light, 1.0);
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
    renderer.floorModeLocation = glGetUniformLocation(renderer.program, "uFloorMode");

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
        static const char* computeSource = R"(
            #version 310 es
            layout(local_size_x = 64) in;
            struct Particle { vec4 positionLife; vec4 velocitySize; };
            layout(std430, binding = 0) buffer ParticleBuffer { Particle particles[]; };
            uniform float uDeltaSeconds;
            void main() {
                uint i = gl_GlobalInvocationID.x;
                if (i >= 128u) return;
                if (particles[i].positionLife.w <= 0.0) return;
                float dt = clamp(uDeltaSeconds, 0.0, 0.05);
                particles[i].positionLife.xyz += particles[i].velocitySize.xyz * dt;
                particles[i].velocitySize.y += 0.28 * dt;
                particles[i].positionLife.w -= dt;
            }
        )";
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

    static const char* particleVertex = R"(
        #version 300 es
        layout(location=0) in vec4 aPositionLife;
        layout(location=1) in vec4 aVelocitySize;
        uniform mat4 uViewProjection;
        out float vLife;
        void main() {
            gl_Position = uViewProjection * vec4(aPositionLife.xyz, 1.0);
            gl_PointSize = clamp(aVelocitySize.w, 2.0, 18.0);
            vLife = clamp(aPositionLife.w, 0.0, 1.0);
        }
    )";
    static const char* particleFragment = R"(
        #version 300 es
        precision mediump float;
        in float vLife;
        out vec4 outColor;
        void main() {
            float radius = length(gl_PointCoord - vec2(0.5));
            float softDisc = 1.0 - smoothstep(0.20, 0.50, radius);
            float alpha = softDisc * clamp(vLife * 1.7, 0.0, 1.0) * 0.28;
            outColor = vec4(0.42, 0.46, 0.50, alpha);
        }
    )";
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
    for (int coordinate = -100; coordinate <= 100; coordinate += 10) {
        appendGuideQuad(static_cast<float>(coordinate), -100.0f,
                        static_cast<float>(coordinate), 100.0f, 0.018f, 0.22f);
        appendGuideQuad(-100.0f, static_cast<float>(coordinate),
                        100.0f, static_cast<float>(coordinate), 0.018f, 0.22f);
    }
    renderer.proceduralVertexCount = guides.size();
    glGenBuffers(1, &renderer.proceduralBuffer);
    glBindBuffer(GL_ARRAY_BUFFER, renderer.proceduralBuffer);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(guides.size() * sizeof(MarkVertex)),
                 guides.data(), GL_STATIC_DRAW);

    glGenBuffers(1, &renderer.skidMarkBuffer);
    glBindBuffer(GL_ARRAY_BUFFER, renderer.skidMarkBuffer);
    glBufferData(GL_ARRAY_BUFFER, sizeof(MarkVertex) * 12 * kSkidMarkCount,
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
               const ModelAsset& car, const VehicleState& vehicle,
               EngineState& engine) {
    EGLint width = 0;
    EGLint height = 0;
    eglQuerySurface(egl.display, egl.surface, EGL_WIDTH, &width);
    eglQuerySurface(egl.display, egl.surface, EGL_HEIGHT, &height);
    if (width <= 0 || height <= 0) return;

    glViewport(0, 0, width, height);
    glClearColor(0.985f, 0.99f, 1.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (!renderer.ready) return;

    // Fixed-angle elevated follow camera: a compact 2.5D city-racer view.
    const float forwardX = std::sin(vehicle.yaw);
    const float forwardZ = std::cos(vehicle.yaw);
    const float desiredCameraX = vehicle.x - forwardX * 3.1f;
    const float desiredCameraZ = vehicle.z - forwardZ * 3.1f - 2.0f;
    if (!engine.cameraInitialized) {
        engine.cameraX = desiredCameraX;
        engine.cameraZ = desiredCameraZ;
        engine.cameraInitialized = true;
    }
    const float cameraFollow = 1.0f - std::exp(-5.5f / 60.0f);
    engine.cameraX += (desiredCameraX - engine.cameraX) * cameraFollow;
    engine.cameraY += (14.5f - engine.cameraY) * cameraFollow;
    engine.cameraZ += (desiredCameraZ - engine.cameraZ) * cameraFollow;
    const Vec3 eye{engine.cameraX, engine.cameraY, engine.cameraZ};
    const Vec3 target{
        vehicle.x + forwardX * 1.5f,
        0.0f,
        vehicle.z + forwardZ * 1.5f
    };
    const Vec3 up{0.0f, 1.0f, 0.0f};
    float projection[16], view[16], viewProjection[16];
    mat4Perspective(43.0f * kPi / 180.0f,
                    static_cast<float>(width) / static_cast<float>(height),
                    0.1f, 180.0f, projection);
    mat4LookAt(eye, target, up, view);
    mat4Multiply(projection, view, viewProjection);

    glUseProgram(renderer.program);
    glUniformMatrix4fv(renderer.viewProjectionLocation, 1, GL_FALSE,
                       viewProjection);
    glUniform1i(renderer.samplerLocation, 0);
    glActiveTexture(GL_TEXTURE0);

    // Clean white floor: subtle procedural grid keeps spatial depth readable.
    glBindBuffer(GL_ARRAY_BUFFER, renderer.groundVertexBuffer);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, renderer.groundIndexBuffer);
    bindVertexLayout();
    float groundModel[16];
    mat4Translation(vehicle.x, 0.0f, vehicle.z, groundModel);
    glUniformMatrix4fv(renderer.modelLocation, 1, GL_FALSE, groundModel);
    glUniform1i(renderer.hasTextureLocation, 0);
    glUniform1i(renderer.floorModeLocation, 1);
    glUniform3f(renderer.tintLocation, 0.985f, 0.99f, 1.0f);
    glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, nullptr);
    glUniform1i(renderer.floorModeLocation, 0);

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
    if (marks.capacity() < kSkidMarkCount * 12 + 102) {
        marks.reserve(kSkidMarkCount * 12 + 102);
    }
    auto appendMarkQuad = [&marks](float x, float z, float yaw,
                                   float lateral, float alpha) {
        const float fx = std::sin(yaw);
        const float fz = std::cos(yaw);
        const float sx = std::cos(yaw);
        const float sz = -std::sin(yaw);
        const float cx = x - fx * 0.92f + sx * lateral;
        const float cz = z - fz * 0.92f + sz * lateral;
        const float halfLength = 0.19f;
        const float halfWidth = 0.055f;
        const MarkVertex a{{cx - fx*halfLength - sx*halfWidth, -0.13f,
                            cz - fz*halfLength - sz*halfWidth}, alpha};
        const MarkVertex b{{cx - fx*halfLength + sx*halfWidth, -0.13f,
                            cz - fz*halfLength + sz*halfWidth}, alpha};
        const MarkVertex c{{cx + fx*halfLength + sx*halfWidth, -0.13f,
                            cz + fz*halfLength + sz*halfWidth}, alpha};
        const MarkVertex d{{cx + fx*halfLength - sx*halfWidth, -0.13f,
                            cz + fz*halfLength - sz*halfWidth}, alpha};
        marks.insert(marks.end(), {a, b, c, a, c, d});
    };
    for (const SkidMark& mark : engine.skidMarks) {
        if (mark.age >= 14.0f) continue;
        const float fade = (1.0f - mark.age / 14.0f) * 0.52f;
        appendMarkQuad(mark.x, mark.z, mark.yaw, -0.38f, fade);
        appendMarkQuad(mark.x, mark.z, mark.yaw, 0.38f, fade);
    }
    // 32-triangle radial fade makes a soft, cheap blob shadow under the car.
    const MarkVertex shadowCenter{{vehicle.x, -0.125f, vehicle.z}, 0.16f};
    for (int segment = 0; segment < 32; ++segment) {
        const float a0 = (static_cast<float>(segment) / 32.0f) * 2.0f * kPi;
        const float a1 = (static_cast<float>(segment + 1) / 32.0f) * 2.0f * kPi;
        const MarkVertex outer0{{
            vehicle.x + std::cos(a0) * 0.95f, -0.125f,
            vehicle.z + std::sin(a0) * 1.45f}, 0.0f};
        const MarkVertex outer1{{
            vehicle.x + std::cos(a1) * 0.95f, -0.125f,
            vehicle.z + std::sin(a1) * 1.45f}, 0.0f};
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


    glUseProgram(renderer.program);
    glUniformMatrix4fv(renderer.viewProjectionLocation, 1, GL_FALSE, viewProjection);
    glUniform1i(renderer.samplerLocation, 0);
    glActiveTexture(GL_TEXTURE0);
    if (renderer.texture != 0) glBindTexture(GL_TEXTURE_2D, renderer.texture);
    glUniform1i(renderer.hasTextureLocation, renderer.texture != 0 ? 1 : 0);
    glUniform1i(renderer.floorModeLocation, 0);
    glUniform3f(renderer.tintLocation, 1.0f, 1.0f, 1.0f);

    float translation[16], rotation[16], carTransform[16];
    mat4Translation(vehicle.x, 0.0f, vehicle.z, translation);
    mat4RotationY(vehicle.yaw + vehicle.driftAngle, rotation);
    mat4Multiply(translation, rotation, carTransform);
    drawModelGeometry(car, renderer.vertexBuffer, renderer.indexBuffer,
                      carTransform, renderer);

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
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        glDrawArrays(GL_POINTS, 0, static_cast<GLsizei>(kParticleCount));
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
    }

    // One vehicle only: the remaining models are selectable from the menu.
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
    // Model forward-axis correction: positive left input now produces a left turn.
    const float yawRate =
        -(car.speed / 2.75f) * std::tan(steeringAngle) * handbrakeYawBoost;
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

    // Rear-wheel decals are light procedural quads, while smoke is GPU-updated.
    engine.skidEmitTimer += dt;
    if (handbrake > 0.25f && car.speed > 4.0f && car.skidAmount > 0.12f &&
        engine.skidEmitTimer >= 0.055f) {
        engine.skidEmitTimer = 0.0f;
        SkidMark& mark = engine.skidMarks[engine.nextSkidMark];
        mark.x = car.x;
        mark.z = car.z;
        mark.yaw = car.yaw + car.driftAngle;
        mark.age = 0.0f;
        engine.nextSkidMark =
            (engine.nextSkidMark + 1) % engine.skidMarks.size();
    }
    for (SkidMark& mark : engine.skidMarks) {
        if (mark.age < 30.0f) mark.age += dt;
    }

    engine.particleEmitTimer += dt;
    if (handbrake > 0.2f && car.speed > 4.5f && car.skidAmount > 0.14f &&
        engine.particleEmitTimer >= 0.045f) {
        engine.particleEmitTimer = 0.0f;
        const float rearX = car.x - std::sin(car.yaw) * 0.9f;
        const float rearZ = car.z - std::cos(car.yaw) * 0.9f;
        const float sideX = std::cos(car.yaw);
        const float sideZ = -std::sin(car.yaw);
        for (int side = -1; side <= 1; side += 2) {
            const std::size_t index = engine.nextParticle;
            GpuParticle& particle = engine.particles[index];
            particle.positionLife[0] = rearX + sideX * 0.38f * side;
            particle.positionLife[1] = 0.12f;
            particle.positionLife[2] = rearZ + sideZ * 0.38f * side;
            particle.positionLife[3] = 0.85f;
            particle.velocitySize[0] = -std::sin(car.yaw) * 0.45f;
            particle.velocitySize[1] = 0.35f;
            particle.velocitySize[2] = -std::cos(car.yaw) * 0.45f;
            particle.velocitySize[3] = 5.0f + static_cast<float>(index % 5);
            engine.particleDirty[index] = true;
            engine.nextParticle = (index + 1) % kParticleCount;
        }
    }

    // CPU fallback updates the same particle layout when compute shaders are unavailable.
    if (!engine.renderer.computeParticles) {
        for (GpuParticle& particle : engine.particles) {
            if (particle.positionLife[3] <= 0.0f) continue;
            particle.positionLife[0] += particle.velocitySize[0] * dt;
            particle.positionLife[1] += particle.velocitySize[1] * dt;
            particle.positionLife[2] += particle.velocitySize[2] * dt;
            particle.velocitySize[1] += 0.28f * dt;
            particle.positionLife[3] -= dt;
        }
    }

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
    engine.selectedCarIndex = std::max(0, std::min(
        static_cast<int>(kCarModelNames.size()) - 1,
        gSelectedCarIndex.load(std::memory_order_relaxed)));
    const std::string initialCarPath = carAssetPath(engine.selectedCarIndex);
    const bool modelLoaded =
        loadGlbModel(assets, initialCarPath.c_str(), engine.playerCar);
    if (!modelLoaded) makeFallbackVehicle(engine.playerCar);
    writeStartupStage(modelLoaded
        ? "native: selected vehicle loaded"
        : "native: selected vehicle fallback loaded");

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

        const int requestedCar = std::max(0, std::min(
            static_cast<int>(kCarModelNames.size()) - 1,
            gSelectedCarIndex.load(std::memory_order_relaxed)));
        if (requestedCar != engine.selectedCarIndex) {
            const std::string requestedPath = carAssetPath(requestedCar);
            ModelAsset newCar;
            if (loadGlbModel(assets, requestedPath.c_str(), newCar)) {
                engine.playerCar = std::move(newCar);
                engine.selectedCarIndex = requestedCar;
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
            if (!initializeRenderer(engine.playerCar, engine.particles,
                                    engine.renderer)) {
                writeStartupStage("native: shader or renderer initialization failed");
                LOGE("Vehicle renderer initialization failed; clear-only fallback active");
            }
        }

        const auto now = std::chrono::steady_clock::now();
        const float deltaSeconds =
            std::chrono::duration<float>(now - previousFrame).count();
        previousFrame = now;
        engine.frameDeltaSeconds = deltaSeconds;
        updateVehicle(engine, deltaSeconds);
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
Java_com_drezz_neondrift_MainActivity_nativeSelectCar(
    JNIEnv*, jclass, jint index) {
    gSelectedCarIndex.store(std::max(0, std::min(
        static_cast<int>(kCarModelNames.size()) - 1, static_cast<int>(index))),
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
