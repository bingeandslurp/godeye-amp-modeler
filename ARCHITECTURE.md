# GodEye Amp Modeler — Architecture Specification (rev 4)

| | |
|---|---|
| Project | GodEye Amp Modeler |
| Manufacturer | GodEye Audio, JUCE manufacturer code `Gdey` (first character uppercase, rest lowercase: GarageBand 10.3 / AU rule) |
| Plugin code | `Geam` (exactly one uppercase letter: JUCE rule for AU) |
| Bundle ID | `com.godeyeaudio.godeye` |
| License | AGPLv3 (JUCE AGPLv3 + MIT NeuralAmpModelerCore + MPL-2.0 Eigen + MIT/CC0 bundled captures and IRs) |
| Primary target (Phases 1-10) | macOS: Standalone `.app`, Audio Unit `.component`, VST3 `.vst3` |
| Secondary target (Phase 11) | Windows: Standalone `.exe`, VST3 |

## 0. Product Goal and First-Playable Milestone

GodEye is a guitar amp-and-effects modeler. **The Standalone app is a first-class target, not an afterthought:** plug a guitar into a Focusrite Scarlett 2i2, open GodEye.app, choose the 2i2 as the audio device, and play through monitors or headphones at 64-sample buffers. The same code also builds as AU and VST3 for use in Reaper and other DAWs.

**Milestone M1 (end of Phase 3): first playable.** Standalone app, guitar in, gate, drive, built-in tube amp, EQ, cab, limiter out, at 64 samples, using the generic parameter editor. No external files needed. Everything after M1 improves tone, adds effects, presets, MIDI and the custom UI.

## 1. Real-Time Audio Safety and Latency

**Zero allocations and zero locks on the audio thread.** `processBlock()` never calls `new`, `delete`, `malloc`, `free`, `std::vector::push_back`, `juce::String` operations, mutexes (`std::mutex`, `juce::CriticalSection`), or does file or UI I/O. Verified in tests by a global `operator new` counter armed during `processBlock()` and by Clang 20+ RealtimeSanitizer (`-fsanitize=realtime`, with Homebrew LLVM on CI because Apple Clang may not ship it).

**Latency target:** 64 to 128 samples at 48 kHz, with exact latency reported to the host.

- **Limiter:** `OutputBlock` uses a zero-lookahead soft-knee limiter (no lookahead buffer, no added latency).
- **Oversampling:** `DriveBlock` and the fallback tube amp use `juce::dsp::Oversampling` with `filterHalfBandPolyphaseIIR` (2x or 4x). These low-latency IIR filters are not linear phase; JUCE reports a small fractional latency, which is summed and rounded up.
- **Convolution:** `CabBlock` constructs `juce::dsp::Convolution` with `Convolution::NonUniform { 128 }` (zero added latency), benchmarked at 64 samples at 48 kHz.
- **Reported latency:** `PluginProcessor` sums the latency of the active oversamplers, the polyphase resampler (0 at native 48 kHz) and `Convolution::getLatency()`, and calls `setLatencySamples()` in `prepareToPlay()` and whenever configuration changes.

**Mandatory audio-safety guards**

- `juce::ScopedNoDenormals` at the top of every `processBlock()`.
- Input DC blocker (1st-order high-pass, about 15 Hz) after input gain, plus DC blocking after every asymmetric clipping stage.
- NaN/Inf guard after the NAM, Drive and fallback amp stages: `std::isfinite` check, zero non-finite samples, clamp to [-16, +16], reset unstable state.
- 15 ms raised-cosine fade-in after `prepareToPlay()` and `reset()`.

## 2. Fixed Signal Chain and Gain Hierarchy

### 2.1 Fixed 11-block chain

The order is fixed and deterministic. There is no drag-and-drop reordering in v1, which removes routing glitches, stateful-block crossfades and second NAM instances.

```text
[IN +Gate] -> [WAH] -> [COMP] -> [DRIVE] -> [AMP] -> [EQ] -> [CAB] -> [CHORUS] -> [DELAY] -> [REVERB] -> [OUT]
    mono        mono     mono      mono       mono     mono    mono->st    stereo      stereo      stereo     stereo
```

