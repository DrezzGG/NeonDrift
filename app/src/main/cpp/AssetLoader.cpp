#include "AssetLoader.h"
#include "StbVorbisBridge.h"
#include "DrMp3Bridge.h"
#include <android/asset_manager.h>
#include <algorithm>
#include <cctype>
#include <android/log.h>
#include "third_party/cgltf.h"
#define STBI_ONLY_PNG
#define STB_IMAGE_IMPLEMENTATION
#include "third_party/stb_image.h"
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
constexpr std::size_t kMaxImageBytes = 16u * 1024u * 1024u;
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

std::string normalizeAssetPath(const std::string& input) {
    std::vector<std::string> parts;
    std::string current;
    auto flush = [&]() {
        if (current.empty() || current == ".") {
            current.clear();
            return;
        }
        if (current == "..") {
            if (!parts.empty()) parts.pop_back();
            current.clear();
            return;
        }
        parts.push_back(current);
        current.clear();
    };
    for (char ch : input) {
        if (ch == '/') flush();
        else current.push_back(ch);
    }
    flush();
    std::string output;
    for (const auto& part : parts) {
        if (!output.empty()) output += '/';
        output += part;
    }
    return output;
}

bool loadModelTexture(AAssetManager* manager, const char* modelPath,
                      const cgltf_data* data, ModelAsset& output) {
    if (manager == nullptr || data == nullptr) return false;
    const std::string model = modelPath != nullptr ? modelPath : "models/hatchback-sports.glb";
    const std::size_t slash = model.find_last_of('/');
    const std::string modelDirectory =
        slash == std::string::npos ? std::string() : model.substr(0, slash);

    for (cgltf_size i = 0; i < data->images_count; ++i) {
        const cgltf_image& image = data->images[i];
        std::vector<unsigned char> compressed;
        const unsigned char* source = nullptr;
        std::size_t sourceSize = 0;
        std::string sourceName;

        if (image.uri != nullptr && std::strncmp(image.uri, "data:", 5) != 0) {
            std::string uri(image.uri);
            const std::size_t suffix = uri.find_first_of("?#");
            if (suffix != std::string::npos) uri.resize(suffix);
            std::replace(uri.begin(), uri.end(), static_cast<char>(92), '/');
            const std::string relative = normalizeAssetPath(modelDirectory + "/" + uri);
            const std::vector<std::string> candidates = {
                relative,
                "models/Textures/colormap.png",
                "Textures/colormap.png"
            };
            bool read = false;
            for (const auto& candidate : candidates) {
                if (candidate.empty()) continue;
                if (readAsset(manager, candidate.c_str(), kMaxImageBytes, compressed)) {
                    source = compressed.data();
                    sourceSize = compressed.size();
                    sourceName = candidate;
                    read = true;
                    break;
                }
            }
            if (!read) {
                ASSET_LOGW("External GLB image not found: %s (Kenney colormap fallback also checked)",
                           image.uri);
                continue;
            }
        } else if (image.buffer_view != nullptr &&
                   image.buffer_view->buffer != nullptr &&
                   image.buffer_view->buffer->data != nullptr) {
            const cgltf_buffer_view* view = image.buffer_view;
            const auto* bytes = static_cast<const unsigned char*>(view->buffer->data);
            if (view->offset > view->buffer->size ||
                view->size > view->buffer->size - view->offset ||
                view->size > kMaxImageBytes) {
                ASSET_LOGW("Embedded GLB image has invalid bounds");
                continue;
            }
            source = bytes + view->offset;
            sourceSize = view->size;
            sourceName = "embedded GLB image";
        } else if (image.uri != nullptr) {
            ASSET_LOGW("Data-URI GLB images are not supported by this asset loader");
            continue;
        }

        if (source == nullptr || sourceSize == 0 ||
            sourceSize > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
            continue;
        }
        int width = 0, height = 0, channels = 0;
        stbi_uc* rgba = stbi_load_from_memory(
            source, static_cast<int>(sourceSize), &width, &height, &channels, 4);
        if (rgba == nullptr || width <= 0 || height <= 0 ||
            static_cast<std::uint64_t>(width) * static_cast<std::uint64_t>(height) >
                (16u * 1024u * 1024u)) {
            if (rgba != nullptr) stbi_image_free(rgba);
            ASSET_LOGW("Could not decode GLB image: %s", sourceName.c_str());
            continue;
        }
        const std::size_t byteCount =
            static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4u;
        output.textureRgba.assign(rgba, rgba + byteCount);
        stbi_image_free(rgba);
        output.textureWidth = width;
        output.textureHeight = height;
        output.hasTexture = true;
        ASSET_LOGI("Loaded GLB texture %s: %dx%d RGBA", sourceName.c_str(),
                   width, height);
        return true;
    }
    ASSET_LOGW("GLB has no decodable PNG texture; geometry will render with fallback material");
    return false;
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

    (void)loadModelTexture(manager, path, data, out);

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
            const cgltf_accessor* texCoords = nullptr;
            for (cgltf_size ai = 0; ai < primitive->attributes_count; ++ai) {
                const cgltf_attribute& attribute = primitive->attributes[ai];
                if (attribute.type == cgltf_attribute_type_position) positions = attribute.data;
                if (attribute.type == cgltf_attribute_type_normal) normals = attribute.data;
                if (attribute.type == cgltf_attribute_type_texcoord && attribute.index == 0)
                    texCoords = attribute.data;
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
                if (texCoords != nullptr && vi < texCoords->count) {
                    float uv[2] = {0.0f, 0.0f};
                    if (cgltf_accessor_read_float(texCoords, vi, uv, 2)) {
                        vertex.texCoord[0] = uv[0];
                        vertex.texCoord[1] = uv[1];
                    }
                }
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

namespace {
constexpr std::uint64_t kMaxDecodedAudioSamples = 48'000u * 2u * 100u;

std::uint16_t readU16(const std::vector<unsigned char>& bytes, std::size_t offset) {
    return static_cast<std::uint16_t>(bytes[offset]) |
           (static_cast<std::uint16_t>(bytes[offset + 1]) << 8);
}

std::uint32_t readU32(const std::vector<unsigned char>& bytes, std::size_t offset) {
    return static_cast<std::uint32_t>(bytes[offset]) |
           (static_cast<std::uint32_t>(bytes[offset + 1]) << 8) |
           (static_cast<std::uint32_t>(bytes[offset + 2]) << 16) |
           (static_cast<std::uint32_t>(bytes[offset + 3]) << 24);
}

bool hasFourCC(const std::vector<unsigned char>& bytes,
               std::size_t offset, const char* tag) {
    return offset + 4 <= bytes.size() &&
           std::memcmp(bytes.data() + offset, tag, 4) == 0;
}

float decodePcmSample(const std::vector<unsigned char>& bytes,
                      std::size_t offset, std::uint16_t format,
                      std::uint16_t bitsPerSample) {
    if (format == 3 && bitsPerSample == 32) {
        float value = 0.0f;
        std::memcpy(&value, bytes.data() + offset, sizeof(float));
        return std::isfinite(value) ? std::max(-1.0f, std::min(1.0f, value)) : 0.0f;
    }

    switch (bitsPerSample) {
        case 8:
            return (static_cast<float>(bytes[offset]) - 128.0f) / 128.0f;
        case 16: {
            const auto raw = static_cast<std::int16_t>(readU16(bytes, offset));
            return static_cast<float>(raw) / 32768.0f;
        }
        case 24: {
            std::int32_t raw =
                static_cast<std::int32_t>(bytes[offset]) |
                (static_cast<std::int32_t>(bytes[offset + 1]) << 8) |
                (static_cast<std::int32_t>(bytes[offset + 2]) << 16);
            if ((raw & 0x00800000) != 0) {
                raw |= static_cast<std::int32_t>(0xFF000000u);
            }
            return static_cast<float>(raw) / 8388608.0f;
        }
        case 32: {
            const auto raw = static_cast<std::int32_t>(readU32(bytes, offset));
            return static_cast<float>(
                static_cast<double>(raw) / 2147483648.0);
        }
        default:
            return 0.0f;
    }
}
} // namespace

bool loadWavClip(AAssetManager* manager, const char* path, AudioClip& out) {
    out = AudioClip{};
    std::vector<unsigned char> bytes;
    if (!readAsset(manager, path, kMaxAudioBytes, bytes)) {
        ASSET_LOGW("WAV audio unavailable: %s",
                   path != nullptr ? path : "(null)");
        return false;
    }

    if (!hasFourCC(bytes, 0, "RIFF") || !hasFourCC(bytes, 8, "WAVE")) {
        ASSET_LOGW("Invalid WAV RIFF header: %s", path);
        return false;
    }

    std::uint16_t format = 0;
    std::uint16_t channels = 0;
    std::uint16_t bitsPerSample = 0;
    std::uint16_t blockAlign = 0;
    std::uint32_t sampleRate = 0;
    std::size_t dataOffset = 0;
    std::size_t dataSize = 0;

    std::size_t offset = 12;
    while (offset + 8 <= bytes.size()) {
        const std::uint32_t chunkSize = readU32(bytes, offset + 4);
        const std::size_t payload = offset + 8;
        if (chunkSize > bytes.size() - payload) {
            ASSET_LOGW("WAV chunk exceeds file bounds: %s", path);
            return false;
        }

        if (hasFourCC(bytes, offset, "fmt ")) {
            if (chunkSize < 16) {
                ASSET_LOGW("WAV fmt chunk is too short: %s", path);
                return false;
            }
            format = readU16(bytes, payload);
            channels = readU16(bytes, payload + 2);
            sampleRate = readU32(bytes, payload + 4);
            blockAlign = readU16(bytes, payload + 12);
            bitsPerSample = readU16(bytes, payload + 14);

            // WAVE_FORMAT_EXTENSIBLE: inspect the subtype's first DWORD.
            if (format == 0xFFFEu && chunkSize >= 40) {
                const std::uint32_t subFormat = readU32(bytes, payload + 24);
                format = static_cast<std::uint16_t>(subFormat & 0xFFFFu);
            }
        } else if (hasFourCC(bytes, offset, "data")) {
            dataOffset = payload;
            dataSize = chunkSize;
        }

        offset = payload + chunkSize + (chunkSize & 1u);
    }

    const bool supportedFormat =
        format == 1u || (format == 3u && bitsPerSample == 32u);
    const bool supportedDepth =
        bitsPerSample == 8u || bitsPerSample == 16u ||
        bitsPerSample == 24u || bitsPerSample == 32u;

    if (!supportedFormat || !supportedDepth ||
        channels == 0 || channels > 2 ||
        sampleRate < 8000 || sampleRate > 192000 ||
        blockAlign == 0 || dataSize == 0 ||
        dataOffset == 0 || dataOffset + dataSize > bytes.size()) {
        ASSET_LOGW("Unsupported or invalid WAV stream: %s (format=%u, channels=%u, rate=%u, bits=%u)",
                   path, format, channels, sampleRate, bitsPerSample);
        return false;
    }

    const std::size_t bytesPerSample = (bitsPerSample + 7u) / 8u;
    if (blockAlign < channels * bytesPerSample) {
        ASSET_LOGW("Invalid WAV block alignment: %s", path);
        return false;
    }

    const std::size_t frames = dataSize / blockAlign;
    const std::uint64_t totalSamples =
        static_cast<std::uint64_t>(frames) * channels;
    if (frames == 0 || totalSamples > kMaxDecodedAudioSamples) {
        ASSET_LOGW("WAV is empty or exceeds the decoded audio memory limit: %s", path);
        return false;
    }

    out.pcm.resize(static_cast<std::size_t>(totalSamples));
    for (std::size_t frame = 0; frame < frames; ++frame) {
        const std::size_t frameOffset = dataOffset + frame * blockAlign;
        for (std::size_t channel = 0; channel < channels; ++channel) {
            const float value = decodePcmSample(
                bytes, frameOffset + channel * bytesPerSample,
                format, bitsPerSample);
            out.pcm[frame * channels + channel] = value;
        }
    }

    out.sampleRate = static_cast<int>(sampleRate);
    out.channels = static_cast<int>(channels);
    out.loadedFromFile = true;
    ASSET_LOGI("Loaded WAV %s: %d Hz, %d ch, %u-bit, %zu frames",
               path, out.sampleRate, out.channels, bitsPerSample, frames);
    return true;
}

bool loadMp3Clip(AAssetManager* manager, const char* path, AudioClip& out) {
    out = AudioClip{};
    std::vector<unsigned char> bytes;
    if (!readAsset(manager, path, kMaxAudioBytes, bytes)) {
        ASSET_LOGW("MP3 audio unavailable: %s",
                   path != nullptr ? path : "(null)");
        return false;
    }

    int channels = 0;
    int sampleRate = 0;
    float* decoded = nullptr;
    constexpr std::uint64_t kMaxFrames = kMaxDecodedAudioSamples / 2u;
    const std::uint64_t frames = nd_dr_mp3_decode_memory(
        bytes.data(), bytes.size(), kMaxFrames,
        &channels, &sampleRate, &decoded);

    if (frames == 0 || channels < 1 || channels > 2 ||
        sampleRate < 8000 || sampleRate > 192000 || decoded == nullptr) {
        if (decoded != nullptr) nd_dr_mp3_free(decoded);
        ASSET_LOGW("MP3 decode failed or exceeded safety limits: %s", path);
        return false;
    }

    const std::uint64_t totalSamples = frames * static_cast<std::uint64_t>(channels);
    if (totalSamples > kMaxDecodedAudioSamples) {
        nd_dr_mp3_free(decoded);
        ASSET_LOGW("Decoded MP3 exceeds the audio memory limit: %s", path);
        return false;
    }

    out.pcm.assign(decoded, decoded + totalSamples);
    nd_dr_mp3_free(decoded);
    out.sampleRate = sampleRate;
    out.channels = channels;
    out.loadedFromFile = true;
    ASSET_LOGI("Loaded MP3 %s: %d Hz, %d ch, %llu frames",
               path, sampleRate, channels,
               static_cast<unsigned long long>(frames));
    return true;
}

bool loadOggClip(AAssetManager* manager, const char* path, AudioClip& out) {
    out = AudioClip{};
    std::vector<unsigned char> bytes;
    if (!readAsset(manager, path, kMaxAudioBytes, bytes)) {
        ASSET_LOGW("OGG audio unavailable: %s",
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
        bytes.data(), static_cast<int>(bytes.size()),
        &channels, &sampleRate, &decoded);

    if (frames <= 0 || channels <= 0 || channels > 2 ||
        sampleRate <= 0 || decoded == nullptr) {
        if (decoded != nullptr) nd_stb_vorbis_free(decoded);
        ASSET_LOGW("OGG decode failed; clip muted: %s", path);
        return false;
    }

    const std::uint64_t total =
        static_cast<std::uint64_t>(frames) * static_cast<std::uint64_t>(channels);
    if (total > kMaxDecodedAudioSamples) {
        nd_stb_vorbis_free(decoded);
        ASSET_LOGW("Decoded OGG exceeds the audio memory limit: %s", path);
        return false;
    }

    out.pcm.resize(static_cast<std::size_t>(total));
    for (std::uint64_t i = 0; i < total; ++i) {
        out.pcm[static_cast<std::size_t>(i)] =
            static_cast<float>(decoded[i]) / 32768.0f;
    }
    nd_stb_vorbis_free(decoded);

    out.sampleRate = sampleRate;
    out.channels = channels;
    out.loadedFromFile = true;
    ASSET_LOGI("Loaded OGG %s: %d Hz, %d ch, %d frames",
               path, sampleRate, channels, frames);
    return true;
}

bool loadAudioClip(AAssetManager* manager, const char* path, AudioClip& out) {
    out = AudioClip{};
    if (path == nullptr) {
        ASSET_LOGW("Audio path is null; leaving clip silent");
        return false;
    }

    std::string extension(path);
    const std::size_t dot = extension.find_last_of('.');
    if (dot == std::string::npos) {
        ASSET_LOGW("Audio asset has no extension: %s", path);
        return false;
    }

    extension = extension.substr(dot);
    std::transform(extension.begin(), extension.end(), extension.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

    if (extension == ".wav") return loadWavClip(manager, path, out);
    if (extension == ".mp3") return loadMp3Clip(manager, path, out);
    if (extension == ".ogg") return loadOggClip(manager, path, out);

    ASSET_LOGW("Unsupported audio extension for %s; clip left silent", path);
    return false;
}

namespace {
bool readJsonStringValue(const std::string& json,
                         const std::string& key,
                         std::size_t searchFrom,
                         std::string& value,
                         std::size_t* nextPosition = nullptr) {
    const std::string quotedKey = "\"" + key + "\"";
    std::size_t position = json.find(quotedKey, searchFrom);
    if (position == std::string::npos) return false;

    position = json.find(':', position + quotedKey.size());
    if (position == std::string::npos) return false;
    position = json.find('"', position + 1);
    if (position == std::string::npos) return false;

    const std::size_t valueStart = position + 1;
    const std::size_t valueEnd = json.find('"', valueStart);
    if (valueEnd == std::string::npos) return false;

    value.assign(json, valueStart, valueEnd - valueStart);
    if (nextPosition != nullptr) *nextPosition = valueEnd + 1;
    return true;
}

bool isSafeRelativeAssetPath(const std::string& path) {
    if (path.empty() || path.front() == '/' ||
        path.find('\\') != std::string::npos) {
        return false;
    }
    std::size_t start = 0;
    while (start < path.size()) {
        const std::size_t end = path.find('/', start);
        const std::string part = path.substr(
            start, end == std::string::npos ? std::string::npos : end - start);
        if (part == ".." || part == ".") return false;
        if (end == std::string::npos) break;
        start = end + 1;
    }
    return true;
}
} // namespace

bool loadAudioAssetMap(
    AAssetManager* manager,
    const char* assetPath,
    AudioAssetMap& output) {
    output = AudioAssetMap{};

    if (manager == nullptr || assetPath == nullptr || assetPath[0] == '\0') {
        ASSET_LOGW("Audio map unavailable; using built-in default paths");
        return false;
    }

    AAsset* asset = AAssetManager_open(manager, assetPath, AASSET_MODE_BUFFER);
    if (asset == nullptr) {
        ASSET_LOGW("Audio map not found: %s; using built-in default paths", assetPath);
        return false;
    }

    const off_t length = AAsset_getLength(asset);
    constexpr off_t kMaxAudioMapBytes = 64 * 1024;
    if (length <= 0 || length > kMaxAudioMapBytes) {
        ASSET_LOGW("Audio map has invalid size: %s", assetPath);
        AAsset_close(asset);
        return false;
    }

    std::string json(static_cast<std::size_t>(length), '\0');
    std::size_t offset = 0;
    while (offset < json.size()) {
        const int count = AAsset_read(
            asset, &json[offset], json.size() - offset);
        if (count <= 0) {
            ASSET_LOGW("Could not read audio map: %s", assetPath);
            AAsset_close(asset);
            output = AudioAssetMap{};
            return false;
        }
        offset += static_cast<std::size_t>(count);
    }
    AAsset_close(asset);

    std::string runtimeBase = "audio/";
    (void)readJsonStringValue(json, "runtime_base", 0, runtimeBase);
    if (!runtimeBase.empty() && runtimeBase.back() != '/') {
        runtimeBase.push_back('/');
    }

    std::size_t enginePosition = json.find("\"engine_layers\"");
    if (enginePosition != std::string::npos) {
        for (std::size_t i = 0; i < output.engineLayers.size(); ++i) {
            std::string relativePath;
            std::size_t next = enginePosition;
            if (!readJsonStringValue(json, "file", enginePosition,
                                     relativePath, &next)) {
                ASSET_LOGW("Audio map has fewer than six engine layers; remaining defaults retained");
                break;
            }
            enginePosition = next;
            if (isSafeRelativeAssetPath(relativePath)) {
                output.engineLayers[i] = runtimeBase + relativePath;
            } else {
                ASSET_LOGW("Unsafe engine audio path ignored at layer %zu", i);
            }
        }
    }

    std::string relativeSkid;
    if (readJsonStringValue(json, "tire_skid_loop", 0, relativeSkid) &&
        isSafeRelativeAssetPath(relativeSkid)) {
        output.tireSkidLoop = runtimeBase + relativeSkid;
    }

    const std::size_t unassignedPosition = json.find("\"unassigned_audio\"");
    if (unassignedPosition != std::string::npos) {
        std::string relativeSfx;
        if (readJsonStringValue(json, "file", unassignedPosition, relativeSfx) &&
            isSafeRelativeAssetPath(relativeSfx)) {
            output.unassignedSfx = runtimeBase + relativeSfx;
        }
    }

    const auto applyMappedPath = [&](const char* key, std::string& target) {
        std::string relativePath;
        if (readJsonStringValue(json, key, 0, relativePath)) {
            if (relativePath.empty()) {
                target.clear();
            } else if (isSafeRelativeAssetPath(relativePath)) {
                target = runtimeBase + relativePath;
            } else {
                ASSET_LOGW("Unsafe audio path ignored for key %s", key);
            }
        }
    };
    applyMappedPath("menu_music", output.menuMusic);
    applyMappedPath("drift_music", output.driftMusic);
    applyMappedPath("race_start", output.raceEvents[0]);
    applyMappedPath("race_countdown", output.raceEvents[1]);
    applyMappedPath("race_final_lap", output.raceEvents[2]);
    applyMappedPath("race_finish", output.raceEvents[3]);
    applyMappedPath("race_course_intro", output.raceEvents[4]);
    applyMappedPath("race_finish_good", output.raceEvents[5]);
    applyMappedPath("race_finish_bad", output.raceEvents[6]);

    ASSET_LOGI("Audio map loaded from %s", assetPath);
    for (std::size_t i = 0; i < output.engineLayers.size(); ++i) {
        ASSET_LOGI("Engine layer %zu -> %s", i, output.engineLayers[i].c_str());
    }
    ASSET_LOGI("Tire skid loop -> %s", output.tireSkidLoop.c_str());
    ASSET_LOGI("Unassigned SFX -> %s", output.unassignedSfx.c_str());
    ASSET_LOGI("Menu music -> %s", output.menuMusic.c_str());
    ASSET_LOGI("Drift music -> %s", output.driftMusic.c_str());
    return true;
}

