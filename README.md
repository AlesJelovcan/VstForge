# Audio plugins

| Folder | What | Formats |
|---|---|---|
| [`VoxChain/`](VoxChain/README.md) | Vocal channel strip: high-pass, compressor, delay, reverb. Plug and play. | VST3, LV2, Standalone |
| [`PercForge/`](PercForge/README.md) | MIDI drum synth: generated acoustic (rock/jazz/metal), electronic and horror kits, plus your own samples in velocity "buckets" | VST3, LV2, Standalone |
| [`PedalForge/`](PedalForge/README.md) | Guitar pedalboard: 14 modulation/time pedals, Helix-style parallel paths, studio-style reverbs, and an FX Loop that hosts your amp plugin (TONE3000, NAM...) | VST3, LV2, Standalone |
| [`reaper/`](reaper) | REAPER extras: live MIDI drum humanizer (JSFX), "keep odd / even notes" MIDI editor scripts (Lua) | |

All plugins are JUCE 8 / C++17 / CMake. JUCE is downloaded automatically the first time you configure.

## Build on Linux
Dependencies (Ubuntu/Debian names; once):
```
sudo apt install build-essential cmake git libasound2-dev libjack-jackd2-dev ladspa-sdk libfreetype-dev \
  libfontconfig1-dev libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxinerama-dev libxrandr-dev \
  libxrender-dev libglu1-mesa-dev mesa-common-dev
```
Everything, from this folder:
```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
```
Only one plugin: either build from inside its folder with the same two commands, or add e.g.
`-DBUILD_VOXCHAIN=OFF -DBUILD_PERCFORGE=OFF` to the first command.
Finished plugins are copied into `~/.vst3` and `~/.lv2`. Rescan plugins in REAPER.

## Windows (and sharing with friends)
A Linux build won't run on Windows: a `.vst3` folder holds a binary for one system
(`Contents/x86_64-linux/*.so` vs `Contents/x86_64-win/*.vst3`).

**Easiest: let GitHub build it.** Every push runs `.github/workflows/build.yml`, which builds Windows and Linux
versions. On GitHub: **Actions** tab > latest run > **Artifacts** > `plugins-Windows`. The zip contains the
`.vst3` folders, LV2, standalone apps, the REAPER scripts and `INSTALL.txt`.
Your friend copies each `.vst3` folder into `C:\Program Files\Common Files\VST3` and rescans.
The Visual C++ runtime is built in, so nothing else needs installing.

**Or build on Windows:** install Visual Studio 2022 (Desktop C++), CMake and Git, then in a terminal:
```
cmake -B build -A x64
cmake --build build --config Release
```

## Tests
`PedalForge/tests/run.sh` runs the PedalForge engine tests with plain g++ (no JUCE). See `CLAUDE.md`.
