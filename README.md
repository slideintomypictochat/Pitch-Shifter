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
| **Pitch** | **Semitones** (±24; scrolling, dragging and +/− move a whole semitone (100 cents) at a time, Shift+/− moves 0.1. The parameter is continuous, so automation curves give smooth glides) · **Cents** (±100) · **Interval** (e.g. *- Octave*, *+ Perfect 5th*) · **Snap to Semitones** (automation moves in stair steps) |
| **Tuning** | **Source** Hz (the pitch of your sound) · **Destination** Hz (type the frequency you want and the shift is worked out, e.g. 440 → 220 = −12 st) · **Ratio** (0.5× = octave down) |
| **Glide** | **Glide Time** (0–4 s portamento: any pitch change slides to its new value) · **Pitch Now** |
| **Voice** | **Preserve Formants** (natural vocals, no chipmunk effect) · **Formant Shift** (Spectral modes only) |
| **Engine** | **Mode**: *Spectral HQ* is the best quality. *Spectral Fast* uses less CPU. *Granular* has low latency (25 ms) and handles very fast glides smoothly. **Latency** (Spectral modes): *Normal* 120 ms, *Low* 60 ms, *Lowest* 30 ms; see [Latency](#latency) |
| **Key** | **Detected Key** · **Original Key** (*Auto* or one of the 24 keys) · **New Key**, plus a clickable keyboard; see [Changing the key of a beat](#changing-the-key-of-a-beat) |
| **Output** | **Mix** (the dry signal is delay-compensated, so there's no phasing) · **Output Level** |
| **Update** | **Software Update** (check, install, release notes) · **Update Channel** (*Recommended* or *Test*) · **Check Automatically** · **Check Now** · **Installed Version** |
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

## Changing the key of a beat

![Key category](docs/key.png)

1. Put Pitch Shifter on the beat and open the **Key** category.
2. Play the beat. After a few seconds **Detected Key** shows its key. It works on the whole mix and allows for tracks that aren't tuned to A440.
3. Click a note on the keyboard. The beat moves to that key by the nearest route within an octave either way, and the keyboard lights up the new key's scale. The ▼ marks the original key.

Some notes:
- If you already know the key, choose it in **Original Key** instead of using *Auto*.
- A minor key and its relative major (A minor / C major) use the same notes. A loop like Am–F–C–G can't be told apart from C–G–Am–F by its notes, so when it's unclear the detector shows the other key too (*"Or C major (same notes)"*). Pick either: the pitch shift is the same.
- **New Key** shows the key you've moved to. Scroll it, or pick from its list, to step one semitone at a time. **Detected Key → Listen Again** starts over, e.g. for a new beat.
- The detector listens to the plugin's input (before the shift), so moving the pitch doesn't confuse it. What it has heard is saved with your project.

## Latency

A pitch shifter needs to hear a short stretch of sound before it can play it back shifted, so every real-time pitch plugin adds some delay. Pitch Shifter reports its delay to the DAW, and the DAW (FL Studio included) delays the other tracks to match. **On playback and export everything stays in time.**

You notice the delay when playing or recording live while the plugin is on, because the DAW has to hold everything back by that amount. To reduce it, lower **Engine → Latency**:

| Latency | Delay | Good for |
|---|---|---|
| Normal | 120 ms (100 ms in Spectral Fast) | everything, including 808s and sub bass |
| Low | 60 ms (50 ms) | anything above ~100 Hz |
| Lowest | 30 ms (25 ms) | vocals, leads, melodies (above ~200 Hz) |
| *Granular mode* | 25 ms | fast glides; can sound grainy on sustained notes |

This trade-off can't be avoided: to tell a low note's pitch, the shifter has to hear a few of its cycles, and a 55 Hz bass needs about 100 ms. A common workflow is *Lowest* while you record, then *Normal* for the mixdown.

## Installing

Download the zip for your system from the [Releases](../../releases) page (or, for any commit, from the *Actions* tab → a run → *Artifacts*). Copy the plugin to your system's plugin folder:

| OS | VST3 | Other |
|---|---|---|
| Windows | `C:\Program Files\Common Files\VST3\` | |
| macOS | `~/Library/Audio/Plug-Ins/VST3/` | AU: `~/Library/Audio/Plug-Ins/Components/` |
| Linux | `~/.vst3/` | LV2: `~/.lv2/` |

Then rescan plugins in your DAW. On macOS the builds aren't signed, so you may need to run `xattr -cr` on the plugin after copying it.

## Updates

The plugin can update itself from this repository's GitHub Releases. Open the **Update** category:

- **Software Update** shows whether a newer version is out. Click it to check, then pick *Install*. The plugin downloads the zip for your system, checks it against the release's `SHA256SUMS.txt`, and replaces the plugin that is currently loaded (VST3, AU, LV2 or Standalone, whichever your DAW is using). **Restart your DAW** to start using the new version.
- **Update Channel**:
  - *Recommended* only sees normal releases.
  - *Test* also sees test builds (pre-releases), so you can try changes before they're recommended.

  Switching from a test build back to *Recommended* offers the recommended version, even though its number is lower.
- **Check Automatically** looks once a day, when the plugin window opens. A red dot on the Update icon and *Update available* in the corner tell you when there's something new. Nothing is installed without you clicking *Install*.

Notes:
- **Windows:** VST3 plugins usually live in `C:\Program Files`. If that folder isn't writable, Windows asks for permission (a UAC prompt) to install the update.
- **macOS:** if your DAW refuses to load the updated plugin, run `xattr -cr` on it, as when you first installed it.
- If an install can't finish, *Show Download* opens the downloaded files so you can copy them by hand.
- Settings (channel, auto-check) are stored per user and shared by every DAW.

### Publishing builds

Releases are made by the **Build** workflow:

| Build | How | Version / tag |
|---|---|---|
| Test | *Actions* → *Build* → *Run workflow* → release: **test** (any branch) | `X.Y.Z-test.N` (a pre-release) |
| Recommended | *Actions* → *Build* → *Run workflow* → release: **recommended**, or push a tag `vX.Y.Z` | `X.Y.Z` |

`X.Y.Z` comes from the `VERSION` file, and `N` is the workflow run number. Test builds count as *older* than the release with the same number (`1.1.0-test.5` < `1.1.0`). Before making test builds of the next version, bump `VERSION` first (e.g. to `1.1.0`). Builds from normal pushes are "dev" builds and are never published.

If macOS runners aren't available, untick **macOS** when running the workflow so the release isn't held up.

**Where releases live.** GitHub only shows a private repository's releases to people who are signed in, so the plugin can't see releases in this repo. The workflow therefore publishes to a separate **public** repo, `Pitch-Shifter-Releases`. That repo holds only the built zips; the source code stays private. One-time setup:

1. Create a public repo named `Pitch-Shifter-Releases`. Tick *Add a README file*: GitHub needs at least one commit before it can make releases, and the generated README is all it needs.
2. Create a fine-grained token (*Settings → Developer settings → Personal access tokens → Fine-grained tokens*):
   - *Repository access:* only `Pitch-Shifter-Releases`.
   - *Permissions:* *Contents: Read and write*.
3. In this repo, go to *Settings → Secrets and variables → Actions* and add it as a secret named `RELEASES_TOKEN`.

To publish somewhere else, set a variable `RELEASES_REPO` (e.g. `owner/other-repo`). Local builds take `-DPITCHSHIFTER_UPDATE_REPO=owner/repo`.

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
sudo apt-get install libasound2-dev libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxcomposite-dev libxext-dev libfreetype-dev libfontconfig1-dev libgl1-mesa-dev libcurl4-openssl-dev
```

## How it works

- `Source/DSP/SpectralShifter.h` is a phase-vocoder pitch shifter built on [Signalsmith Stretch](https://github.com/Signalsmith-Audio/signalsmith-stretch) (MIT). The library is vendored in `ThirdParty/` with a small patch (marked `[Pitch Shifter patch]`). The patch fixes pitch errors of up to ~30 cents on low notes and large downward shifts. With it, shifted tones land within 0.1 cent.
- `Source/DSP/GranularShifter.h` is a two-head delay-line ("tape splice") shifter. Its ratio can change every sample, which suits fast glides. At 0 semitones it becomes a clean delay.
- `Tests/DspTests.cpp` holds offline tests. They check each engine hits the right frequency for a range of shifts and glides, and that the glide midpoint lands on time.
- `Source/Update/` is the updater. `Tests/UpdaterTests.cpp` runs a full check → download → verify → install cycle against a fake release feed on disk (`PITCHSHIFTER_UPDATE_FEED` overrides the feed URL; `file://` works).

## License

The plugin code is yours to license as you wish. Third-party code: JUCE (AGPLv3 / commercial; see [juce.com](https://juce.com/get-juce/)), Signalsmith Stretch and Linear (MIT). If you distribute builds, you must comply with JUCE's license.
