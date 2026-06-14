# Looping — Multi-track Overdub Looper for Android

A low-latency, multi-track overdubbing/looping app built around a **Google Oboe
(C++) full-duplex audio engine** with a **Jetpack Compose** UI. Record a primary
take, then stack synchronized overdubs while the backing tracks play, with
automatic **round-trip latency compensation** so every layer lines up.

> Status: foundational scaffold. The audio engine, JNI bridge, latency
> compensation, metronome, WAV export and the core multi-track UI are
> implemented. It is structured to open and build in Android Studio.

---

## 1. Project structure

```
Looping-app/
├── settings.gradle.kts            # modules + repositories
├── build.gradle.kts               # top-level plugins
├── gradle/libs.versions.toml      # version catalog (AGP, Kotlin, Compose, Oboe)
├── app/
│   ├── build.gradle.kts           # Android + Compose + CMake/NDK + Oboe (prefab)
│   └── src/main/
│       ├── AndroidManifest.xml     # RECORD_AUDIO, USB host, Bluetooth, low-latency features
│       ├── res/xml/usb_audio_filter.xml   # UAC (class 0x01) device filter → Zoom H2n etc.
│       │
│       ├── cpp/                     # ── NATIVE AUDIO ENGINE (C++17 / Oboe) ──
│       │   ├── CMakeLists.txt
│       │   ├── AudioEngine.{h,cpp}   # full-duplex engine, mixer, transport, export
│       │   ├── Track.h               # one mono track; lock-free, segmented block storage
│       │   ├── Metronome.{h,cpp}     # sample-accurate click, phase-locked to timeline
│       │   ├── LatencyCalibrator.{h,cpp} # loopback cross-correlation latency measure
│       │   ├── WavIo.{h,cpp}         # 16-bit PCM WAV writer (stems + master)
│       │   ├── LockFreeQueue.h       # SPSC ring for UI→audio commands / retired tracks
│       │   ├── Log.h
│       │   └── native-lib.cpp        # ── JNI BRIDGE ──
│       │
│       └── java/com/looping/app/   # ── KOTLIN / COMPOSE ──
│           ├── MainActivity.kt        # permission gate + Compose host
│           ├── audio/
│           │   ├── NativeAudioEngine.kt   # Kotlin facade over JNI
│           │   └── AudioDevices.kt        # USB / internal / Bluetooth enumeration
│           ├── model/TrackUiState.kt      # immutable UI state
│           ├── viewmodel/StudioViewModel.kt  # state + polling, drives the engine
│           └── ui/
│               ├── StudioScreen.kt        # main screen
│               ├── PermissionGate.kt
│               ├── theme/Theme.kt
│               └── components/             # TransportBar, TrackRow, WaveformView,
│                                           # ControlPanels, DeviceSelector
└── README.md
```

**Separation of concerns**
- **C++ (cpp/)** — everything real-time: streams, mixing, recording, the timeline
  clock. Never blocks, never allocates, never locks on the audio thread.
- **JNI (native-lib.cpp)** — a thin, stateless handle-based bridge.
- **Kotlin/Compose** — UI, view state, permissions, device selection, file/SAF
  concerns. Talks to the engine only through non-blocking commands.

---

## 2. Audio engine (Oboe, full-duplex)

`AudioEngine.cpp` opens **one output stream** (the master clock that owns the
`onAudioReady` data callback) and **one input stream** that is *drained
non-blocking from inside that callback* (`inStream_->read(buf, n, /*timeout*/0)`).
This is Oboe's recommended **FullDuplexStream** pattern — a single audio thread,
no second callback racing the first.

Per callback the engine:
1. drains the lock-free command queue (add/remove track, transport, record);
2. reads available mic frames into a pre-sized scratch buffer;
3. **mixes** every timeline track into the stereo output (per-track gain,
   equal-power pan, mute, and solo precedence);
4. renders the **metronome** (phase-locked to the same global frame counter);
5. if recording, appends **mic-only** frames to the armed track — the output mix
   and the record buffer never cross, so Track *N* never captures Tracks *1..N-1*
   (no internal bleed);
