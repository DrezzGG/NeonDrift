#include "AudioEngine.h"

#include <android/log.h>
#include <algorithm>
#include <cmath>

#define AUDIO_LOG_TAG "NeonDriftAudio"
#define AUDIO_LOGI(...) __android_log_print(ANDROID_LOG_INFO, AUDIO_LOG_TAG, __VA_ARGS__)
#define AUDIO_LOGW(...) __android_log_print(ANDROID_LOG_WARN, AUDIO_LOG_TAG, __VA_ARGS__)
#define AUDIO_LOGE(...) __android_log_print(ANDROID_LOG_ERROR, AUDIO_LOG_TAG, __VA_ARGS__)

AudioEngine::~AudioEngine() {
    stop();
}

void AudioEngine::setEngineLayers(const std::array<const AudioClip*, 6>& clips) {
    engineLayers_ = clips;
    engineCursors_.fill(0.0);
}

void AudioEngine::setSkidClip(const AudioClip* clip) {
    skidClip_ = clip;
    skidCursor_ = 0.0;
}

void AudioEngine::setEngineSpeed(float normalizedSpeed) {
    engineSpeed_.store(
        std::max(0.0f, std::min(1.0f, normalizedSpeed)),
        std::memory_order_relaxed);
}

void AudioEngine::setSkidAmount(float amount) {
    skidAmount_.store(
        std::max(0.0f, std::min(1.0f, amount)),
        std::memory_order_relaxed);
}

void AudioEngine::setPaused(bool paused) {
    paused_.store(paused, std::memory_order_relaxed);
}

bool AudioEngine::playOneShot(const AudioClip* clip, float gain) {
    if (clip == nullptr || !clip->valid() || !started_.load()) {
        return false;
    }

    oneShotGain_.store(std::max(0.0f, std::min(1.0f, gain)),
                       std::memory_order_relaxed);
    pendingOneShot_.store(clip, std::memory_order_release);
    return true;
}

bool AudioEngine::start() {
    if (started_.load()) {
        return true;
    }

    oboe::AudioStreamBuilder builder;
    builder.setDirection(oboe::Direction::Output)
        ->setPerformanceMode(oboe::PerformanceMode::LowLatency)
        ->setSharingMode(oboe::SharingMode::Shared)
        ->setFormat(oboe::AudioFormat::Float)
        ->setChannelCount(2)
        ->setSampleRate(48000)
        ->setDataCallback(this)
        ->setErrorCallback(this);

    const oboe::Result openResult = builder.openStream(stream_);
    if (openResult != oboe::Result::OK || !stream_) {
        AUDIO_LOGW("Oboe output unavailable (%s); audio stays silent",
                   oboe::convertToText(openResult));
        stream_.reset();
        return false;
    }

    const oboe::Result startResult = stream_->requestStart();
    if (startResult != oboe::Result::OK) {
        AUDIO_LOGW("Oboe requestStart failed (%s); audio stays silent",
                   oboe::convertToText(startResult));
        stream_->close();
        stream_.reset();
        return false;
    }

    started_.store(true);
    AUDIO_LOGI("Oboe output started: %d Hz, %d channels",
               stream_->getSampleRate(), stream_->getChannelCount());
    return true;
}

void AudioEngine::stop() {
    if (!stream_) {
        started_.store(false);
        return;
    }

    stream_->requestStop();
    stream_->close();
    stream_.reset();
    started_.store(false);
    pendingOneShot_.store(nullptr);
    AUDIO_LOGI("Oboe output stopped");
}

float AudioEngine::readClipSample(
    const AudioClip* clip,
    double cursor,
    int outputChannel) {
    if (clip == nullptr || !clip->valid()) {
        return 0.0f;
    }

    const std::size_t frames = clip->frameCount();
    if (frames == 0) {
        return 0.0f;
    }

    double wrapped = std::fmod(cursor, static_cast<double>(frames));
    if (wrapped < 0.0) wrapped += static_cast<double>(frames);

    const std::size_t first = static_cast<std::size_t>(wrapped);
    const std::size_t second = (first + 1) % frames;
    const float fraction = static_cast<float>(wrapped - first);

    const std::size_t sourceChannel =
        clip->channels == 1
            ? 0u
            : static_cast<std::size_t>(
                  std::max(0, std::min(outputChannel, clip->channels - 1)));

    const float a = clip->pcm[first * clip->channels + sourceChannel];
    const float b = clip->pcm[second * clip->channels + sourceChannel];
    return a + (b - a) * fraction;
}

