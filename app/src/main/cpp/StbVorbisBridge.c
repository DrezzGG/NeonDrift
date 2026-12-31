#include <stdlib.h>
#include "third_party/stb_vorbis.c"

int nd_stb_vorbis_decode_memory(const unsigned char* encoded, int encodedLength,
                                int* channels, int* sampleRate, short** pcmOutput) {
    return stb_vorbis_decode_memory(encoded, encodedLength, channels, sampleRate, pcmOutput);
}
void nd_stb_vorbis_free(void* memory) { free(memory); }