- **IN (+Gate):** selects Focusrite Ch 1, Ch 2 or 1+2 (summed) and outputs one clean mono guitar signal. The noise gate lives in this block and has its own parameters, shown on the IN panel.
- **WAH, COMP, DRIVE, AMP, EQ:** single-channel mono (saves about half the CPU of NAM inference, oversampling and the biquads).
- **CAB:** mono in, widens to stereo through the stereo IR or early-room ambience. CHORUS, DELAY, REVERB and OUT run true stereo.

### 2.2 Gain hierarchy (no overlapping gains)

| Stage | Control location | Range | Role |
|---|---|---|---|
| 1. In Trim | IN panel | -24 to +24 dB | Calibrates guitar and interface level before the gate and the chain |
| 2. Amp Input Trim | AMP panel slider | -12 to +12 dB | Drives the NAM or tube amp input stage; combined with `.nam` metadata calibration |
| 3. Amp Master | AMP panel knob 8 and amp head faceplate | 0.0 to 10.0 | **Power-amp stage drive.** With the tube amp it scales power-stage saturation and sag. With a NAM capture it scales a post-NAM power-stage soft saturation (2x oversampled `tanh`) and the Sag depth. At 0 the stage is transparent, so the control is never dead |
| 4. Amp Output Level | AMP panel slider | -24 to +12 dB | Clean makeup gain after the amp, to level-match captures before EQ and Cab |
| 5. Out / Master | OUT panel level and footer MASTER slider (one linked parameter) | -60 to +12 dB | Global output level into the zero-lookahead soft limiter (-0.5 dBFS ceiling) |

**Interface calibration.** The Scarlett's hardware gain knob changes the level reaching the plugin, so the level cannot be calibrated to dBFS from the interface model alone. NAM metadata calibration (section 4.1) is applied relative to a user-adjustable setting ("Interface full-scale, dBu", stored in user settings), and the IN panel shows a clip indicator.

## 3. Repository Layout

```text
GodEye Audio/
├── ARCHITECTURE.md
├── LICENSE                                  # AGPLv3
├── LICENSES/                                # NAM Core (MIT), Eigen (MPL-2.0), bundled .nam and .wav licenses
├── CMakeLists.txt                           # JUCE 8 + NAM Core; AU/VST3/Standalone + entitlements
├── .github/workflows/macos-ci.yml           # build, unit tests, auval, pluginval, codesign/notarize
├── assets/
│   ├── captures/                            # bundled MIT/CC0 .nam (BinaryData)
│   ├── irs/                                 # bundled CC0 .wav IRs (BinaryData)
│   └── presets/                             # factory .godeye presets
├── source/
│   ├── PluginProcessor.h/.cpp               # APVTS, fixed chain, latency reporting, state versioning
│   ├── PluginEditor.h/.cpp                  # GenericAudioProcessorEditor (Phase 1) -> custom UI (Phase 9)
│   ├── dsp/
│   │   ├── InputBlock.h/.cpp                # Ch1/Ch2/sum select, In Trim, DC blocker, noise gate, meters
│   │   ├── WahBlock.h/.cpp                  # Pedal or auto bandpass sweep (resonant SVF)
│   │   ├── CompBlock.h/.cpp                 # Optical-style compressor
│   │   ├── OverdriveBlock.h/.cpp            # Tube-Screamer style, 2x/4x oversampling, DC blocker, NaN guard
│   │   ├── AmpBlock.h/.cpp                  # NAM wrapper + tone shaping + fallback tube DSP (2x/4x OS)
│   │   ├── EqBlock.h/.cpp                   # 5-band mono parametric EQ + low/high cut (post-amp, pre-cab)
│   │   ├── PolyphaseResampler.h/.cpp        # pre-allocated polyphase FIR (host SR != model SR)
│   │   ├── CabBlock.h/.cpp                  # juce::dsp::Convolution (NonUniform{128}) + cuts + room/mix/level
│   │   ├── ChorusBlock.h/.cpp               # stereo BBD-style chorus
│   │   ├── DelayBlock.h/.cpp                # stereo/ping-pong delay, BPM sync, feedback filter, ducking
│   │   ├── ReverbBlock.h/.cpp               # plate/hall/room with early reflections and damping
│   │   ├── OutputBlock.h/.cpp               # linked master gain + zero-lookahead soft limiter + meters
│   │   └── TunerEngine.h/.cpp               # SPSC ring buffer + background YIN
│   ├── midi/
│   │   ├── MidiMapper.h/.cpp                # CC/PC parsing in processBlock, lock-free action queue
│   │   └── MidiLearn.h/.cpp                 # learn mode + mapping persistence (user settings)
│   ├── state/
│   │   ├── Parameters.h/.cpp                # versioned IDs (Appendix A), ranges, defaults, state schema v1
│   │   ├── AssetStorage.h/.cpp              # imports to ~/Library/Application Support/GodEye/, SHA-256 index
│   │   ├── AssetLoader.h/.cpp               # background .nam loader (size cap, try/catch, Reset, prewarm)
│   │   └── PresetManager.h/.cpp             # relative-path+hash presets, Scenes A-D, A/B, .godeyepack
│   └── ui/                                  # Phase 9: 1280x800 GodEyeLookAndFeel + module panels
│       └── panels/                          # InPanel(+Gate), Wah, Comp, Drive, Amp, Eq, Cab, Chorus, Delay, Reverb, Out
└── tests/
    ├── DspTests.cpp                         # gate, oversampling, DC blocker, NaN guard, latency math, EQ response
    └── RealtimeAllocTests.cpp               # operator-new counter + RealtimeSanitizer checks
```

