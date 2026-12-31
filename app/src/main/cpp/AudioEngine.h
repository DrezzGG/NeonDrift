#pragma once

#include "AssetLoader.h"
#include <oboe/Oboe.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>

class AudioEngine final : public oboe::AudioStreamDataCallback,
                          public oboe::AudioStreamErrorCallback {
public:
    AudioEngine() = default;
    ~AudioEngine() override;

    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    void setEngineLayers(const std::array<const AudioClip*, 6>& clips);
    void setSkidClip(const AudioClip* clip);

    void setEngineSpeed(float normalizedSpeed);
    void setSkidAmount(float amount);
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
    static float readClipSample(
        const AudioClip* clip,
        double cursor,
        int outputChannel);

    std::array<const AudioClip*, 6> engineLayers_{};
    const AudioClip* skidClip_ = nullptr;

    std::array<double, 6> engineCursors_{};
    double skidCursor_ = 0.0;
    double oneShotCursor_ = 0.0;
    const AudioClip* activeOneShot_ = nullptr;

    std::atomic<float> engineSpeed_{0.0f};
    std::atomic<float> skidAmount_{0.0f};
    std::atomic<float> oneShotGain_{1.0f};
    std::atomic<const AudioClip*> pendingOneShot_{nullptr};
    std::atomic<bool> paused_{false};

    std::shared_ptr<oboe::AudioStream> stream_;
    std::atomic<bool> started_{false};
};