6. advances the global playhead.

**Threading guarantees:** the audio thread owns the `Track` vector and only ever
*appends* to it (capacity reserved → element pointers never move); an atomic
`trackCount_` is published with release so UI-thread readers iterate `[0,count)`
race-free. The UI thread issues structural changes through a single-producer/
single-consumer `LockFreeQueue`; track removal *tombstones* (no erase) and memory
is reclaimed only in `stop()`, when the callback is quiesced. The callback
performs **no allocation, no free, no lock, no syscall**.

**Memory scales with what you record.** Each `Track` stores audio in fixed-size
**blocks** (`Track::kBlockFrames`, ~1.4 s) behind a pre-sized pointer spine, so a
short take costs a couple of blocks rather than a fixed multi-minute buffer. A
background **block-pool worker** keeps a watermark of pre-allocated, zeroed blocks
ready; the audio thread only *pops* a ready block and installs its pointer when
the take needs more room — allocation never happens on the audio thread. A 10 s
overdub now uses ~2 MB instead of the old ~34 MB.

**Dynamic track array:** `std::vector<std::unique_ptr<Track>>` reserved to
`kMaxTracks` (512). Each track's maximum length is set by
`kTrackCapacitySeconds` (only the cheap spine is sized to it; blocks are lazy).

---

## 3. Latency compensation (the critical part)

### The problem
When you overdub, you play along to what you *hear*. But what you hear is delayed:
the backing track must travel `app → mixer → DAC → speaker/Bluetooth`
(**output latency**), and your performance travels back
`mic → ADC → app` (**input latency**). If we stored the incoming mic frames at the
current playhead, the new take would land *late* by the full **round-trip latency**
and drift out of time.

### The fix — shift the take earlier by the measured round-trip
Let the output callback be rendering output frame index **P** (the playhead). The
mic frames we read *now* are the response to audio that physically left the
speaker roughly `outputLatency` ago and took `inputLatency` to return — i.e. they
correspond to backing-track frame:

```
B  ≈  P − (outputLatencyFrames + inputLatencyFrames)  =  P − roundTripFrames
```

So a mic frame captured at playhead **P** must be stored at the timeline position
**P − roundTripFrames**. We achieve this exactly by placing the *whole take*
earlier when recording begins:

```cpp
// AudioEngine.cpp, StartRecord handler:
int64_t startAt = playhead_;                       // P0 when record begins
track->beginRecording(startAt - latencyFrames_);   // startFrame shifted back
// then frames are appended sequentially at local index 0,1,2,…
```

Proof it lines up: the *k*-th captured frame is appended at local index *k*, i.e.
global frame `(startAt − latency) + k`. That same frame was read at playhead
`≈ startAt + k`, and therefore corresponds to backing frame
`(startAt + k) − roundTrip`. With `latency == roundTrip`, the two are equal — the
overdub sits exactly where the performer intended. ✔

Converting between units:

```
frames = ms / 1000 × sampleRate          ms = frames × 1000 / sampleRate
```

### Getting `roundTripFrames` — two paths, both provided
1. **Analytic (automatic default).** On `start()` the engine seeds
   `latencyFrames_` from Oboe's reported stream latencies
   (`AudioStream::calculateLatencyMillis()`, falling back to
   `(bufferSize + burst)/sampleRate`). See `estimateRoundTripFrames()`. Good for
   wired paths; it cannot see acoustic/Bluetooth air delay.
2. **Empirical loopback (auto-calibrate button).** `LatencyCalibrator` emits an
   8 ms tone-burst probe into the output and records the input, then runs a
   **normalised cross-correlation**; the lag of the correlation peak *is* the
   round-trip in frames, capturing the *entire* real path including speaker →
   air → mic and Bluetooth. Hold the phone mic near the speaker (or use a
   loopback cable / the H2n monitor) and tap *Auto-calibrate*.
3. **Manual override.** A 0–400 ms slider for fine-tuning (covers wired through
   high-latency Bluetooth A2DP).

---