## 4. Threading and Asset Loading

```text
+---------------------------+     APVTS / Smoothers       +----------------------------------+
|       Message / UI        | --------------------------> |           Audio Thread           |
| - Presets, Scenes A-D     |  (10-20 ms SmoothedValue)   | - ScopedNoDenormals              |
| - Generic / custom UI     |                             | - Startup fade-in (15 ms)        |
| - Relative asset paths    |     atomic meter / tuner    | - Fixed 11-block DSP chain       |
| - MIDI action handler     | <-------------------------- | - MIDI parsing -> action FIFO    |
|                           |     lock-free action FIFO   | - Push samples -> Tuner FIFO     |
+---------------------------+                             +----------------------------------+
         |                                                       ^                    |
         | Import copies to                                      | atomic ptr swap    | retire queue
         | ~/Library/Application Support/GodEye/                 |                    v (freed off-thread)
         v                                                +------+--------------------+------+
+---------------------------+                             |        AssetLoaderThread         |
|   TunerBackgroundThread   |                             | - .nam size cap + try/catch      |
| - Reads SPSC ring buffer  |                             | - Reset(SR, maxBlock) + prewarm  |
| - Runs YIN off audio thd  |                             | - SHA-256 hashing + index        |
+---------------------------+                             +----------------------------------+
```

### 4.1 NAM Core integration rules

- **Corruption protection:** enforce a 16 MB file-size cap before reading `.nam` JSON. Parse and construct `nam::DSP` inside `try/catch (...)` on `AssetLoaderThread`. An invalid file leaves the current model running and posts a UI warning.
- **Lifecycle:** call `model->Reset(modelSampleRate, kMaxNamChunkSize)` and run a silent prewarm pass on the loader thread before publishing the instance to the audio thread.
- **Chunking:** `processBlock()` loops over the buffer in chunks of at most `kMaxNamChunkSize` samples, counted at the model's sample rate after resampling.
- **Level calibration:** use `input_level_dbu`, `output_level_dbu` and loudness metadata when present, relative to the user's "Interface full-scale, dBu" setting (section 2.2), so community captures sit at similar levels.
- **Resampling:** prefer 48 kHz native (zero resampling CPU and latency). When the host rate differs from the model's expected rate, run the pre-allocated polyphase FIR resampler around NAM and report its delay.
- **Retire queue:** swapped-out `nam::DSP` instances go to a lock-free retire FIFO and are freed on `AssetLoaderThread`, never on the audio thread.

