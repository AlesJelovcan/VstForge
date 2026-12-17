# VoxChain: vocal channel strip (VST3 / LV2 / AU)

Put it on a vocal track and it already sounds finished: gentle compression, a de-esser
for harsh S's, a tempo-synced delay tucked under the voice, and a plate reverb. Then pick
a preset from the menu (top right) or shape it yourself. Hover any knob for a short explanation.

**Signal flow:** Low Cut → Tune → Compress (Leveler + Compressor) → Warmth → EQ → De-ess → Harmony → Double → Delay → Reverb → Out

The panels sit in that order. Three switches change it where engineers disagree: **Before comp** on EQ
and on De-ess moves them in front of the compressor, and **Into reverb** off puts Delay and Reverb side by side.

Presets: Default Vocal, Pop Shine, Rap Upfront, Ballad Hall, Slapback, Wide Double, Warm Lo-Fi,
Podcast / Speech, Hard Tune, Natural Tune, Dry + Comp.

## Controls

| Section | Control | What it does |
|---|---|---|
| Clean | Low Cut | Removes rumble, handling noise and breath pops below this frequency (80 Hz default) |
| Tune | Key + Scale | The song's key and scale (also used by Harmony) |
| | Speed | How fast the voice is pulled onto the note. **0 = the robotic hard-tune effect**; 40–100 ms sounds natural and keeps slides and vibrato |
| | Amount | How much it corrects: 100% = right on the note, lower just nudges it closer. The display shows the note and how far off it was sung |
| | Follow | **Key**: the notes of Key + Scale. **Melody** / **Chords**: the notes another track plays (a guide vocal, or a guitar or keys part), fed to VoxChain's input pins 3/4. The display shows the notes it hears |
| Compress | Style | **Clean** neutral, **Smooth** gentle and natural (opto-like), **Punchy** grabs and lets go fast (FET-like) |
| | Threshold / Ratio | How much the level gets evened out |
| | Attack / Release | Fast attack tames peaks; release around 100 ms suits most vocals |
| | Makeup | Brings the level back up after compression |
| | Leveler | Slow, smooth stage before the compressor that evens out whole phrases. Keeps the level, so just turn it up |
| | Mix | Below 100% blends the uncompressed voice back in (parallel compression) |
| | LVL / COMP meters | How many dB each stage is turning the voice down |
| Warmth | Warmth + Tape/Tube | Saturation. Quiet parts keep their level, loud parts get rounder and thicker. 0 = off |
| EQ | Mud + Freq | Cut boxiness (200–500 Hz) or add a little warmth |
| | Presence + Freq | Brings the voice forward (2–5 kHz) |
| | Air | Breathy sparkle on top (shelf from 10 kHz) |
| | Before comp | EQ in front of the compressor (normally after it) |
| De-ess | Threshold / Freq / Range | Turns down only the harsh S's: lower Threshold until they're tamed. **Listen** plays only what it hears. **Before comp** moves it in front of the compressor |
| Harmony | Voice 1 / Voice 2 | How far above or below your note each voice sings (e.g. +3rd, +5th, -Oct); Voice 2 can be Off. The voices keep your vowel sound (no chipmunk) |
| | Levels / Width / Glide | Voice levels, how far apart they sit left and right, how smoothly they slide between notes |
| Double | Double / Width | Two slightly different extra "takes" of the voice, left and right. 0 = off |
| Delay | Sync + division, or Time | Echoes locked to the song tempo, or free in milliseconds |
| | Feedback / Tone / Mix | Number of repeats / how dark each repeat gets / echo level |
| | Into reverb | On: the echoes go through the reverb too. Off: delay and reverb side by side (clearer echoes) |
| Reverb | Type | Plate (classic vocal), Room, Hall, Chamber |
| | Size / Damping / Width / Mix / Pre-delay | Space size, darkness of the tail, stereo spread, amount, gap before the reverb starts |
| Out | Input | **Mono voice** (default) puts the voice in the middle first, so every effect reaches both ears even when the mic arrives on one side only. **Stereo** keeps a stereo source as it is |
| | Output, IN/OUT meters | Final level trim; the needle meters show the level going in and coming out |

No latency for the host to compensate (Tune and the harmony voices trail by a few milliseconds, like a
singer would). Works on mono and stereo tracks, and with a mic that arrives on one side of a stereo track.

**Following another track in REAPER:** on the VoxChain track open the plugin's pin connector ("2 in 2 out"
button) and give it 4 track channels; on the guide/guitar/keys track add a send to the vocal track, to
channels 3/4. Then set Tune → Follow to Melody or Chords.

## A plugin of your own (+ Plug-in)
**+ Plug-in** (top right) loads any VST3 into VoxChain: an outboard compressor, a tape machine, TONE3000 with a capture.
Its window opens when it loads. Click the button again to open it, put it **before** the vocal chain (default) or
**after** it, turn it off, swap or remove it. It's saved with the project; if it delays the sound, the host is told.
Works in the **VST3** VoxChain only (hosting plugins inside an LV2 can hang when the project closes).

## Build

Ready-made plugins for Windows, macOS and Linux are on the
[Releases page](https://github.com/AlesJelovcan/VstForge/releases). To build it yourself, follow
the [build instructions in the main README](../README.md#build-it-yourself); add
`-DBUILD_PEDALFORGE=OFF -DBUILD_PERCFORGE=OFF` to the first cmake line to build only VoxChain.

Engine tests (plain g++, no JUCE): `VoxChain/tests/run.sh`
