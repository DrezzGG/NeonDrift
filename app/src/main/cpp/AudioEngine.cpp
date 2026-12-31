#include "AudioEngine.h"

#include <android/log.h>
#include <algorithm>
#include <cmath>

#define AUDIO_LOG_TAG "NeonDriftAudio"
#define AUDIO_LOGI(...) __android_log_print(ANDROID_LOG_INFO, AUDIO_LOG_TAG, __VA_ARGS__)
#define AUDIO_LOGW(...) __android_log_print(ANDROID_LOG_WARN, AUDIO_LOG_TAG, __VA_ARGS__)
#define AUDIO_LOGE(...) __android_log_print(ANDROID_LOG_ERROR, AUDIO_LOG_TAG, __VA_ARGS__)

namespace {
float clampVolume(float value) {
    if (!std::isfinite(value)) return 0.0f;
    return std::max(0.0f, std::min(1.0f, value));
}
} // namespace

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

void AudioEngine::setMusicStreams(
    StreamingMp3* menuMusic,
    StreamingMp3* driftMusic) {
    menuMusic_ = menuMusic;
    driftMusic_ = driftMusic;
}

void AudioEngine::setRaceCueStreams(
    const std::array<StreamingMp3*, 4>& cues) {
    raceCueStreams_ = cues;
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

void AudioEngine::setMusicScene(AudioMusicScene scene) {
    musicScene_.store(scene, std::memory_order_release);
    if (scene == AudioMusicScene::Menu && menuMusic_ != nullptr) {
        menuMusic_->setPlaying(true);
    } else if (scene == AudioMusicScene::Drift && driftMusic_ != nullptr) {
        driftMusic_->setPlaying(true);
    }
}

void AudioEngine::setMusicVolume(float volume) {
    musicVolume_.store(clampVolume(volume), std::memory_order_relaxed);
}

void AudioEngine::setSfxVolume(float volume) {
    sfxVolume_.store(clampVolume(volume), std::memory_order_relaxed);
}

bool AudioEngine::playRaceCue(RaceAudioCue cue) {
    const std::size_t index = static_cast<std::size_t>(cue);
    if (index >= raceCueStreams_.size() || raceCueStreams_[index] == nullptr) {
        return false;
    }
    raceCueStreams_[index]->playFromStart();
    return true;
}

void AudioEngine::setPaused(bool paused) {
    paused_.store(paused, std::memory_order_relaxed);
}

bool AudioEngine::playOneShot(const AudioClip* clip, float gain) {
    if (clip == nullptr || !clip->valid() || !started_.load()) {
        return false;
    }

    oneShotGain_.store(clampVolume(gain), std::memory_order_relaxed);
    pendingOneShot_.store(clip, std::memory_order_release);
    return true;
}

bool AudioEngine::start() {
    if (started_.load()) return true;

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
    if (clip == nullptr || !clip->valid()) return 0.0f;

    const std::size_t frames = clip->frameCount();
    if (frames == 0) return 0.0f;

    double wrapped = std::fmod(cursor, static_cast<double>(frames));
    if (wrapped < 0.0) wrapped += static_cast<double>(frames);

    const std::size_t first = static_cast<std::size_t>(wrapped);
    const std::size_t second = (first + 1) % frames;
    const float fraction = static_cast<float>(wrapped - first);
    const std::size_t sourceChannel = clip->channels == 1
        ? 0u
        : static_cast<std::size_t>(
              std::max(0, std::min(outputChannel, clip->channels - 1)));

    const float a = clip->pcm[first * clip->channels + sourceChannel];
    const float b = clip->pcm[second * clip->channels + sourceChannel];
    return a + (b - a) * fraction;
}

bool AudioEngine::readStreamSample(
    StreamingMp3* source,
    StreamCursor& cursor,
    int outputRate,
    float& left,
    float& right) {
    if (source == nullptr || outputRate <= 0) return false;
    const int sourceRate = source->sampleRate();
    if (sourceRate <= 0) return false;

    if (!cursor.primed) {
        if (!source->popFrame(cursor.left0, cursor.right0) ||
            !source->popFrame(cursor.left1, cursor.right1)) {
            cursor.primed = false;
            cursor.phase = 0.0;
            return false;
        }
        cursor.phase = 0.0;
        cursor.primed = true;
    }

    left = cursor.left0 + (cursor.left1 - cursor.left0) *
           static_cast<float>(cursor.phase);
    right = cursor.right0 + (cursor.right1 - cursor.right0) *
            static_cast<float>(cursor.phase);

    cursor.phase += static_cast<double>(sourceRate) /
                    static_cast<double>(outputRate);
    while (cursor.phase >= 1.0) {
        cursor.left0 = cursor.left1;
        cursor.right0 = cursor.right1;
        if (!source->popFrame(cursor.left1, cursor.right1)) {
            cursor.primed = false;
            cursor.phase = 0.0;
            break;
        }
        cursor.phase -= 1.0;
    }
    return true;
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
    constexpr float kRaceCueGain = 0.82f;
    constexpr float kMusicFadeSeconds = 0.65f;

    const int outputChannels = stream->getChannelCount();
    const int outputRate = std::max(1, stream->getSampleRate());
    const bool paused = paused_.load(std::memory_order_relaxed);
    const float sfxVolume = sfxVolume_.load(std::memory_order_relaxed);
    const float musicVolume = musicVolume_.load(std::memory_order_relaxed);

    const float speed = engineSpeed_.load(std::memory_order_relaxed);
    const float layerPosition = speed * 5.0f;
    const int lowLayer = std::max(0, std::min(5, static_cast<int>(layerPosition)));
    const int highLayer = std::min(5, lowLayer + 1);
    const float highWeight = layerPosition - static_cast<float>(lowLayer);
    const float lowWeight = 1.0f - highWeight;
    const float skidAmount = skidAmount_.load(std::memory_order_relaxed);
    const AudioMusicScene scene =
        musicScene_.load(std::memory_order_acquire);
    const float fadeStep =
        1.0f / (static_cast<float>(outputRate) * kMusicFadeSeconds);

    const AudioClip* oneShot = pendingOneShot_.load(std::memory_order_acquire);
    if (oneShot != activeOneShot_) {
        activeOneShot_ = oneShot;
        oneShotCursor_ = 0.0;
    }
    const float oneShotGain = oneShotGain_.load(std::memory_order_relaxed);

    for (std::int32_t frame = 0; frame < numFrames; ++frame) {
        float left = 0.0f;
        float right = 0.0f;

        const float targetMenu = scene == AudioMusicScene::Menu ? 1.0f : 0.0f;
        const float targetDrift = scene == AudioMusicScene::Drift ? 1.0f : 0.0f;
        menuMusicFade_ += std::max(-fadeStep,
            std::min(fadeStep, targetMenu - menuMusicFade_));
        driftMusicFade_ += std::max(-fadeStep,
            std::min(fadeStep, targetDrift - driftMusicFade_));

        if (!paused) {
            for (int layer = 0; layer < 6; ++layer) {
                const AudioClip* clip =
                    engineLayers_[static_cast<std::size_t>(layer)];
                if (clip == nullptr || !clip->valid()) continue;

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
                            weight * kEngineGain * sfxVolume;
                    right += readClipSample(
                        clip, engineCursors_[layer],
                        outputChannels > 1 ? 1 : 0) *
                        weight * kEngineGain * sfxVolume;
                }

                engineCursors_[layer] +=
                    static_cast<double>(clip->sampleRate) / outputRate;
                if (engineCursors_[layer] >= clip->frameCount()) {
                    engineCursors_[layer] = std::fmod(
                        engineCursors_[layer],
                        static_cast<double>(clip->frameCount()));
                }
            }

            if (skidClip_ != nullptr && skidClip_->valid() &&
                skidAmount > 0.001f) {
                left += readClipSample(skidClip_, skidCursor_, 0) *
                        skidAmount * kSkidGain * sfxVolume;
                right += readClipSample(
                    skidClip_, skidCursor_,
                    outputChannels > 1 ? 1 : 0) *
                    skidAmount * kSkidGain * sfxVolume;
                skidCursor_ +=
                    static_cast<double>(skidClip_->sampleRate) / outputRate;
                if (skidCursor_ >= skidClip_->frameCount()) {
                    skidCursor_ = std::fmod(
                        skidCursor_, static_cast<double>(skidClip_->frameCount()));
                }
            }

            float musicLeft = 0.0f;
            float musicRight = 0.0f;
            if (menuMusicFade_ > 0.0001f &&
                readStreamSample(menuMusic_, musicCursors_[0], outputRate,
                                 musicLeft, musicRight)) {
                left += musicLeft * menuMusicFade_ * musicVolume;
                right += musicRight * menuMusicFade_ * musicVolume;
            }

            musicLeft = musicRight = 0.0f;
            if (driftMusicFade_ > 0.0001f &&
                readStreamSample(driftMusic_, musicCursors_[1], outputRate,
                                 musicLeft, musicRight)) {
                left += musicLeft * driftMusicFade_ * musicVolume;
                right += musicRight * driftMusicFade_ * musicVolume;
            }

            if (menuMusic_ != nullptr && scene != AudioMusicScene::Menu &&
                menuMusicFade_ <= 0.0001f) {
                menuMusic_->setPlaying(false);
                musicCursors_[0] = StreamCursor{};
            }
            if (driftMusic_ != nullptr && scene != AudioMusicScene::Drift &&
                driftMusicFade_ <= 0.0001f) {
                driftMusic_->setPlaying(false);
                musicCursors_[1] = StreamCursor{};
            }

            for (std::size_t cue = 0; cue < raceCueStreams_.size(); ++cue) {
                float cueLeft = 0.0f;
                float cueRight = 0.0f;
                if (readStreamSample(raceCueStreams_[cue],
                                     raceCueCursors_[cue], outputRate,
                                     cueLeft, cueRight)) {
                    left += cueLeft * kRaceCueGain * sfxVolume;
                    right += cueRight * kRaceCueGain * sfxVolume;
                }
            }

            if (oneShot != nullptr && oneShot->valid()) {
                left += readClipSample(oneShot, oneShotCursor_, 0) *
                        oneShotGain * kOneShotMasterGain * sfxVolume;
                right += readClipSample(
                    oneShot, oneShotCursor_,
                    outputChannels > 1 ? 1 : 0) *
                    oneShotGain * kOneShotMasterGain * sfxVolume;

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

        // Soft limiter prevents the independent music and SFX buses clipping.
        left = left / (1.0f + std::abs(left));
        right = right / (1.0f + std::abs(right));

        const std::size_t base =
            static_cast<std::size_t>(frame) * outputChannels;
        output[base] = left;
        if (outputChannels > 1) output[base + 1] = right;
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
