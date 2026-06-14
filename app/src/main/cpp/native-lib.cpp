#include <jni.h>

#include <string>

#include "AudioEngine.h"

using looping::AudioEngine;

// The engine is created once and referenced from Kotlin by an opaque handle
// (its pointer as a jlong). This keeps JNI stateless and avoids global singletons.
static inline AudioEngine* engine(jlong h) {
    return reinterpret_cast<AudioEngine*>(h);
}

extern "C" {

JNIEXPORT jlong JNICALL
Java_com_looping_app_audio_NativeAudioEngine_nativeCreate(JNIEnv*, jobject) {
    return reinterpret_cast<jlong>(new AudioEngine());
}

JNIEXPORT void JNICALL
Java_com_looping_app_audio_NativeAudioEngine_nativeDestroy(JNIEnv*, jobject, jlong h) {
    delete engine(h);
}

JNIEXPORT jboolean JNICALL
Java_com_looping_app_audio_NativeAudioEngine_nativeStart(JNIEnv*, jobject, jlong h) {
    return engine(h)->start() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_looping_app_audio_NativeAudioEngine_nativeStop(JNIEnv*, jobject, jlong h) {
    engine(h)->stop();
}

JNIEXPORT void JNICALL
Java_com_looping_app_audio_NativeAudioEngine_nativeSetInputDeviceId(JNIEnv*, jobject, jlong h, jint id) {
    engine(h)->setInputDeviceId(id);
}

JNIEXPORT void JNICALL
Java_com_looping_app_audio_NativeAudioEngine_nativeSetOutputDeviceId(JNIEnv*, jobject, jlong h, jint id) {
    engine(h)->setOutputDeviceId(id);
}

// ---- Transport ----
JNIEXPORT void JNICALL
Java_com_looping_app_audio_NativeAudioEngine_nativePlay(JNIEnv*, jobject, jlong h) { engine(h)->play(); }

JNIEXPORT void JNICALL
Java_com_looping_app_audio_NativeAudioEngine_nativePause(JNIEnv*, jobject, jlong h) { engine(h)->pause(); }

JNIEXPORT void JNICALL
Java_com_looping_app_audio_NativeAudioEngine_nativeStopTransport(JNIEnv*, jobject, jlong h) { engine(h)->stopTransport(); }

JNIEXPORT void JNICALL
Java_com_looping_app_audio_NativeAudioEngine_nativeSeek(JNIEnv*, jobject, jlong h, jlong frame) { engine(h)->seek(frame); }

JNIEXPORT jboolean JNICALL
Java_com_looping_app_audio_NativeAudioEngine_nativeIsPlaying(JNIEnv*, jobject, jlong h) {
    return engine(h)->isPlaying() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jlong JNICALL
Java_com_looping_app_audio_NativeAudioEngine_nativePlayhead(JNIEnv*, jobject, jlong h) {
    return engine(h)->playheadFrames();
}

// ---- Tracks ----
JNIEXPORT jint JNICALL
Java_com_looping_app_audio_NativeAudioEngine_nativeCreateTrack(JNIEnv*, jobject, jlong h) {
    return engine(h)->createTrack();
}

JNIEXPORT void JNICALL
Java_com_looping_app_audio_NativeAudioEngine_nativeRemoveTrack(JNIEnv*, jobject, jlong h, jint id) {
    engine(h)->removeTrack(id);
}

JNIEXPORT void JNICALL
Java_com_looping_app_audio_NativeAudioEngine_nativeSetVolume(JNIEnv*, jobject, jlong h, jint id, jfloat v) {
    engine(h)->setTrackVolume(id, v);
}

JNIEXPORT void JNICALL
Java_com_looping_app_audio_NativeAudioEngine_nativeSetPan(JNIEnv*, jobject, jlong h, jint id, jfloat p) {
    engine(h)->setTrackPan(id, p);
}

JNIEXPORT void JNICALL
Java_com_looping_app_audio_NativeAudioEngine_nativeSetMuted(JNIEnv*, jobject, jlong h, jint id, jboolean m) {
    engine(h)->setTrackMuted(id, m == JNI_TRUE);
}

JNIEXPORT void JNICALL
Java_com_looping_app_audio_NativeAudioEngine_nativeSetSoloed(JNIEnv*, jobject, jlong h, jint id, jboolean s) {
    engine(h)->setTrackSoloed(id, s == JNI_TRUE);
}

// ---- Recording ----
JNIEXPORT jint JNICALL
Java_com_looping_app_audio_NativeAudioEngine_nativeStartRecording(JNIEnv*, jobject, jlong h) {
    return engine(h)->startRecording();
}

JNIEXPORT void JNICALL
Java_com_looping_app_audio_NativeAudioEngine_nativeStopRecording(JNIEnv*, jobject, jlong h) {
    engine(h)->stopRecording();
}

JNIEXPORT jboolean JNICALL
Java_com_looping_app_audio_NativeAudioEngine_nativeIsRecording(JNIEnv*, jobject, jlong h) {
    return engine(h)->isRecording() ? JNI_TRUE : JNI_FALSE;
}

// ---- Metronome ----
JNIEXPORT void JNICALL
Java_com_looping_app_audio_NativeAudioEngine_nativeSetMetronome(JNIEnv*, jobject, jlong h,
                                                                jdouble bpm, jint beats, jboolean enabled) {
    engine(h)->setMetronome(bpm, beats, enabled == JNI_TRUE);
}

// ---- Looping (sound-on-sound) ----
JNIEXPORT void JNICALL
Java_com_looping_app_audio_NativeAudioEngine_nativeSetLoopEnabled(JNIEnv*, jobject, jlong h, jboolean e) {
    engine(h)->setLoopEnabled(e == JNI_TRUE);
}

JNIEXPORT void JNICALL
Java_com_looping_app_audio_NativeAudioEngine_nativeSetLoopLength(JNIEnv*, jobject, jlong h, jlong frames) {
    engine(h)->setLoopLengthFrames(frames);
}

JNIEXPORT jlong JNICALL
Java_com_looping_app_audio_NativeAudioEngine_nativeGetLoopLength(JNIEnv*, jobject, jlong h) {
    return engine(h)->loopLengthFrames();
}

JNIEXPORT jboolean JNICALL
Java_com_looping_app_audio_NativeAudioEngine_nativeIsLoopEnabled(JNIEnv*, jobject, jlong h) {
    return engine(h)->loopEnabled() ? JNI_TRUE : JNI_FALSE;
}

// ---- Latency ----
JNIEXPORT void JNICALL
Java_com_looping_app_audio_NativeAudioEngine_nativeSetManualLatency(JNIEnv*, jobject, jlong h, jint frames) {
    engine(h)->setManualLatencyFrames(frames);
}

JNIEXPORT jint JNICALL
Java_com_looping_app_audio_NativeAudioEngine_nativeGetLatencyFrames(JNIEnv*, jobject, jlong h) {
    return engine(h)->latencyFrames();
}

JNIEXPORT jint JNICALL
Java_com_looping_app_audio_NativeAudioEngine_nativeEstimateLatency(JNIEnv*, jobject, jlong h) {
    return engine(h)->estimateRoundTripFrames();
}

JNIEXPORT void JNICALL
Java_com_looping_app_audio_NativeAudioEngine_nativeStartCalibration(JNIEnv*, jobject, jlong h) {
    engine(h)->startLatencyCalibration();
}

JNIEXPORT jint JNICALL
Java_com_looping_app_audio_NativeAudioEngine_nativePollCalibration(JNIEnv*, jobject, jlong h) {
    return engine(h)->pollCalibrationResult();
}

JNIEXPORT jint JNICALL
Java_com_looping_app_audio_NativeAudioEngine_nativeSampleRate(JNIEnv*, jobject, jlong h) {
    return engine(h)->sampleRate();
}

// ---- Waveform + export ----
JNIEXPORT jint JNICALL
Java_com_looping_app_audio_NativeAudioEngine_nativeGetWaveform(JNIEnv* env, jobject, jlong h,
                                                               jint id, jfloatArray out) {
    const jsize cap = env->GetArrayLength(out);
    jfloat* buf = env->GetFloatArrayElements(out, nullptr);
    const jint n = engine(h)->getTrackWaveform(id, buf, cap);
    env->ReleaseFloatArrayElements(out, buf, 0);
    return n;
}

JNIEXPORT jlong JNICALL
Java_com_looping_app_audio_NativeAudioEngine_nativeTrackLength(JNIEnv*, jobject, jlong h, jint id) {
    return engine(h)->trackLengthFrames(id);
}

JNIEXPORT jlong JNICALL
Java_com_looping_app_audio_NativeAudioEngine_nativeTrackStart(JNIEnv*, jobject, jlong h, jint id) {
    return engine(h)->trackStartFrame(id);
}

JNIEXPORT jboolean JNICALL
Java_com_looping_app_audio_NativeAudioEngine_nativeExportStem(JNIEnv* env, jobject, jlong h,
                                                              jint id, jstring path) {
    const char* p = env->GetStringUTFChars(path, nullptr);
    const bool ok = engine(h)->exportStem(id, std::string(p));
    env->ReleaseStringUTFChars(path, p);
    return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_looping_app_audio_NativeAudioEngine_nativeExportMaster(JNIEnv* env, jobject, jlong h, jstring path) {
    const char* p = env->GetStringUTFChars(path, nullptr);
    const bool ok = engine(h)->exportMaster(std::string(p));
    env->ReleaseStringUTFChars(path, p);
    return ok ? JNI_TRUE : JNI_FALSE;
}

} // extern "C"
