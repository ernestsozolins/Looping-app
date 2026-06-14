#include "WavIo.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "Log.h"

namespace looping {

namespace {
void putLE32(FILE* f, uint32_t v) { fwrite(&v, 4, 1, f); }
void putLE16(FILE* f, uint16_t v) { fwrite(&v, 2, 1, f); }

inline int16_t toPcm16(float s) {
    s = std::clamp(s, -1.0f, 1.0f);
    return static_cast<int16_t>(std::lround(s * 32767.0f));
}
} // namespace

bool WavIo::writePcm16(const std::string& path,
                       const float* interleaved,
                       int64_t numFrames,
                       int32_t numChannels,
                       int32_t sampleRate) {
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) {
        LOGE("WavIo: cannot open %s for writing", path.c_str());
        return false;
    }

    const int32_t bitsPerSample = 16;
    const int32_t blockAlign = numChannels * bitsPerSample / 8;
    const int32_t byteRate = sampleRate * blockAlign;
    const uint32_t dataBytes = static_cast<uint32_t>(numFrames * blockAlign);

    // RIFF header
    fwrite("RIFF", 1, 4, f);
    putLE32(f, 36 + dataBytes);
    fwrite("WAVE", 1, 4, f);

    // fmt chunk
    fwrite("fmt ", 1, 4, f);
    putLE32(f, 16);                 // PCM fmt chunk size
    putLE16(f, 1);                  // audio format = PCM
    putLE16(f, static_cast<uint16_t>(numChannels));
    putLE32(f, static_cast<uint32_t>(sampleRate));
    putLE32(f, static_cast<uint32_t>(byteRate));
    putLE16(f, static_cast<uint16_t>(blockAlign));
    putLE16(f, static_cast<uint16_t>(bitsPerSample));

    // data chunk
    fwrite("data", 1, 4, f);
    putLE32(f, dataBytes);

    // Quantise in modest blocks to avoid a large temp allocation.
    const int64_t totalSamples = numFrames * numChannels;
    constexpr int64_t kBlock = 4096;
    int16_t buf[kBlock];
    for (int64_t i = 0; i < totalSamples; ) {
        int64_t n = std::min<int64_t>(kBlock, totalSamples - i);
        for (int64_t j = 0; j < n; ++j) buf[j] = toPcm16(interleaved[i + j]);
        fwrite(buf, sizeof(int16_t), static_cast<size_t>(n), f);
        i += n;
    }

    fclose(f);
    LOGI("WavIo: wrote %s (%lld frames, %d ch)", path.c_str(),
         static_cast<long long>(numFrames), numChannels);
    return true;
}

} // namespace looping
