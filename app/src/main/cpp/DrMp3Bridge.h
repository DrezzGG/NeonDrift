#pragma once
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

uint64_t nd_dr_mp3_decode_memory(
    const unsigned char* encoded,
    size_t encodedLength,
    uint64_t maxFrames,
    int* channels,
    int* sampleRate,
    float** pcmOutput);

void nd_dr_mp3_free(void* memory);

#ifdef __cplusplus
}
#endif