### 4.2 Cabinet convolution

- Use `juce::dsp::Convolution`'s built-in asynchronous loader and swapper; there is no custom IR buffer queue.
- Construct with `Convolution::NonUniform { 128 }` and benchmark CPU at 64 samples at 48 kHz.
- A separate UI worker decodes a copy of the IR for the frequency-response curve. The audio thread touches only `juce::dsp::Convolution`.

### 4.3 Tuner

The audio thread copies post-IN mono samples into a 4096-sample `juce::AbstractFifo` ring buffer. While the tuner view is open, a background thread wakes at about 40 Hz, drains the buffer, runs YIN, and publishes atomic `detectedHz`, `cents` and `midiNote`. Optional mute-while-tuning uses a smoothed ramp (`tuner_mute`).

## 5. Parameters, State and Assets

### 5.1 Versioned IDs and state

Every APVTS parameter uses a stable, permanent ID from **Appendix A**. IDs are never renamed or repurposed after v1; later versions only append. `getStateInformation` writes the APVTS XML plus `stateVersion="1"`, scene data, A/B data and asset references, so future versions can migrate deterministically. The accent theme, interface full-scale dBu, and MIDI mappings are user settings, not preset state.

### 5.2 Linked controls and scenes

- **Gate threshold:** `gate_thresh_db` is the single parameter behind the IN-panel Threshold knob, the AMP-panel GATE knob and the GATE knob on the drawn amp head. When the gate is bypassed, the AMP-panel and amp-head GATE knobs are greyed out.
- **Output master:** `out_master_db` is the single parameter behind the OUT-panel level and the footer MASTER slider.
- **Scenes A-D:** snapshot bypass states and parameter values. Scenes never load a `.nam` or `.wav`, which avoids async swap gaps. All scene changes pass through 15 ms smoothed ramps. Scenes cover all block parameters except `in_channel`, `tempo_bpm` and `tuner_*`.
- **A/B compare:** two in-memory working states on the message thread; nothing is written to disk until Save.

### 5.3 Portable asset storage

Imported `.nam` and `.wav` files are copied to `~/Library/Application Support/GodEye/Captures/` and `.../IRs/`. Presets and DAW session state store a relative path and a SHA-256 content hash, or a `bundled:<asset_id>` token.

1. Resolve `bundled:<id>` or the relative path, and verify the hash.
2. If the path is missing, look the hash up in a **cached hash index** (built and refreshed on `AssetLoaderThread`, so loading never hashes every file in the foreground).
3. If still missing, show a non-blocking "Missing capture / IR" banner and fall back to the built-in tube amp or synthetic 4x12 IR so audio never drops out.

`.godeyepack` export is a ZIP containing the `.godeye` JSON, the referenced `.nam` and `.wav` files and a SHA-256 manifest. Importing a pack installs the assets automatically.

## 6. Standalone App

- JUCE standalone wrapper with the audio/MIDI device dialog behind a visible **Settings** button in the top bar. Last-used devices are remembered.
- **First launch:** choose the Scarlett 2i2, 48 kHz, 64-sample buffer (fall back to 128 if the interface reports xruns). The IN panel's channel selector (Ch 1 / Ch 2 / 1+2) picks the guitar input so it is never hard-panned.
- **Input must not be muted.** JUCE's standalone wrapper has a "Mute audio input" option that commonly defaults to on for desktop, which silences the guitar. GodEye must explicitly unmute input on first launch when the output device is not the built-in speakers, and show a one-line feedback warning when it is.
- **Microphone permission:** `MICROPHONE_PERMISSION_ENABLED TRUE` and the audio-input entitlement are required for notarized builds, or the interface input is silent.
- **Monitoring tip shown in the UI:** turn the 2i2's hardware *Direct Monitor* off, otherwise the dry guitar is heard alongside the processed signal.
- Standalone shows MIDI device selection for foot controllers (section 7).

## 7. MIDI Control (foot controllers)

