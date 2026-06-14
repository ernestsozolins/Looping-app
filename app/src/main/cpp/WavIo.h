#pragma once

#include <cstdint>
#include <string>

namespace looping {

/**
 * Minimal RIFF/WAVE writer for 16-bit PCM. Input is float [-1, 1] and is
 * dithered-free hard-clipped + quantised to int16. Works for both mono stems
 * and the interleaved-stereo master mix.
 *
 * Writing to a plain filesystem path keeps the native layer free of Android
 * storage concerns; the Kotlin layer is responsible for exposing app-private
 * files through the Storage Access Framework when the user exports.
 */
class WavIo {
public:
    // interleaved: numChannels-interleaved float frames.
    static bool writePcm16(const std::string& path,
                           const float* interleaved,
                           int64_t numFrames,
                           int32_t numChannels,
                           int32_t sampleRate);
};

} // namespace looping
