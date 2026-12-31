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
    std::vector<float> pcm;
    bool loadedFromFile = false;

    std::size_t frameCount() const {
        return channels > 0 ? pcm.size() / static_cast<std::size_t>(channels) : 0;
    }

    bool valid() const {
        return sampleRate > 0 && channels > 0 && !pcm.empty();
    }
};

void makeFallbackVehicle(ModelAsset& output);
bool loadGlbModel(AAssetManager* assetManager, const char* assetPath, ModelAsset& output);

bool loadAudioClip(AAssetManager* assetManager, const char* assetPath, AudioClip& output);
bool loadWavClip(AAssetManager* assetManager, const char* assetPath, AudioClip& output);
bool loadMp3Clip(AAssetManager* assetManager, const char* assetPath, AudioClip& output);
bool loadOggClip(AAssetManager* assetManager, const char* assetPath, AudioClip& output);
