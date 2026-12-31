#include "AssetLoader.h"
#include "StbVorbisBridge.h"
#include <android/asset_manager.h>
#include <android/log.h>
#include "third_party/cgltf.h"
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

namespace {
constexpr const char* kLogTag = "NeonDriftAssets";
constexpr std::size_t kMaxModelBytes = 32u * 1024u * 1024u;
constexpr std::size_t kMaxAudioBytes = 64u * 1024u * 1024u;
#define ASSET_LOGI(...) __android_log_print(ANDROID_LOG_INFO, kLogTag, __VA_ARGS__)
#define ASSET_LOGW(...) __android_log_print(ANDROID_LOG_WARN, kLogTag, __VA_ARGS__)
#define ASSET_LOGE(...) __android_log_print(ANDROID_LOG_ERROR, kLogTag, __VA_ARGS__)

bool readAsset(AAssetManager* manager, const char* path, std::size_t maxBytes,
               std::vector<unsigned char>& output) {
    output.clear();
    if (manager == nullptr || path == nullptr || path[0] == '\0') {
        ASSET_LOGW("Asset manager or path is invalid.");
        return false;
    }
    AAsset* asset = AAssetManager_open(manager, path, AASSET_MODE_BUFFER);
    if (asset == nullptr) {
        ASSET_LOGW("Asset not found: %s", path);
        return false;
    }
    const off_t length = AAsset_getLength(asset);
    if (length <= 0 || static_cast<std::uint64_t>(length) > maxBytes) {
        ASSET_LOGW("Asset has invalid or excessive size: %s (%lld bytes)",
                   path, static_cast<long long>(length));
        AAsset_close(asset);
        return false;
    }
    output.resize(static_cast<std::size_t>(length));
    std::size_t offset = 0;
    while (offset < output.size()) {
        const std::size_t remaining = output.size() - offset;
        const int request = static_cast<int>(
            remaining > static_cast<std::size_t>(std::numeric_limits<int>::max())
                ? std::numeric_limits<int>::max() : remaining);
        const int count = AAsset_read(asset, output.data() + offset,
                                      static_cast<std::size_t>(request));
        if (count <= 0) {
            ASSET_LOGE("Short read while loading asset: %s", path);
            output.clear();
            AAsset_close(asset);
            return false;
        }
        offset += static_cast<std::size_t>(count);
    }
    AAsset_close(asset);
    return true;
}

struct Vec3 { float x; float y; float z; };
Vec3 subtract(const Vec3& a, const Vec3& b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
Vec3 cross(const Vec3& a, const Vec3& b) {
    return {a.y*b.z - a.z*b.y, a.z*b.x - a.x*b.z, a.x*b.y - a.y*b.x};
}
Vec3 normalized(const Vec3& v) {
    const float length = std::sqrt(v.x*v.x + v.y*v.y + v.z*v.z);
    return length < 0.00001f ? Vec3{0.0f, 1.0f, 0.0f}
                             : Vec3{v.x/length, v.y/length, v.z/length};
}
void appendTriangle(ModelAsset& out, const Vec3& a, const Vec3& b, const Vec3& c) {
    const Vec3 n = normalized(cross(subtract(b, a), subtract(c, a)));
    const Vec3 points[3] = {a, b, c};
    for (const Vec3& p : points) {
        ModelVertex vertex{};
        vertex.position[0] = p.x; vertex.position[1] = p.y; vertex.position[2] = p.z;
        vertex.normal[0] = n.x; vertex.normal[1] = n.y; vertex.normal[2] = n.z;
        out.indices.push_back(static_cast<std::uint32_t>(out.vertices.size()));
        out.vertices.push_back(vertex);
    }
}
void appendBoxPart(ModelAsset& out, const Vec3& c, const Vec3& h,
                   const std::string& name, bool isWheel = false,
                   bool isFrontWheel = false, bool isLeftWheel = false) {
    ModelPart part{};
    part.name = name;
    part.firstIndex = static_cast<std::uint32_t>(out.indices.size());
    part.isWheel = isWheel;
    part.isFrontWheel = isFrontWheel;
    part.isLeftWheel = isLeftWheel;

    const Vec3 p[8] = {
        {c.x-h.x,c.y-h.y,c.z-h.z},{c.x+h.x,c.y-h.y,c.z-h.z},
        {c.x+h.x,c.y+h.y,c.z-h.z},{c.x-h.x,c.y+h.y,c.z-h.z},
        {c.x-h.x,c.y-h.y,c.z+h.z},{c.x+h.x,c.y-h.y,c.z+h.z},
        {c.x+h.x,c.y+h.y,c.z+h.z},{c.x-h.x,c.y+h.y,c.z+h.z}
    };
    const int f[12][3] = {
        {0,2,1},{0,3,2},{4,5,6},{4,6,7},{0,1,5},{0,5,4},
        {3,7,6},{3,6,2},{0,4,7},{0,7,3},{1,2,6},{1,6,5}
    };
    for (const auto& face : f) appendTriangle(out,p[face[0]],p[face[1]],p[face[2]]);
    part.indexCount = static_cast<std::uint32_t>(out.indices.size()) - part.firstIndex;
    out.parts.push_back(part);
}
void useFallback(ModelAsset& out, const char* path, const char* reason) {
    ASSET_LOGW("Using primitive vehicle fallback for %s: %s",
               path != nullptr ? path : "(null)", reason);
    makeFallbackVehicle(out);
}
} // namespace

void makeFallbackVehicle(ModelAsset& out) {
    out = ModelAsset{};
    // +Y is up, +Z is forward. Every fallback piece is a separate render part.
    appendBoxPart(out, {0.0f, 0.46f, 0.0f}, {0.83f, 0.28f, 1.28f}, "fallback_body");
    appendBoxPart(out, {0.0f, 0.79f, -0.12f}, {0.64f, 0.22f, 0.66f}, "fallback_cabin");
    for (float x : {-0.79f, 0.79f}) {
        for (float z : {-0.83f, 0.83f}) {
            const bool isFront = z > 0.0f;
            const bool isLeft = x > 0.0f;
            std::string name = "fallback_wheel_";
            name += isFront ? "front_" : "rear_";
            name += isLeft ? "left" : "right";
            appendBoxPart(out, {x, 0.25f, z}, {0.16f, 0.25f, 0.30f},
                          name, true, isFront, isLeft);
        }
    }
    out.primitiveCount = static_cast<std::uint32_t>(out.parts.size());
    out.loadedFromFile = false;
    out.usingFallback = true;
}

bool loadGlbModel(AAssetManager* manager, const char* path, ModelAsset& out) {
    out = ModelAsset{};
    std::vector<unsigned char> bytes;
    if (!readAsset(manager, path, kMaxModelBytes, bytes)) {
        useFallback(out, path, "file missing or unreadable");
        return false;
    }

    cgltf_options options{};
    cgltf_data* data = nullptr;
    cgltf_result result = cgltf_parse(&options, bytes.data(), bytes.size(), &data);
    if (result != cgltf_result_success || data == nullptr) {
        if (data != nullptr) cgltf_free(data);
        useFallback(out, path, "cgltf_parse rejected the file");
        return false;
    }
    if (data->file_type != cgltf_file_type_glb) {
        cgltf_free(data);
        useFallback(out, path, "expected binary GLB, not JSON glTF");
        return false;
    }
    for (cgltf_size i = 0; i < data->buffers_count; ++i) {
        if (data->buffers[i].uri != nullptr) {
            cgltf_free(data);
            useFallback(out, path, "external buffers are unsupported; use self-contained GLB");
            return false;
        }
    }
    // Image assets remain optional: this project currently uses procedural
    // materials and does not require PNG/JPEG files. Keep model geometry usable.
    for (cgltf_size imageIndex = 0; imageIndex < data->images_count; ++imageIndex) {
        const cgltf_image& image = data->images[imageIndex];
        if (image.uri != nullptr) {
            ASSET_LOGW("GLB image texture is not loaded in this stage; using procedural material: %s",
                       image.uri);
        } else if (image.buffer_view != nullptr) {
            ASSET_LOGI("GLB contains an embedded image; texture rendering is deferred");
        }
    }

    result = cgltf_load_buffers(&options, data, nullptr);
    if (result != cgltf_result_success ||
        cgltf_validate(data) != cgltf_result_success) {
        cgltf_free(data);
        useFallback(out, path, "buffer loading or GLB validation failed");
        return false;
    }

    std::uint32_t primitiveCount = 0;
    bool failed = false;
    for (cgltf_size ni = 0; ni < data->nodes_count && !failed; ++ni) {
        const cgltf_node* node = &data->nodes[ni];
        if (node->mesh == nullptr) continue;

        ModelPart part{};
        part.name = node->name != nullptr
            ? node->name : (std::string("mesh_node_") + std::to_string(ni));
        part.firstIndex = static_cast<std::uint32_t>(out.indices.size());
        cgltf_node_transform_world(node, part.nodeTransform);

        const std::string lowerName = part.name;
        part.isWheel = lowerName.find("wheel") != std::string::npos;
        part.isFrontWheel = lowerName.find("front") != std::string::npos;
        part.isLeftWheel = lowerName.find("left") != std::string::npos;

        for (cgltf_size pi = 0; pi < node->mesh->primitives_count; ++pi) {
            const cgltf_primitive* primitive = &node->mesh->primitives[pi];
            if (primitive->type != cgltf_primitive_type_triangles) continue;

            const cgltf_accessor* positions = nullptr;
            const cgltf_accessor* normals = nullptr;
            for (cgltf_size ai = 0; ai < primitive->attributes_count; ++ai) {
                const cgltf_attribute& attribute = primitive->attributes[ai];
                if (attribute.type == cgltf_attribute_type_position) positions = attribute.data;
                if (attribute.type == cgltf_attribute_type_normal) normals = attribute.data;
            }

            if (positions == nullptr || positions->count == 0 ||
                positions->count > std::numeric_limits<std::uint32_t>::max() ||
                out.vertices.size() >
                    std::numeric_limits<std::uint32_t>::max() - positions->count) {
                failed = true;
                break;
            }

            const std::uint32_t base = static_cast<std::uint32_t>(out.vertices.size());
            for (cgltf_size vi = 0; vi < positions->count; ++vi) {
                float p[3] = {0.0f, 0.0f, 0.0f};
                float n[3] = {0.0f, 1.0f, 0.0f};
                if (!cgltf_accessor_read_float(positions, vi, p, 3)) {
                    failed = true;
                    break;
                }
                if (normals != nullptr && vi < normals->count) {
                    (void)cgltf_accessor_read_float(normals, vi, n, 3);
                }
                ModelVertex vertex{};
                vertex.position[0] = p[0]; vertex.position[1] = p[1]; vertex.position[2] = p[2];
                vertex.normal[0] = n[0]; vertex.normal[1] = n[1]; vertex.normal[2] = n[2];
                out.vertices.push_back(vertex);
            }
            if (failed) break;

            if (primitive->indices != nullptr) {
                for (cgltf_size ii = 0; ii < primitive->indices->count; ++ii) {
                    const cgltf_size local = cgltf_accessor_read_index(primitive->indices, ii);
                    if (local >= positions->count) { failed = true; break; }
                    out.indices.push_back(base + static_cast<std::uint32_t>(local));
                }
            } else {
                for (cgltf_size ii = 0; ii < positions->count; ++ii) {
                    out.indices.push_back(base + static_cast<std::uint32_t>(ii));
                }
            }
            if (failed) break;
            ++primitiveCount;
        }

        part.indexCount = static_cast<std::uint32_t>(out.indices.size()) - part.firstIndex;
        if (part.indexCount > 0) out.parts.push_back(part);
    }
    cgltf_free(data);

    if (failed || out.vertices.empty() || out.indices.empty() || out.parts.empty()) {
        useFallback(out, path, "no valid triangle mesh data found");
        return false;
    }
    out.primitiveCount = primitiveCount;
    out.loadedFromFile = true;
    out.usingFallback = false;
    ASSET_LOGI("Loaded GLB %s: %zu vertices, %zu indices, %zu parts, %u primitives",
               path, out.vertices.size(), out.indices.size(), out.parts.size(),
               out.primitiveCount);
    for (const ModelPart& part : out.parts) {
        ASSET_LOGI("GLB node: %s (%u indices)%s",
                   part.name.c_str(), part.indexCount,
                   part.isWheel ? " [wheel]" : "");
    }
    return true;
}

bool loadOggClip(AAssetManager* manager, const char* path, AudioClip& out) {
    out = AudioClip{};
    std::vector<unsigned char> bytes;
    if (!readAsset(manager, path, kMaxAudioBytes, bytes)) {
        ASSET_LOGW("Audio disabled for missing asset: %s",
                   path != nullptr ? path : "(null)");
        return false;
    }
    if (bytes.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
        ASSET_LOGW("OGG is too large for stb_vorbis: %s", path);
        return false;
    }

    int channels = 0;
    int sampleRate = 0;
    short* decoded = nullptr;
    const int frames = nd_stb_vorbis_decode_memory(
        bytes.data(), static_cast<int>(bytes.size()), &channels, &sampleRate, &decoded);
    if (frames <= 0 || channels <= 0 || sampleRate <= 0 || decoded == nullptr) {
        if (decoded != nullptr) nd_stb_vorbis_free(decoded);
        ASSET_LOGW("OGG decode failed; clip muted: %s", path);
        return false;
    }

    const std::uint64_t total =
        static_cast<std::uint64_t>(frames) * static_cast<std::uint64_t>(channels);
    constexpr std::uint64_t kMaxDecodedSamples = 48000u * 2u * 300u;
    if (total > kMaxDecodedSamples) {
        nd_stb_vorbis_free(decoded);
        ASSET_LOGW("Decoded OGG exceeds five-minute stereo safety limit: %s", path);
        return false;
    }

    out.samples.assign(decoded, decoded + total);
    nd_stb_vorbis_free(decoded);
    out.sampleRate = sampleRate;
    out.channels = channels;
    out.loadedFromFile = true;
    ASSET_LOGI("Decoded OGG %s: %d Hz, %d channels, %d frames",
               path, sampleRate, channels, frames);
    return true;
}
