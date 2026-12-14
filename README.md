# VstForge

Hi! This is a free guitar pedalboard plugin (VST3, AU, LV2 and standalone) for **Windows, macOS and Linux**.
It gives you the common pedals that a NAM capture or an IR can't do: modulation, time, filter and pitch effects.

[![Support me on Ko-fi](https://img.shields.io/badge/Ko--fi-buy%20me%20a%20coffee-ff5e5b?logo=ko-fi&logoColor=white)](https://ko-fi.com/frogstomp__)

![PedalForge: a pedalboard with a parallel path and an FX Loop holding TONE3000](docs/screenshot.jpg)

## What PedalForge does

- **14 pedals:** noise gate, auto swell, envelope filter, wah, uni-vibe, phaser, flanger, chorus, tremolo,
  rotary, delay, reverb (a dozen studio-style types), harmonizer, and the FX Loop.
- **FX Loop for your amp.** It loads another plugin, made with the [TONE3000](https://www.tone3000.com) plugin in
  mind, but any VST3 works. Put pedals before it or after it, just like in front of an amp or in its effects loop.
- **Any order, parallel paths.** Drag pedals around, split the signal into two paths and merge it back,
  Helix style, even splits inside splits.
- **8 snapshot footswitches.** Each one remembers the settings of the whole board. Switch them with a MIDI
  controller (Program Change, or teach each button any CC or note), with the keys 1–8, or from your DAW.
- **Every knob is on the pedal.** Turn it right there, or use the big controls below the board.
- **Skins.** The pedals wear my own drawings by default, and you can make your own skin from your
  pictures and fonts (see [Skins](#skins)).
- A strum tuner, stereo throughout, and no latency of its own (only what the plugin in the FX Loop has).

## Why I made this

1. I recently switched to Linux and couldn't find replacements for the plugins I used on filthy Windows.
2. It's our duty to use the tools of our age to push forward the projects of ordinary people. This whole
   vibe-coding thing might soon become too pricey, too restricted, too guarded. Now is the time to share
   the goodies around.

## Download

Get the latest zip for your system from the **[Releases](../../releases)** page and copy the plugins into place:

| System | VST3 goes into | Also |
|---|---|---|
| Windows | `C:\Program Files\Common Files\VST3` | Nothing else to install |
| macOS | `~/Library/Audio/Plug-Ins/VST3` | AU (Logic, GarageBand): `~/Library/Audio/Plug-Ins/Components` |
| Linux | `~/.vst3` | LV2: `~/.lv2` |

Then rescan plugins in your DAW (REAPER: Options > Preferences > Plug-ins > VST > Re-scan).

<details>
<summary><b>macOS says the plugin is damaged or can't be opened?</b></summary>

The plugins aren't notarized by Apple, so macOS blocks them at first. After copying, run this once in Terminal:
```
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins
```

</details>

## Also in this repo

| Folder | What |
|---|---|
| [`PedalForge/`](PedalForge/README.md) | The pedalboard above |
| [`VoxChain/`](VoxChain/README.md) | Vocal channel strip: low cut, autotune, compressor + leveler, warmth, EQ, de-esser, harmony, doubler, delay, reverb. Plug and play. |
| [`MasterForge/`](MasterForge/README.md) | Mastering suite: EQ, 3-band dynamics and width, saturation, true-peak limiter, loudness meters |
| [`PercForge/`](PercForge/README.md) | MIDI drum synth: generated acoustic (rock, jazz, metal), electronic and horror kits, plus your own samples |
| [`SynthForge/`](SynthForge/README.md) | Everyday instruments, generated live: piano, organ, strings, choir (more packs coming) |
| [`reaper/`](reaper) | REAPER extras: a live MIDI drum humanizer (JSFX), "keep odd / even notes" MIDI scripts (Lua) |

## Skins

Click **SKIN** at the top of PedalForge. "Faces" (my drawings) is built in, and you can make your own.

<details>
<summary><b>Make your own skin</b></summary>

In the SKIN menu choose **Open skins folder**, create a folder named after your skin, and put one picture per pedal in it:
`gate`, `swell`, `env`, `vibe`, `phase`, `flange`, `chorus`, `trem`, `rotary`, `delay`, `verb`, `wah`, `harm`, `loop`
(`.png` or `.jpg`, tall pictures fit best). An optional `colours.txt` sets each pedal's colour, switch style,
font and name:
```
delay = #a55b29
delay.switch = ring             // stomp, topper, soft, ring or pad
delay.font = Creepster-Regular.ttf
delay.label = ECHO
delay.title = #ffe36e           // colour of the name
```
[`PedalForge/skins/Faces`](PedalForge/skins/Faces) is a complete example.

</details>

## Build it yourself

Only if you want to change the code: the [Releases](../../releases) page has ready-made plugins.

<details>
<summary><b>Build instructions (Linux, Windows, macOS)</b></summary>

Everything is JUCE 8 / C++17 / CMake; JUCE downloads itself the first time.

**Linux** (Ubuntu/Debian package names):
```
sudo apt install build-essential cmake git libasound2-dev libjack-jackd2-dev ladspa-sdk libfreetype-dev \
  libfontconfig1-dev libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxinerama-dev libxrandr-dev \
  libxrender-dev libglu1-mesa-dev mesa-common-dev
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
```
The finished plugins are copied into `~/.vst3` and `~/.lv2`. To build only PedalForge, add
`-DBUILD_VOXCHAIN=OFF -DBUILD_PERCFORGE=OFF -DBUILD_MASTERFORGE=OFF` to the first cmake line.

**Windows:** Visual Studio 2022 (Desktop C++), CMake and Git, then:
```
cmake -B build -A x64
cmake --build build --config Release
```

**macOS:** Xcode command line tools and CMake, then:
```
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
cmake --build build -j
```

**Or let GitHub build it:** every push builds all three systems (Actions tab > latest run > Artifacts),
and pushing a tag like `v1.4.0` publishes a release.

The engine tests run with plain g++: `PedalForge/tests/run.sh`, `MasterForge/tests/run.sh`, `SynthForge/tests/run.sh`.

</details>

## Licence

Free and open source under the [GNU AGPLv3](LICENSE): use it, share it, change it. If you share a changed
version, share its source too. The plugins are built with [JUCE](https://juce.com) (AGPLv3). The fonts in the Faces
skin come with their own free licences (SIL Open Font License, Apache 2.0) in
[`PedalForge/skins/Faces/fonts`](PedalForge/skins/Faces/fonts).
The Faces drawings and the painting behind VoxChain ([`VoxChain/art`](VoxChain/art)) are my own artwork.

## Ideas welcome

I'm open to suggestions and new features. Open an issue and tell me what you'd like.

---

Enjoy, it's free. If it's useful to you, you can [buy me a coffee on Ko-fi](https://ko-fi.com/frogstomp__).
Go make good music, and vote in favour of basic income. I'm fully aware that my career and
many others will soon collapse: the same machine that gives also takes.
