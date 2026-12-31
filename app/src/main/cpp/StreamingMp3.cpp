#include "StreamingMp3.h"

#include "third_party/dr_mp3.h"

#include <android/log.h>

#include <chrono>
#include <cstdio>
#include <thread>
#include <vector>

#define STREAM_LOG_TAG "NeonDriftMusic"
#define STREAM_LOGI(...) __android_log_print(ANDROID_LOG_INFO, STREAM_LOG_TAG, __VA_ARGS__)
#define STREAM_LOGW(...) __android_log_print(ANDROID_LOG_WARN, STREAM_LOG_TAG, __VA_ARGS__)

namespace {
size_t readAssetBytes(void* userData, void* output, size_t bytesToRead) {
    auto* asset = static_cast<AAsset*>(userData);
    if (asset == nullptr || output == nullptr) return 0;

    size_t totalRead = 0;
    auto* destination = static_cast<unsigned char*>(output);
    while (totalRead < bytesToRead) {
        const int count = AAsset_read(
            asset, destination + totalRead, bytesToRead - totalRead);
        if (count <= 0) break;
        totalRead += static_cast<size_t>(count);
    }
    return totalRead;
}

drmp3_bool32 seekAsset(void* userData, int offset, drmp3_seek_origin origin) {
    auto* asset = static_cast<AAsset*>(userData);
    if (asset == nullptr) return DRMP3_FALSE;

    int whence = SEEK_SET;
    if (origin == DRMP3_SEEK_CUR) whence = SEEK_CUR;
    if (origin == DRMP3_SEEK_END) whence = SEEK_END;
    return AAsset_seek(asset, static_cast<off_t>(offset), whence) >= 0
        ? DRMP3_TRUE : DRMP3_FALSE;
}

drmp3_bool32 tellAsset(void* userData, drmp3_int64* cursor) {
    auto* asset = static_cast<AAsset*>(userData);
    if (asset == nullptr || cursor == nullptr) return DRMP3_FALSE;
    const off_t position = AAsset_seek(asset, 0, SEEK_CUR);
    if (position < 0) return DRMP3_FALSE;
    *cursor = static_cast<drmp3_int64>(position);
    return DRMP3_TRUE;
}
} // namespace

StreamingMp3::~StreamingMp3() {
    stop();
}

bool StreamingMp3::start(
    AAssetManager* manager,
    const char* assetPath,
    bool looping) {
    if (running_.load(std::memory_order_acquire)) return true;
    if (manager == nullptr || assetPath == nullptr || assetPath[0] == '\0') {
        STREAM_LOGW("MP3 stream has no asset manager or path; keeping channel silent");
        return false;
    }

    manager_ = manager;
    assetPath_ = assetPath;
    looping_ = looping;
    ring_.assign(static_cast<std::size_t>(kRingCapacity), StereoFrame{});
    readPosition_.store(0, std::memory_order_relaxed);
    writePosition_.store(0, std::memory_order_relaxed);
    sampleRate_.store(0, std::memory_order_relaxed);
    playing_.store(false, std::memory_order_relaxed);
    restartRequested_.store(false, std::memory_order_relaxed);
    flushRequested_.store(false, std::memory_order_relaxed);
    ready_.store(false, std::memory_order_relaxed);
    finished_.store(false, std::memory_order_relaxed);
    running_.store(true, std::memory_order_release);

    try {
        worker_ = std::thread(&StreamingMp3::workerMain, this);
    } catch (...) {
        running_.store(false, std::memory_order_release);
        ring_.clear();
        STREAM_LOGW("Could not create MP3 worker for %s", assetPath_.c_str());
        return false;
    }
    return true;
}

void StreamingMp3::setPlaying(bool playing) {
    if (!running_.load(std::memory_order_acquire)) return;
    if (playing) finished_.store(false, std::memory_order_relaxed);
    playing_.store(playing, std::memory_order_release);
}

void StreamingMp3::playFromStart() {
    if (!running_.load(std::memory_order_acquire)) return;
    finished_.store(false, std::memory_order_relaxed);
    flushRequested_.store(true, std::memory_order_release);
    restartRequested_.store(true, std::memory_order_release);
    playing_.store(true, std::memory_order_release);
}

bool StreamingMp3::popFrame(float& left, float& right) {
    if (flushRequested_.exchange(false, std::memory_order_acq_rel)) {
        const std::uint64_t write =
            writePosition_.load(std::memory_order_acquire);
        readPosition_.store(write, std::memory_order_release);
    }

    const std::uint64_t read =
        readPosition_.load(std::memory_order_relaxed);
    const std::uint64_t write =
        writePosition_.load(std::memory_order_acquire);
    if (read >= write || ring_.empty()) return false;

    const StereoFrame& frame =
        ring_[static_cast<std::size_t>(read % kRingCapacity)];
    left = frame.left;
    right = frame.right;
    readPosition_.store(read + 1, std::memory_order_release);
    return true;
}