`NEEDS_MIDI_INPUT TRUE`, `acceptsMidi() = true` from day one. In JUCE this is expected to make the AU an `aumf` (MIDI-controlled effect) instead of `aufx`. Phase 1 must verify the built `Info.plist` and run `auval` for the resulting type, and Phase 10 must test hosting in Reaper, Logic and GarageBand, because some hosts list `aumf` effects differently.

- **Parsing:** `MidiMapper` reads MIDI in `processBlock()` with no allocation.
- **Discrete actions** (scene select, bypass toggles, preset change, tuner, tap tempo) go through a lock-free action FIFO to the message thread. Program Change can load a preset, including a model swap, via the asset loader.
- **Continuous CCs** (expression pedal to `wah_pos`, volume, etc.) are written to an atomic overlay read by the DSP block, and mirrored to the APVTS parameter at about 60 Hz for the UI and host automation.
- **Default map:** CC 20-23 = Scene A-D; CC 24 = tuner; CC 25 = tap tempo; CC 11 = expression (default to `wah_pos`); CC 30-39 = bypass toggles for Wah, Comp, Drive, Amp, EQ, Cab, Chorus, Delay, Reverb and Gate; Program Change = preset.
- **MIDI Learn:** the footer button arms learn mode; moving a control then sending a message creates the mapping. Mappings live in `~/Library/Application Support/GodEye/midi_map.json` (user settings, not in presets). A MIDI channel filter and an activity LED sit in the top bar.

## 8. macOS Packaging

```cmake
juce_add_plugin(GodEye
    FORMATS AU VST3 Standalone
    PLUGIN_MANUFACTURER_CODE Gdey
    PLUGIN_CODE Geam
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "GodEye Amp Modeler requires audio input access to process guitar signals from your audio interface."
    HARDENED_RUNTIME_ENABLED TRUE)
```

Entitlements include `com.apple.security.device.audio-input`. Build a Universal binary (arm64 + x86_64). Validate with `auval` for the actual built type (expected `aumf Geam Gdey`; run `auval -a` to confirm), `pluginval` strictness 5 or higher for AU and VST3, then `codesign` and `notarytool`.

## 9. Phased Plan and Exit Criteria

CPU figures are measured on the developer's own MacBook; record the model in the CI notes.

| Phase | Scope | Exit criteria |
|---|---|---|
| 1. Scaffold, params, generic UI | CMake (Standalone/AU/VST3), JUCE 8 + NAM Core, mic entitlement, codes, **all Appendix A parameters**, `GenericAudioProcessorEditor`, macOS CI, AU type check | Universal binary builds on CI; Standalone opens; plugin loads in Reaper; all parameters automatable; built AU type confirmed and passes `auval` |
| 2. Passthrough and safety | CoreAudio + 2i2 at 64/128 samples, input unmuted, Ch 1/2/sum, `ScopedNoDenormals`, DC blocker, fade-in, soft limiter, `setLatencySamples`, meters, Settings button | Clean guitar passthrough at 64 samples, under 5% single-core CPU; `RealtimeAllocTests` shows 0 allocations |
| 3. Core tone path (**M1: first playable**) | Gate (in IN), Drive (2x/4x OS + NaN guard), **fallback tube amp** (4x OS cascaded triode, FMV tone stack, power-amp sag), EQ, Cab with synthetic 4x12 IR | You can play through the Standalone app with a usable high-gain tone, no external files; fallback amp under 12% CPU; Drive 4x oversampling suppresses aliasing in tests; EQ response tests pass |
| 4. NAM engine and tone shaping | `AssetLoaderThread`, chunking, polyphase resampler, level calibration, retire FIFO; pre/post tone shaping (Tight, Bright, Bass/Mid/Treble, Presence, Depth, Deep, Sag, Master power stage) | Valid and malformed `.nam` files load without glitches or crashes; a standard WaveNet capture at 64 samples runs under 25% single-core on Apple Silicon; no NaN/Inf under extreme gain |
| 5. Assets and IR library | Import to Application Support, SHA-256 index, bundled MIT/CC0 captures and IRs, disk `.wav` IR loading, FR curve | Zero-latency cab switching; missing-asset fallback works; `setLatencySamples` reports exact latency |
| 6. Effects and tuner | Wah, Comp, Chorus, Delay, Reverb, TunerEngine | Unit tests pass; full chain under 30% CPU at 64 samples; tuner detects E2-E6 with no audio-thread analysis |
| 7. Presets, scenes, state | `.godeye` presets, `stateVersion=1`, hash-based asset resolution, `.godeyepack`, scenes A-D (smoothed, no model swap), A/B | Session save/reload restores the exact tone; a pack imports on a clean profile; scene switching produces no clicks |
| 8. MIDI control | `MidiMapper`, default map, MIDI Learn, Standalone MIDI device selection, activity LED | A foot controller (or virtual MIDI device) switches scenes and presets and drives wah position; MIDI parsing allocates nothing |
| 9. Custom UI (1280x800) | `GodEyeLookAndFeel` (4 accent themes), top bar, 11-block chain bar, all module panels, tuner overlay, footer | 60 fps metering without audio dropouts; every control bound two-way to the APVTS |
| 10. Validation, signing, release | RealtimeSanitizer + `operator new` tests, `pluginval` >= 5, `auval`, hosting in Reaper/Logic/GarageBand, `codesign`, `notarytool` | All validators pass; notarized DMG or pkg installs and runs on a clean Mac |
| 11. Windows (deferred) | Standalone and VST3, ASIO/WASAPI | Clean MSVC build and VST3 `pluginval` pass |