## 4. JNI bridge

`native-lib.cpp` exposes the engine to Kotlin with a stateless, handle-based API
(`nativeCreate()` returns the `AudioEngine*` as a `jlong`; every other call takes
that handle). `NativeAudioEngine.kt` is the Kotlin facade. The UI triggers
**Record / Play / Stop** like this:

```kotlin
// Record (creates a fresh track, plays the others, captures mic-only):
val newTrackId = engine.startRecording()
// Play / pause / stop the timeline:
engine.play(); engine.pause(); engine.stopTransport()
```

All of these enqueue lock-free commands consumed by the audio thread — the UI
never blocks on audio.

---

## 5. Features implemented

- **Multi-track timeline UI** — add/record unlimited tracks (memory permitting),
  each with **mute / solo / volume / equal-power pan** and a **live waveform**
  drawn from a native peak envelope (no PCM copied across JNI for drawing).
- **Overdub mode** — recording Track *N* plays Tracks *1..N-1* while capturing
  mic-only input.
- **Sound-on-sound looping** — a fixed loop window (set from bars × BPM, or
  auto-defined by the first take); the playhead wraps and every track repeats
  each cycle. Overdubs punched in during looping are written *wrapped* into a
  loop-resident track, latency-compensated, so they layer in time.
- **Bluetooth mic capture (SCO)** — selecting a Bluetooth input brings up the
  SCO link (mono; Oboe resamples) and routes capture to it; A2DP stays the
  output/monitor path.
- **Background-safe recording** — a `microphone`-typed foreground service with an
  ongoing notification keeps the mic alive (and the process from being killed)
  while the app is backgrounded during a take; its "Stop" action ends the take.
- **Metronome / click** — customizable BPM and beats-per-bar, sample-accurate.
- **Latency compensation** — analytic + loopback calibration + manual offset.
- **USB & Bluetooth routing** — `AudioDevices` enumerates endpoints; the manifest
  auto-launches on UAC USB attach; input/output device IDs are passed to Oboe.
- **Export** — each track to an uncompressed `.wav` **stem** (timeline-aligned),
  plus a mixed-down **master.wav** that respects mute/solo/volume/pan.

## 6. Build & run

1. Open the project in **Android Studio** (Koala+). It will install the matching
   **NDK** and **CMake** on first sync.
2. Connect a device (USB-audio + low latency needs real hardware; emulators are
   poor for pro audio).
3. Run. Grant the microphone permission. Optionally plug in the Zoom H2n (it is
   auto-selected for input) and pair Bluetooth/wired headphones for monitoring.

Requirements: `minSdk 26`, `targetSdk 34`, Oboe `1.9.0` (prefab), Kotlin `2.0.x`,
Compose BOM `2024.09`.

## 7. How looping & Bluetooth capture work

**Sound-on-sound (`AudioEngine.cpp`).** A loop is a window `[0, L)`; the playhead
wraps (`next %= L`) and the mixer indexes every track modulo `L`, so each take —
even one shorter than the loop — sounds in its slice every cycle. A loop-resident
overdub uses `Track::beginLoopRecording(0, L)` (buffer pre-zeroed, so un-punched
regions are silent) and mic frames are written **wrapped** at
`((playhead − latency) % L)` so layering stays in time. `L` comes from
bars × beats × `framesPerBeat`, or is auto-set from the first take's length.

**Bluetooth SCO (`BluetoothSco.kt`).** A2DP is output-only, so a BT mic needs the
SCO link. On Android 12+ we call `setCommunicationDevice(SCO)` (synchronous); on
8–11 we `startBluetoothSco()` and wait for `SCO_AUDIO_STATE_CONNECTED`. Once up,
the SCO input device id is handed to Oboe and the engine restarts on it.

## 8. Suggested next steps

- **Per-track non-destructive trim/move** on the timeline (drag `startFrame`).
- **Per-loop overdub layering** (sum into one loop buffer instead of one track
  per pass) as an alternative to the current track-per-pass model.
- **24-bit / float WAV** export and **SAF**-based "export to folder".
```