int StreamingMp3::sampleRate() const {
    return sampleRate_.load(std::memory_order_acquire);
}

bool StreamingMp3::isFinished() const {
    return finished_.load(std::memory_order_acquire);
}

void StreamingMp3::stop() {
    running_.store(false, std::memory_order_release);
    playing_.store(false, std::memory_order_release);
    if (worker_.joinable()) worker_.join();
    ring_.clear();
    manager_ = nullptr;
    assetPath_.clear();
}

void StreamingMp3::workerMain() {
    AAsset* asset = AAssetManager_open(
        manager_, assetPath_.c_str(), AASSET_MODE_RANDOM);
    if (asset == nullptr) {
        STREAM_LOGW("MP3 asset not found: %s", assetPath_.c_str());
        finished_.store(true, std::memory_order_release);
        running_.store(false, std::memory_order_release);
        return;
    }

    drmp3 decoder{};
    const auto initializeDecoder = [&]() {
        return drmp3_init(
            &decoder, readAssetBytes, seekAsset, tellAsset,
            nullptr, asset, nullptr) == DRMP3_TRUE;
    };

    bool decoderInitialized = initializeDecoder();
    if (!decoderInitialized || decoder.channels < 1 ||
        decoder.channels > 2 || decoder.sampleRate < 8000 ||
        decoder.sampleRate > 192000) {
        STREAM_LOGW("MP3 stream initialization failed: %s", assetPath_.c_str());
        if (decoderInitialized) drmp3_uninit(&decoder);
        AAsset_close(asset);
        finished_.store(true, std::memory_order_release);
        running_.store(false, std::memory_order_release);
        return;
    }

    sampleRate_.store(static_cast<int>(decoder.sampleRate),
                      std::memory_order_release);
    ready_.store(true, std::memory_order_release);
    STREAM_LOGI("Streaming MP3 %s (%u Hz, %u channels, loop=%s)",
                assetPath_.c_str(), decoder.sampleRate, decoder.channels,
                looping_ ? "yes" : "no");

    std::vector<float> decoded(
        static_cast<std::size_t>(kDecodeChunkFrames) * 2u, 0.0f);

    const auto resetDecoder = [&]() {
        if (decoderInitialized) {
            drmp3_uninit(&decoder);
            decoderInitialized = false;
        }
        if (AAsset_seek(asset, 0, SEEK_SET) < 0) return false;
        decoderInitialized = initializeDecoder();
        if (!decoderInitialized) return false;
        sampleRate_.store(static_cast<int>(decoder.sampleRate),
                          std::memory_order_release);
        return true;
    };

    while (running_.load(std::memory_order_acquire)) {
        if (restartRequested_.exchange(false, std::memory_order_acq_rel)) {
            if (!resetDecoder()) {
                STREAM_LOGW("Could not rewind MP3 stream: %s", assetPath_.c_str());
                finished_.store(true, std::memory_order_release);
                playing_.store(false, std::memory_order_release);
                break;
            }
        }

        if (!playing_.load(std::memory_order_acquire)) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            continue;
        }

        const std::uint64_t read =
            readPosition_.load(std::memory_order_acquire);
        std::uint64_t write =
            writePosition_.load(std::memory_order_relaxed);
        if (write - read >= kRingCapacity - kDecodeChunkFrames) {
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
            continue;
        }

        const drmp3_uint64 framesRead = drmp3_read_pcm_frames_f32(
            &decoder, kDecodeChunkFrames, decoded.data());
        if (framesRead == 0) {
            if (looping_) {
                if (!resetDecoder()) {
                    STREAM_LOGW("MP3 loop rewind failed: %s", assetPath_.c_str());
                    finished_.store(true, std::memory_order_release);
                    playing_.store(false, std::memory_order_release);
                }
            } else {
                finished_.store(true, std::memory_order_release);
                playing_.store(false, std::memory_order_release);
            }
            continue;
        }

        for (drmp3_uint64 frame = 0; frame < framesRead; ++frame) {
            const std::size_t base =
                static_cast<std::size_t>(frame) * decoder.channels;
            StereoFrame value;
            value.left = decoded[base];
            value.right = decoder.channels > 1 ? decoded[base + 1] : value.left;
            ring_[static_cast<std::size_t>(write % kRingCapacity)] = value;
            ++write;
        }
        writePosition_.store(write, std::memory_order_release);
    }

    if (decoderInitialized) drmp3_uninit(&decoder);
    AAsset_close(asset);
    ready_.store(false, std::memory_order_release);
    STREAM_LOGI("MP3 stream worker stopped: %s", assetPath_.c_str());
}
