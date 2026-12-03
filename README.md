# Pitch Shifter

An audio plugin (VST3 / AU / LV2 / Standalone) that shifts the pitch of anything (vocals, instruments, drums, full mixes) without changing its length. Every control can be automated, so you can draw **pitch glides**, risers, dives and wobbles right in your DAW.

![Pitch Shifter](docs/screenshot.png)

It's inspired by the workflow of Waves SoundShifter and FL Studio's sample pitch knob: semitones and cents, an interval picker, a frequency calculator (source → destination Hz) and a ratio fader.

## The interface

The UI is a compact cross-bar menu in the style of a handheld game console's home screen. Categories run along a horizontal bar. The options of the selected category run down from it, and earlier options slide up over the bar. The window is 16:9: drag the corner to resize it (480×270 up to 1280×720), and the size is remembered.

- **Move around:** click a category or option, or use the arrow keys.
- **Change a value:** drag left/right or up/down on the selected option, or scroll the mouse wheel. Hold **Shift** for fine control. You can also press **+** / **−**.
- **Type a value or pick from a list:** click the selected option again, or press **Enter**. Lists (Mode, Interval, and the right-click options) open in a side panel that slides in from the right. Use **▲ ▼**, the wheel or a click to choose, **Enter** to confirm, and **Esc** / **◀** or a click outside the panel to go back. The dot marks the current setting.
- **Reset to default:** **Alt-click**, right-click → *Reset to Default*, or **Backspace**.

The bright line in the background waves is a live trace of the last 5 seconds of pitch, so you can watch your glides. The clock sits top-right, next to a battery-style output level meter.

| Category | Options |
|---|---|
| **Pitch** | **Semitones** (±24, continuous, so automation curves give smooth glides) · **Cents** (±100) · **Interval** (e.g. *- Octave*, *+ Perfect 5th*) · **Snap to Semitones** (automation moves in stair steps) |
| **Tuning** | **Source** Hz (the pitch of your sound) · **Destination** Hz (type the frequency you want and the shift is worked out, e.g. 440 → 220 = −12 st) · **Ratio** (0.5× = octave down) |
| **Glide** | **Glide Time** (0–4 s portamento: any pitch change slides to its new value) · **Pitch Now** |
| **Voice** | **Preserve Formants** (natural vocals, no chipmunk effect) · **Formant Shift** (Spectral modes only) |
| **Engine** | **Mode**: *Spectral HQ* is the best quality (120 ms latency). *Spectral Fast* uses less CPU. *Granular* has the lowest latency (25 ms) and handles very fast glides smoothly. Also shows **Latency** and **Version**. |
| **Output** | **Mix** (the dry signal is delay-compensated, so there's no phasing) · **Output Level** |
| **Theme** | Background colour: *Monthly* (changes every month) or one of 12 fixed colours |

Latency is reported to the host, and the pitch automation is delayed internally to match. After the DAW's delay compensation, glides land exactly where you drew them on the timeline.

## Making a pitch glide

1. Put **Pitch Shifter** on the track (vocal, synth, 808, etc.).
2. Automate the **Semitones** parameter:
   - **FL Studio:** use *Tools → Last tweaked → Create automation clip* after changing Semitones, or move it while recording. You can also find *Semitones* in the plugin's parameter list.
   - **Ableton Live:** click *Configure* on the device, change Semitones in the plugin, then draw in the automation lane.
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
