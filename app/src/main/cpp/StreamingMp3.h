#pragma once

#include <android/asset_manager.h>
#include <atomic>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>

// Background MP3 decoder feeding a bounded single-producer/single-consumer ring.
// The Oboe callback only calls popFrame(); file I/O and MP3 decoding happen here.
class StreamingMp3 final {
public:
    StreamingMp3() = default;
    ~StreamingMp3();

    StreamingMp3(const StreamingMp3&) = delete;
    StreamingMp3& operator=(const StreamingMp3&) = delete;

    bool start(AAssetManager* manager, const char* assetPath, bool looping);
    void setPlaying(bool playing);
    void playFromStart();
    bool popFrame(float& left, float& right);
    int sampleRate() const;
    bool isFinished() const;
    void stop();

private:
    struct StereoFrame {
        float left = 0.0f;
        float right = 0.0f;
    };

    static constexpr std::uint64_t kRingCapacity = 65536;
    static constexpr std::uint64_t kDecodeChunkFrames = 1024;

    void workerMain();

    AAssetManager* manager_ = nullptr;
    std::string assetPath_;
    bool looping_ = false;
    std::vector<StereoFrame> ring_;
    std::thread worker_;

    alignas(64) std::atomic<std::uint64_t> readPosition_{0};
    alignas(64) std::atomic<std::uint64_t> writePosition_{0};
    std::atomic<int> sampleRate_{0};
    std::atomic<bool> running_{false};
    std::atomic<bool> playing_{false};
    std::atomic<bool> restartRequested_{false};
    std::atomic<bool> flushRequested_{false};
    std::atomic<bool> ready_{false};
    std::atomic<bool> finished_{false};
};
