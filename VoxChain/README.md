# VoxChain — vocal channel strip (VST3 / AU)

Signal flow: **Low Cut → Compressor → Delay → Reverb → Output**

Load it on a vocal track and it already sounds finished (gentle 4:1 compression, a 1/4-note
tempo-synced delay tucked under the voice, a medium room reverb). Pick a preset from the menu
top-right: Default Vocal, Pop Shine, Rap Upfront, Ballad Hall, Slapback, Dry + Comp.

## Build it (one time, ~10 minutes)

You need **CMake 3.22+** and **Git**. JUCE downloads itself automatically.

### Linux
1. Install the build tools and libraries JUCE needs:
   - **Ubuntu / Debian / Mint / Pop!_OS:**
     ```
     sudo apt install build-essential cmake git pkg-config libasound2-dev libjack-jackd2-dev \
       libfreetype-dev libfontconfig1-dev libx11-dev libxcomposite-dev libxcursor-dev \
       libxext-dev libxinerama-dev libxrandr-dev libxrender-dev libglu1-mesa-dev mesa-common-dev
     ```
   - **Fedora:**
     ```
     sudo dnf install gcc-c++ cmake git pkgconf alsa-lib-devel jack-audio-connection-kit-devel \
       freetype-devel fontconfig-devel libX11-devel libXcomposite-devel libXcursor-devel \
       libXext-devel libXinerama-devel libXrandr-devel libXrender-devel mesa-libGLU-devel
     ```
   - **Arch / Manjaro:**
     ```
     sudo pacman -S base-devel cmake git alsa-lib jack2 freetype2 fontconfig libx11 \
       libxcomposite libxcursor libxext libxinerama libxrandr libxrender glu
     ```
2. In a terminal, in this folder:
   ```
   cmake -B build -DCMAKE_BUILD_TYPE=Release
   cmake --build build -j$(nproc)
   ```
3. The plugin is copied automatically to **`~/.vst3/VoxChain.vst3`** (VST3) and
   **`~/.lv2/VoxChain.lv2`** (LV2). Rescan plugins in your DAW (Reaper, Bitwig, Ardour,
   Carla etc. all look there by default). To test without a DAW, run
   `build/VoxChain_artefacts/Release/Standalone/VoxChain`.

### Windows
1. Install **Visual Studio 2022 Community** with the "Desktop development with C++" workload.
2. Open "x64 Native Tools Command Prompt for VS 2022", `cd` into this folder, then:
   ```
   cmake -B build
   cmake --build build --config Release
   ```
3. The plugin is copied to `C:\Program Files\Common Files\VST3\VoxChain.vst3`
   (run the prompt as Administrator, or copy it there yourself from
   `build\VoxChain_artefacts\Release\VST3\`).

### macOS
1. Install **Xcode** (and run `xcode-select --install`).
2. In Terminal, in this folder:
   ```
   cmake -B build -G Xcode
   cmake --build build --config Release
   ```
3. VST3 and AU are copied to `~/Library/Audio/Plug-Ins/VST3` and `~/Library/Audio/Plug-Ins/Components`.

Then rescan plugins in your DAW. A **Standalone** app is also built if you want to test with a mic.

## Controls
| Section | Knob | What it does |
|---|---|---|
| Clean | Low Cut | Removes rumble/plosive mud below this frequency (80 Hz default) |
| Compress | Threshold / Ratio | How much the level gets evened out |
| | Attack / Release | Fast attack = tamer peaks; release ~100 ms suits most vocals |
| | Makeup | Brings the level back up after compression |
| Delay | Sync + Division | Locks echoes to the song tempo (or turn Sync off and use Time in ms) |
| | Feedback / Tone | Number of repeats / how dark each repeat gets |
| | Mix | Echo level |
| Reverb | Size / Damping / Width / Mix | Space size, brightness of the tail, stereo spread, amount |
| Out | Output | Final level trim |
