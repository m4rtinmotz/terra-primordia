#pragma once
// Procedural audio: every sound is synthesized in code (filtered noise, oscillators,
// FM, envelopes) inside the miniaudio callback. No asset files.
//
// Threading: init/shutdown/update/event/setMasterVolume are called from the main
// thread. Parameters reach the audio thread through a lock-free triple buffer and
// atomic event counters; the audio callback never allocates nor locks.
#include "biome.h"

struct AudioState {
  float biome[BI_COUNT];  // biome weights at the listener (sum ~1)
  float night;            // 0 day .. 1 night
  float underwater;       // 0..1, 1 = head under water
  float waterNear;        // 0..1 closeness of shore / water surface
  float surf;             // 0..1 closeness of a sea beach (breaking waves, seabirds)
  float wind;             // 0..1
  float storm;            // 0..1 blizzard around the listener (mountains): a gale that never lulls
  float rain;             // 0..1 rain falling around the listener
  float altitude;         // m: elevation of the ground under the listener above the sea (exposure of summits)
  float aboveGround;      // m: listener height above that ground (flight: ground life fades away)
  float speed;            // horizontal m/s
  bool onGround, swimming, running;
  float depth;            // m below surface when underwater
};

enum AudioEvent {
  AE_JUMP, AE_LAND, AE_SPLASH, AE_DIVE, AE_SURFACE,
  AE_MENU_MOVE, AE_MENU_SELECT, AE_ANIMAL_FLEE,
  AE_COUNT
};

namespace audio {
// Opens the default playback device (f32 stereo 48 kHz). Returns false if no
// device is available: the game must then simply continue silently (all other
// functions stay safe to call).
bool init();
void shutdown();
void setMasterVolume(float v01);  // 0..1, smoothed on the audio thread (~60 ms)
// Main thread, once per frame: publish the listener state (lock-free).
void update(const AudioState& s, float dt);
// One-shot sound. Thread-safe (atomic counter), may be called any time.
void event(AudioEvent e);
// Tests: run the same synthesis without a device into interleaved stereo floats
// (frames * 2 values, 48 kHz). Uses a private offline synth that persists between
// calls (so consecutive calls form one continuous stream) and also receives the
// events posted with audio::event(). The first call after resetOffline() snaps all
// smoothed parameters to `s` (no fade-in). Master volume applies.
void renderOffline(float* stereoOut, int frames, const AudioState& s);
void resetOffline(unsigned seed = 1);
constexpr int SAMPLE_RATE = 48000;
}  // namespace audio