## Appendix A. Parameter ID Table (v1, permanent)

`*_bypass` parameters are booleans, `false` = block active. Defaults listed are for the "Cathedral Lead" reference preset; blocks marked **bypassed** ship with `*_bypass = true`.

| Block | ID | Type / range | Default |
|---|---|---|---|
| IN | `in_channel` | choice: ch1, ch2, sum | ch1 |
| IN | `in_trim_db` | -24 to +24 dB | 0 |
| Gate | `gate_bypass` | bool | false |
| Gate | `gate_thresh_db` | -90 to -10 dB | -62 |
| Gate | `gate_attack_ms` | 0.5 to 50 | 1 |
| Gate | `gate_hold_ms` | 10 to 500 | 20 |
| Gate | `gate_release_ms` | 20 to 1000 | 80 |
| Wah | `wah_bypass` | bool | true (**bypassed**) |
| Wah | `wah_mode` | choice: pedal, auto | pedal |
| Wah | `wah_pos` | 0 to 1 | 0.5 |
| Wah | `wah_q` | 1 to 10 | 4.5 |
| Wah | `wah_level_db` | -12 to +12 dB | 0 |
| Wah | `wah_auto_rate_hz` | 0.1 to 10 | 1.2 |
| Comp | `comp_bypass` | bool | false |
| Comp | `comp_thresh_db` | -60 to 0 dB | -24 |
| Comp | `comp_ratio` | 1 to 20 | 4 |
| Comp | `comp_attack_ms` | 1 to 100 | 12 |
| Comp | `comp_release_ms` | 20 to 1000 | 180 |
| Comp | `comp_makeup_db` | 0 to 24 dB | 3 |
| Comp | `comp_mix` | 0 to 100 % | 100 |
| Comp | `comp_soft_knee` | bool | true |
| Drive | `drive_bypass` | bool | false |
| Drive | `drive_gain` | 0 to 10 | 5.5 |
| Drive | `drive_tone` | 0 to 10 | 5 |
| Drive | `drive_level` | 0 to 10 | 6 |
| Drive | `drive_lowcut_hz` | 20 to 500 | 120 |
| Drive | `drive_mid_db` | -6 to +6 dB | +3 |
| Drive | `drive_os` | choice: 2x, 4x | 4x |
| Amp | `amp_bypass` | bool | false |
| Amp | `amp_mode` | choice: nam, tube | nam (tube until a capture is loaded) |
| Amp | `amp_trim_db` | -12 to +12 dB | +1.5 |
| Amp | `amp_gain` / `amp_bass` / `amp_mid` / `amp_treble` / `amp_presence` / `amp_depth` | 0 to 10 | 6.8 / 5.5 / 4.2 / 6.2 / 5.0 / 3.8 |
| Amp | `amp_master` | 0 to 10 | 6.0 |
| Amp | `amp_output_db` | -24 to +12 dB | -4.5 |
| Amp | `amp_bright`, `amp_tight`, `amp_sag`, `amp_deep` | bool | true, true, false, false |
| Amp | `amp_os` | choice: 2x, 4x | 4x |
| EQ | `eq_bypass` | bool | true (**bypassed**) |
| EQ | `eq_lowcut_hz` / `eq_highcut_hz` | 20-500 / 2000-20000 | 80 / 9500 |
| EQ | `eq_b1_freq_hz`, `eq_b1_gain_db`, `eq_b1_q` | low shelf, 40-400 Hz, +/-15 dB, Q 0.3-2 | 80, +3, 0.7 |
| EQ | `eq_b2_freq_hz`, `eq_b2_gain_db`, `eq_b2_q` | peak, 100-1000 Hz, +/-15 dB, Q 0.3-5 | 250, -2, 1.0 |
| EQ | `eq_b3_freq_hz`, `eq_b3_gain_db`, `eq_b3_q` | peak, 300-3000 Hz, +/-15 dB, Q 0.3-5 | 800, +1, 1.0 |
| EQ | `eq_b4_freq_hz`, `eq_b4_gain_db`, `eq_b4_q` | peak, 1000-8000 Hz, +/-15 dB, Q 0.3-5 | 2500, +4, 1.0 |
| EQ | `eq_b5_freq_hz`, `eq_b5_gain_db`, `eq_b5_q` | high shelf, 3000-16000 Hz, +/-15 dB, Q 0.3-2 | 7000, -3, 0.7 |
| Cab | `cab_bypass` | bool | false |
| Cab | `cab_lowcut_hz` / `cab_highcut_hz` | 20-500 / 2000-20000 | 80 / 8200 |
| Cab | `cab_room` / `cab_mix` | 0 to 100 % | 15 / 100 |
| Cab | `cab_level_db` | -12 to +12 dB | 0 |
| Chorus | `chorus_bypass` | bool | true (**bypassed**) |
| Chorus | `chorus_rate_hz` | 0.05 to 10 | 0.8 |
| Chorus | `chorus_depth` / `chorus_mix` | 0 to 100 % | 45 / 30 |
| Chorus | `chorus_delay_ms` | 3 to 20 | 8 |
| Delay | `delay_bypass` | bool | false |
| Delay | `delay_time_ms` | 20 to 2000 | 380 |
| Delay | `delay_sync` / `delay_pingpong` | bool | false / false |
| Delay | `delay_div` | choice: 1/1, 1/2, 1/4, 1/4d, 1/4t, 1/8, 1/8d, 1/8t, 1/16 | 1/8d |
| Delay | `delay_feedback` | 0 to 95 % | 40 |
| Delay | `delay_mix` / `delay_mod` / `delay_duck` | 0 to 100 % | 18 / 20 / 30 |
| Delay | `delay_tone` | 0 to 10 | 5 |
| Reverb | `reverb_bypass` | bool | false |
| Reverb | `reverb_type` | choice: plate, hall, room | plate |
| Reverb | `reverb_decay_s` | 0.2 to 10 | 2.4 |
| Reverb | `reverb_predelay_ms` | 0 to 200 | 20 |
| Reverb | `reverb_size` / `reverb_damp` / `reverb_mix` | 0 to 100 % | 60 / 45 / 14 |
| Reverb | `reverb_tone` | 0 to 10 | 5.5 |
| OUT | `out_master_db` | -60 to +12 dB | -4.5 |
| OUT | `out_limiter` | bool | true |
| Global | `tempo_bpm` | 40 to 300 (used when the host gives none) | 120 |
| Global | `tuner_ref_hz` | 430 to 450 | 440 |
| Global | `tuner_mute` | bool | true |

Non-parameter state (saved in presets and sessions, not APVTS parameters): loaded `.nam` and `.wav` references (path + SHA-256), Scenes A-D, A/B data, `stateVersion`.
