# Audio review (E10)
Scope: `engine/audio/*`, `platform/ios/App/AppleAudioBackend.mm`, `docs/AUDIO.md`. Method: reading all sources + running `audio_tests` (g++ 13, Debug, ASan+UBSan; all pass, including the new limiter test). I cannot hear audio: everything below is from code reading or numeric tests, labelled accordingly.

## Real defects / limits (by reading unless stated)
1. **Output is hard-clipped by default.** `AudioMixer::render` clamps to +-1 (counted in `stats.clipped`); many loud voices give harsh distortion. FIXED (opt-in): see "Improvement".
2. **Voice stealing favours killing a just-started voice.** The steal score uses `max(curL,curR)`, which is 0 for a voice that has not been rendered yet (`fresh`), so among equal priority a sound started one call earlier is the first victim. (Not exercised by the existing tests.) Not fixed.
3. **Stolen / stopped voices are cut abruptly** (`erase` with no fade-out): an audible click is expected whenever a non-silent voice is stolen, stopped or `stopAll()`ed. Only gain changes are ramped (per block); `pitch` changes apply instantly.
4. **Resampling is linear interpolation with no low-pass.** Pitch > 1 or clips at higher rates than the mixer alias; quality is "SFX grade". No sinc / polyphase path. (Not measured numerically.)
5. **Stereo clips lose width as 3D sources** (mixed to mono before panning); no Doppler, occlusion, reverb, HRTF (documented in the header).
6. **Real-time safety.** `render()` takes the shared mutex (a control call blocks the audio thread for its duration; priority inversion is possible on iOS) and `voices_.erase` shifts a vector under the lock. Stats use `steady_clock` per block (cheap but a syscall-free vDSO call on most targets). Control calls wait at most one block, per the header.
7. **`AppleAudioBackend`: allocation on the audio thread** (`scratch->resize` in the render block grows on first larger request) and the callback captures `&cb_` by pointer; `stop()` does not wait for an in-flight block. Never compiled (UNVERIFIED, no macOS).
8. **Latency design is implicit.** `IAudioBackend` has no way to request a buffer size or report output latency / actual block size; iOS session `preferredIOBufferDuration` is never set, so latency is whatever the OS picks (typically 5-23 ms); there is no way for gameplay to compensate or measure.
9. **No device events.** No route change, interruption (phone call), or sample-rate-change notification in the interface; a rate different from the requested one is not reported (`sampleRate()` just echoes the request).
10. **No streaming.** `AudioSystem::clip()` reads the whole file and decodes to float (4 bytes/sample; the 10-minute cap = ~110 MB mono / ~220 MB stereo per clip). Music cannot be streamed; clip cache has no eviction. Only WAV is decoded (no mp3/aac/ogg).
11. **Backends:** only `NullAudioBackend` and the uncompiled Apple one. No Android (AAudio/Oboe), no desktop (WASAPI/CoreAudio/ALSA/PulseAudio or SDL). P02 owns desktop.
12. `AudioSystem::update(float)` ignores `dt`; `setMasterVolume` allows up to 4x (before the clip stage), which makes (1) worse.
13. `stats.peak` is measured before the final clamp, so after clipping it still reports >1 (useful, but note the meaning). `stats.lastBlockMs` is per block, no worst-case / xrun counters.

## Measured
`audio_tests` output: "AUDIO TESTS PASSED". Timing line "32 spatial voices, 512-frame block: 0.930 ms" was taken under ASan/UBSan in a shared CI-like sandbox: it is NOT comparable with the 0.161 ms in `docs/AUDIO.md` (Debug, no sanitizers).

## Improvement implemented: deterministic limiter (`engine/audio/Limiter.h`, `AudioMixer::setLimiter`)
Stereo-linked, zero-lookahead peak limiter, instant attack, one-pole release (default 80 ms), non-finite samples zeroed. Default OFF (existing behaviour and `audio_tests` expectations unchanged); when ON it replaces clipping, the hard clamp remains as the last safety net. `MixerStats::limited` counts frames where gain < 1.
Verified numerically (`tests/audio_tests.cpp`, `testLimiter`): below-ceiling signal is bit-identical with gain exactly 1; 48000 frames of random +-4 input including NaN / inf / -1e30 stay finite and <= ceiling; release reaches 63% of the way back in 3800-5800 frames for a 100 ms release at 48 kHz; output is identical for different block splits (determinism); mixer integration: two clipped voices give peak <= 0.9 with `clipped==0`, and with the limiter off `clipped>0` as before.
Honest trade-off: instant attack gives gain steps on hard transients (some distortion, not a transparent look-ahead limiter). Whether it sounds acceptable is unverified (no ears).
Files touched: `engine/audio/Limiter.h` (new), `engine/audio/AudioMixer.h`, `engine/audio/AudioMixer.cpp`, `tests/audio_tests.cpp` (appended `testLimiter`; shared test file, only that function and one call in `main`).

## Suggested next steps (not done)
Fix 2 (score fresh voices by priority/age), 3 (short fade-out on steal/stop), streaming WAV (`IAudioStream` with a ring buffer filled off-thread), latency/route-event methods on `IAudioBackend`, lock-free command queue instead of the mutex, a better resampler for pitch > 1.
