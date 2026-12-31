#pragma once

#include <android/asset_manager.h>
#include <array>
#include <cstdint>
#include <string>
#include <vector>

struct ModelVertex {
    float position[3];
    float normal[3];
    float texCoord[2];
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
    std::vector<unsigned char> textureRgba;
    int textureWidth = 0;
    int textureHeight = 0;
    bool hasTexture = false;
    std::uint32_t primitiveCount = 0;
    bool loadedFromFile = false;
    bool usingFallback = false;
};

struct AudioAssetMap {
    std::array<std::string, 6> engineLayers = {
        "audio/engine/loop_0.wav",
        "audio/engine/loop_1.wav",
        "audio/engine/loop_2.wav",
        "audio/engine/loop_3.wav",
        "audio/engine/loop_4.wav",
        "audio/engine/loop_5.wav"
    };
    std::string tireSkidLoop = "audio/sfx/tires_squal_loop.wav";
    std::string unassignedSfx = "audio/sfxbank/sfx_kart_game.mp3";
    std::string menuMusic = "audio/music/racing_game_menu_bpm165.mp3";
    std::string driftMusic = "audio/music/darkness_road_climax_remake_bpm180.mp3";
    std::array<std::string, 7> raceEvents = {
        "audio/race_events/start.mp3",
        "",
        "audio/race_events/final_lap.mp3",
        "audio/race_events/finish.mp3",
        "audio/race_events/course_intro.mp3",
        "audio/race_events/finish_good.mp3",
        "audio/race_events/finish_bad.mp3"
    };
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

bool loadAudioAssetMap(AAssetManager* assetManager, const char* assetPath, AudioAssetMap& output);
bool loadAudioClip(AAssetManager* assetManager, const char* assetPath, AudioClip& output);
bool loadWavClip(AAssetManager* assetManager, const char* assetPath, AudioClip& output);
bool loadMp3Clip(AAssetManager* assetManager, const char* assetPath, AudioClip& output);
bool loadOggClip(AAssetManager* assetManager, const char* assetPath, AudioClip& output);
