#pragma once
#include <android/asset_manager.h>
#include <cstdint>
#include <string>
#include <vector>

struct ModelVertex {
    float position[3];
    float normal[3];
};

struct ModelPart {
    std::string name;
    std::uint32_t firstIndex = 0;
    std::uint32_t indexCount = 0;
    float nodeTransform[16] = {
        1,0,0,0,
        0,1,0,0,
        0,0,1,0,
        0,0,0,1
    };
    bool isWheel = false;
    bool isFrontWheel = false;
    bool isLeftWheel = false;
};

struct ModelAsset {
    std::vector<ModelVertex> vertices;
    std::vector<std::uint32_t> indices;
    std::vector<ModelPart> parts;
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
