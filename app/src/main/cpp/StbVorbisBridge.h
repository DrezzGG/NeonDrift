#pragma once
#ifdef __cplusplus
extern "C" {
#endif
int nd_stb_vorbis_decode_memory(const unsigned char* encoded, int encodedLength,
                                int* channels, int* sampleRate, short** pcmOutput);
void nd_stb_vorbis_free(void* memory);
#ifdef __cplusplus
}
#endif
