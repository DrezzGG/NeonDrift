#pragma once

#include "AssetLoader.h"
#include "StreamingMp3.h"
#include <oboe/Oboe.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>

enum class AudioMusicScene : std::uint8_t {
    None = 0,
    Menu = 1,
    Drift = 2
};

enum class RaceAudioCue : std::uint8_t {
    Start = 0,
    Countdown = 1,
    FinalLap = 2,
    Finish = 3,
    CourseIntro = 4,
    FinishGood = 5,
    FinishBad = 6
};

class AudioEngine final : public oboe::AudioStreamDataCallback,
                          public oboe::AudioStreamErrorCallback {
public:
    AudioEngine() = default;
    ~AudioEngine() override;

    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    void setEngineLayers(const std::array<const AudioClip*, 6>& clips);
    void setSkidClip(const AudioClip* clip);
    void setMusicStreams(StreamingMp3* menuMusic, StreamingMp3* driftMusic);
    void setRaceCueStreams(const std::array<StreamingMp3*, 7>& cues);

    void setEngineSpeed(float normalizedSpeed);
    void setSkidAmount(float amount);
    void setMusicScene(AudioMusicScene scene);
    void setMusicVolume(float volume);
    void setSfxVolume(float volume);
    bool playRaceCue(RaceAudioCue cue);
    void setPaused(bool paused);

    bool playOneShot(const AudioClip* clip, float gain = 1.0f);
    bool start();
    void stop();

    oboe::DataCallbackResult onAudioReady(
        oboe::AudioStream* stream,
        void* audioData,
        std::int32_t numFrames) override;

    void onErrorAfterClose(
        oboe::AudioStream* stream,
        oboe::Result error) override;

private:
    struct StreamCursor {
        float left0 = 0.0f;
        float right0 = 0.0f;
        float left1 = 0.0f;
        float right1 = 0.0f;
        double phase = 0.0;
        bool primed = false;
    };

    static float readClipSample(
        const AudioClip* clip,
        double cursor,
        int outputChannel);
    static bool readStreamSample(
        StreamingMp3* source,
        StreamCursor& cursor,
        int outputRate,
        float& left,
        float& right);

    std::array<const AudioClip*, 6> engineLayers_{};
    const AudioClip* skidClip_ = nullptr;
    StreamingMp3* menuMusic_ = nullptr;
    StreamingMp3* driftMusic_ = nullptr;
    std::array<StreamingMp3*, 7> raceCueStreams_{};
    std::array<StreamCursor, 2> musicCursors_{};
    std::array<StreamCursor, 7> raceCueCursors_{};

    std::array<double, 6> engineCursors_{};
    double skidCursor_ = 0.0;
    double oneShotCursor_ = 0.0;
    const AudioClip* activeOneShot_ = nullptr;

    float menuMusicFade_ = 0.0f;
    float driftMusicFade_ = 0.0f;
    std::atomic<float> engineSpeed_{0.0f};
    std::atomic<float> skidAmount_{0.0f};
    std::atomic<float> oneShotGain_{1.0f};
    std::atomic<float> musicVolume_{0.72f};
    std::atomic<float> sfxVolume_{0.88f};
    std::atomic<const AudioClip*> pendingOneShot_{nullptr};
    std::atomic<AudioMusicScene> musicScene_{AudioMusicScene::None};
    std::atomic<bool> paused_{false};

    std::shared_ptr<oboe::AudioStream> stream_;
    std::atomic<bool> started_{false};
};