oboe::DataCallbackResult AudioEngine::onAudioReady(
    oboe::AudioStream* stream,
    void* audioData,
    std::int32_t numFrames) {
    auto* output = static_cast<float*>(audioData);
    if (output == nullptr || numFrames <= 0 || stream == nullptr) {
        return oboe::DataCallbackResult::Continue;
    }

    constexpr float kEngineGain = 0.17f;
    constexpr float kSkidGain = 0.32f;
    constexpr float kOneShotMasterGain = 0.75f;

    const int outputChannels = stream->getChannelCount();
    const int outputRate = std::max(1, stream->getSampleRate());
    const bool paused = paused_.load(std::memory_order_relaxed);

    const float speed = engineSpeed_.load(std::memory_order_relaxed);
    const float layerPosition = speed * 5.0f;
    const int lowLayer = std::max(0, std::min(5, static_cast<int>(layerPosition)));
    const int highLayer = std::min(5, lowLayer + 1);
    const float highWeight = layerPosition - static_cast<float>(lowLayer);
    const float lowWeight = 1.0f - highWeight;
    const float skidAmount = skidAmount_.load(std::memory_order_relaxed);

    const AudioClip* oneShot = pendingOneShot_.load(std::memory_order_acquire);
    if (oneShot != activeOneShot_) {
        activeOneShot_ = oneShot;
        oneShotCursor_ = 0.0;
    }
    const float oneShotGain = oneShotGain_.load(std::memory_order_relaxed);

    for (std::int32_t frame = 0; frame < numFrames; ++frame) {
        float left = 0.0f;
        float right = 0.0f;

        if (!paused) {
            for (int layer = 0; layer < 6; ++layer) {
                const AudioClip* clip = engineLayers_[static_cast<std::size_t>(layer)];
                if (clip == nullptr || !clip->valid()) {
                    continue;
                }

                float weight = 0.0f;
                if (lowLayer == highLayer) {
                    weight = layer == lowLayer ? 1.0f : 0.0f;
                } else if (layer == lowLayer) {
                    weight = lowWeight;
                } else if (layer == highLayer) {
                    weight = highWeight;
                }

                if (weight > 0.0f) {
                    left += readClipSample(clip, engineCursors_[layer], 0) *
                            weight * kEngineGain;
                    right += readClipSample(
                        clip, engineCursors_[layer],
                        outputChannels > 1 ? 1 : 0) * weight * kEngineGain;
                }

                engineCursors_[layer] +=
                    static_cast<double>(clip->sampleRate) / outputRate;
                if (engineCursors_[layer] >= clip->frameCount()) {
                    engineCursors_[layer] =
                        std::fmod(engineCursors_[layer],
                                  static_cast<double>(clip->frameCount()));
                }
            }

            if (skidClip_ != nullptr && skidClip_->valid() && skidAmount > 0.001f) {
                left += readClipSample(skidClip_, skidCursor_, 0) *
                        skidAmount * kSkidGain;
                right += readClipSample(
                    skidClip_, skidCursor_,
                    outputChannels > 1 ? 1 : 0) * skidAmount * kSkidGain;

                skidCursor_ +=
                    static_cast<double>(skidClip_->sampleRate) / outputRate;
                if (skidCursor_ >= skidClip_->frameCount()) {
                    skidCursor_ = std::fmod(
                        skidCursor_, static_cast<double>(skidClip_->frameCount()));
                }
            }

            if (oneShot != nullptr && oneShot->valid()) {
                left += readClipSample(oneShot, oneShotCursor_, 0) *
                        oneShotGain * kOneShotMasterGain;
                right += readClipSample(
                    oneShot, oneShotCursor_,
                    outputChannels > 1 ? 1 : 0) *
                    oneShotGain * kOneShotMasterGain;

                oneShotCursor_ +=
                    static_cast<double>(oneShot->sampleRate) / outputRate;
                if (oneShotCursor_ >= oneShot->frameCount()) {
                    const AudioClip* expected = oneShot;
                    pendingOneShot_.compare_exchange_strong(
                        expected, nullptr, std::memory_order_acq_rel);
                    activeOneShot_ = nullptr;
                    oneShot = nullptr;
                    oneShotCursor_ = 0.0;
                }
            }
        }

        // Soft limiter prevents summed engine, tire and effect layers clipping.
        left = left / (1.0f + std::abs(left));
        right = right / (1.0f + std::abs(right));

        const std::size_t base =
            static_cast<std::size_t>(frame) * outputChannels;
        output[base] = left;
        if (outputChannels > 1) {
            output[base + 1] = right;
        }
    }

    return oboe::DataCallbackResult::Continue;
}

void AudioEngine::onErrorAfterClose(
    oboe::AudioStream*,
    oboe::Result error) {
    started_.store(false);
    AUDIO_LOGE("Oboe stream closed after error: %s",
               oboe::convertToText(error));
}
