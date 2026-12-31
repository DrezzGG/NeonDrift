#include <stdint.h>
#include <stdlib.h>

#define DR_MP3_IMPLEMENTATION
#include "third_party/dr_mp3.h"

uint64_t nd_dr_mp3_decode_memory(
    const unsigned char* encoded,
    size_t encodedLength,
    uint64_t maxFrames,
    int* channels,
    int* sampleRate,
    float** pcmOutput) {
    if (channels) *channels = 0;
    if (sampleRate) *sampleRate = 0;
    if (pcmOutput) *pcmOutput = NULL;

    if (encoded == NULL || encodedLength == 0 || channels == NULL ||
        sampleRate == NULL || pcmOutput == NULL) {
        return 0;
    }

    drmp3 mp3;
    if (!drmp3_init_memory(&mp3, encoded, encodedLength, NULL)) {
        return 0;
    }

    const drmp3_uint64 totalFrames = drmp3_get_pcm_frame_count(&mp3);
    if (totalFrames == 0 || totalFrames > maxFrames ||
        mp3.channels == 0 || mp3.channels > 2 ||
        totalFrames > SIZE_MAX / mp3.channels / sizeof(float)) {
        drmp3_uninit(&mp3);
        return 0;
    }

    const size_t sampleCount = (size_t)totalFrames * (size_t)mp3.channels;
    float* pcm = (float*)malloc(sampleCount * sizeof(float));
    if (pcm == NULL) {
        drmp3_uninit(&mp3);
        return 0;
    }

    const drmp3_uint64 framesRead =
        drmp3_read_pcm_frames_f32(&mp3, totalFrames, pcm);

    *channels = (int)mp3.channels;
    *sampleRate = (int)mp3.sampleRate;
    drmp3_uninit(&mp3);

    if (framesRead == 0) {
        free(pcm);
        *channels = 0;
        *sampleRate = 0;
        return 0;
    }

    *pcmOutput = pcm;
    return (uint64_t)framesRead;
}

void nd_dr_mp3_free(void* memory) {
    free(memory);
}
