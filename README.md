# Pitch Shifter

An audio plugin (VST3 / AU / LV2 / Standalone) that shifts the pitch of anything (vocals, instruments, drums, full mixes) without changing its length. Every control can be automated, so you can draw **pitch glides**, risers, dives and wobbles right in your DAW.

![Pitch Shifter](docs/screenshot.png)

It's inspired by the workflow of Waves SoundShifter and FL Studio's sample pitch knob: semitones and cents, an interval picker, a frequency calculator (source → destination Hz) and a ratio fader.

## Features

| Control | What it does |
|---|---|
| **Pitch knob / Semitones** | ±24 semitones. It's continuous rather than stepped, so automation curves give smooth glides. Double-click to reset. |
| **Cents** | ±100 cents fine tuning. |
| **Snap to semitones** | Rounds the semitone value to whole steps. Automation then moves in stair steps instead of a slide. |
| **Interval** | Pick a musical interval (e.g. *- Octave*, *+ Perfect 5th*). |
| **Source / Destination (Hz)** | Enter the pitch of your sound as Source, type the frequency you want as Destination, and the shift is worked out for you (e.g. 440 → 220 = −12 st). |
| **Ratio** | Fader showing the playback ratio (0.25× to 4×). It stays in sync with the other pitch controls. |
| **Glide** | Built-in portamento (0–4 s). Any pitch change, including stepped automation, slides to its new value over this time. |
| **Mode** | **Spectral HQ** gives the best quality (120 ms latency). **Spectral Fast** uses less CPU. **Granular** has the lowest latency (25 ms) and handles very fast glides smoothly. |
| **Preserve formants / Formant** | Keeps vocals sounding natural (no chipmunk effect), with optional formant shifting. Works in the Spectral modes. |
| **Mix / Output** | Dry/wet blend (the dry signal is delay-compensated, so there's no phasing) and output level. |

The pitch graph shows the last 6 seconds of applied pitch, so you can watch your automation.

Latency is reported to the host, and the pitch automation is delayed internally to match. After the DAW's delay compensation, glides land exactly where you drew them on the timeline.

## Making a pitch glide

1. Put **Pitch Shifter** on the track (vocal, synth, 808, etc.).
2. Automate the **Semitones** parameter:
   - **FL Studio:** right-click the Pitch knob → *Create automation clip*, or move it while recording.
   - **Ableton Live:** click *Configure* on the device, move the Pitch knob, then draw in the automation lane.
   - **Logic / Cubase / Studio One / Reaper:** show the track's automation lane and choose *Semitones*.
3. Draw a ramp, for example 0 → −12 over a bar, for a classic dive. Curved ramps work too.
4. For stepped automation (e.g. jumping between notes), raise **Glide** so each jump slides instead of snapping.

Tip: for very fast or extreme glides (riser FX, tape-stop dives), try **Granular** mode.

## Installing

Pre-built plugins for Windows, macOS and Linux come from the GitHub Actions workflow (*Actions* tab → latest run → *Artifacts*). Copy the plugin to your system's plugin folder:

| OS | VST3 | Other |
|---|---|---|
| Windows | `C:\Program Files\Common Files\VST3\` | |
| macOS | `~/Library/Audio/Plug-Ins/VST3/` | AU: `~/Library/Audio/Plug-Ins/Components/` |
| Linux | `~/.vst3/` | LV2: `~/.lv2/` |

Then rescan plugins in your DAW. On macOS the builds aren't signed, so you may need to run `xattr -cr` on the plugin after copying it.

## Building from source

Requirements: CMake 3.24+ and a C++17 compiler (Visual Studio 2022, Xcode, or GCC/Clang). JUCE and Signalsmith Linear are downloaded automatically.

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
```

```bash
cmake --build build --config Release
```

```bash
ctest --test-dir build -C Release --output-on-failure
```

The plugins end up in `build/PitchShifter_artefacts/Release/`.

On Linux, install the JUCE dependencies first:

```bash
sudo apt-get install libasound2-dev libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxcomposite-dev libxext-dev libfreetype-dev libfontconfig1-dev libgl1-mesa-dev
```

## How it works

- `Source/DSP/SpectralShifter.h` is a phase-vocoder pitch shifter built on [Signalsmith Stretch](https://github.com/Signalsmith-Audio/signalsmith-stretch) (MIT). The library is vendored in `ThirdParty/` with a small patch (marked `[Pitch Shifter patch]`). The patch fixes pitch errors of up to ~30 cents on low notes and large downward shifts. With it, shifted tones land within 0.1 cent.
- `Source/DSP/GranularShifter.h` is a two-head delay-line ("tape splice") shifter. Its ratio can change every sample, which suits fast glides. At 0 semitones it becomes a clean delay.
- `Tests/DspTests.cpp` holds offline tests. They check each engine hits the right frequency for a range of shifts and glides, and that the glide midpoint lands on time.

## License

The plugin code is yours to license as you wish. Third-party code: JUCE (AGPLv3 / commercial; see [juce.com](https://juce.com/get-juce/)), Signalsmith Stretch and Linear (MIT). If you distribute builds, you must comply with JUCE's license.
