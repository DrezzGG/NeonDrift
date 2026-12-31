#pragma once
#include <android/asset_manager.h>
#include <cstdint>
#include <vector>

struct ModelVertex { float position[3]; float normal[3]; };
struct ModelAsset {
    std::vector<ModelVertex> vertices;
    std::vector<std::uint32_t> indices;
    std::uint32_t primitiveCount = 0;
    bool loadedFromFile = false;
    bool usingFallback = false;
};
struct AudioClip {
    int sampleRate = 0;
    int channels = 0;
    std::vector<std::int16_t> samples;
    bool loadedFromFile = false;
};

void makeFallbackVehicle(ModelAsset& output);
bool loadGlbModel(AAssetManager* assetManager, const char* assetPath, ModelAsset& output);
bool loadOggClip(AAssetManager* assetManager, const char* assetPath, AudioClip& output);
