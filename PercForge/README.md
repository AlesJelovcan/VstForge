# PercForge: generated drum kits + sampler (VST3 / LV2)

A MIDI instrument with **16 pads** and no sample library: every sound, from a jazz ride to a metal kick
to a banshee scream, is generated live, so the whole plugin is a few MB.

## Kits (pick with the menu or the < > arrows, top right)
| Genre | Kits |
|---|---|
| Rock | Studio Rock, Arena Rock, 70s Dry Rock |
| Jazz | Jazz Bebop, Jazz Brushes |
| Metal | Metal, Doom Metal |
| Electronic | Hybrid Kit, Industrial Kit |
| Horror | Horror Kit |

Each kit also sets its own room (the Space section). Acoustic kits use the standard e-kit / General MIDI map,
so most drum modules and triggers work without setup:

| Pad | Note | Pad | Note |
|---|---|---|---|
| Kick | 36 | Tom 1 / 2 / 3 | 48 / 45 / 43 |
| Snare | 38 | Crash 1 / 2 | 49 / 57 |
| Rimshot | 40 | Ride / Ride bell | 51 / 53 |
| Cross-stick | 37 | China | 52 |
| Hi-hat closed / pedal / open | 42 / 44 / 46 | Splash | 55 |

**Hi-hat pedal:** PercForge follows MIDI CC4 from your e-kit's hi-hat pedal. Pedal down shortens the hats,
half-pedal gives half-open, and pedal up rings fully.

## How the acoustic drums are made (Acoustic Body section)
A physical model rings at the real, inharmonic frequencies of a drum head, a wooden block, a cymbal or a bell,
excited by a stick or mallet:
- **Body / Material** (Drum Head, Wood, Cymbal, Bell) / **Body Tune** / **Body Decay**
- **Damping**: higher overtones die faster (tape or a pillow in the kick)
- **Strike**: centre (round, fundamental) to edge (bright, overtone-rich)
- **Hardness**: brush or felt mallet up to a hard stick tip
- **Wires**: snare wires that buzz along with the head
- **Hat Pedal**: how much CC4 shortens this pad
- **Vel Tone** (Output section): harder hits get brighter and bend slightly up in pitch, like real heads.
  Together with **Velocity** this gives real dynamics: ghost notes are soft and dark, accents loud and cutting.
- Acoustic hits overlap and ring on, like a real drum. They don't cut each other off.

Browse sounds for the selected pad with the **< >** arrows next to "Load sound into pad". Every step plays the new sound.
 Every pad runs the same deep "percussive shaper",
so any pad can become a kick, snare, hat, cymbal, sub boom, bell, scrape, swell, scream or glitch.
You can also load **your own sounds** into 4 velocity buckets per pad and run them through the same chain.

Built for layering electronics and horror textures on a real drum kit: feed it MIDI from drum triggers,
an e-kit module, a pad controller, or drum-to-MIDI conversion in your DAW.

## Quick start
1. Load PercForge as an **instrument** on a MIDI track.
2. Pick a kit (top right), or step through kits with **< >**.
3. Click pads to hear them. Select a pad, press **Learn**, then hit a drum: that drum now triggers the pad.
4. Turn knobs, or use **Load sound into pad...**, **Mutate** (small random nudge), **Random** (wild new sound),
   **Copy / Paste** (duplicate a pad, including its samples).

## Your own sounds: expression buckets
Each pad has 4 buckets chosen by how hard you hit:

| Bucket | Velocity | Typical use |
|---|---|---|
| Ghost | 1-40 | ghost notes, brushes, whispers |
| Soft | 41-80 | normal light hits |
| Hard | 81-110 | normal strong hits |
| Accent | 111-127 | rimshots, screams, the big moments |

- Drag audio files onto a bucket (or press **+ Add**). WAV, AIFF, FLAC, OGG and MP3 work; up to 30 s per file.
- Put several files in one bucket and PercForge rotates through them (never the same file twice in a row),
  so repeated hits sound natural.
- If a bucket is empty, the nearest bucket that has sounds is used.
- **Synth** blends the built-in synth with your sample. Turn it to 0 for pure sample.
- **Tune**, **Start** (skip into the file), **Length** (fade out sooner), **Reverse**.
- Samples go through the motion, resonator, character and space sections too. Reverse + Resonator + Space on a
  plain snare sample makes a ghostly swell.
- Sample file locations are saved with your project. If you move the files, reload them.
  Stereo files are summed to mono, then panned with the pad's Pan knob.

## Sound design sections (per pad)
**Tone**: pitched oscillator
- Pitch; **Sweep** (+ falls into the pitch like a kick, - rises like a riser or drip) and Sweep Time
- Shape: sine up to squashed square
- **FM Ratio / FM Amount / FM Decay**: bells, clangs and metallic tones. Non-whole ratios like 3.47 sound haunted.
- Tone level and decay

**Noise / Metal**: snare wires, hats, cymbals, breath, crackle
- Noise level and decay; **Metal** (white noise to 808-style metal); **Grain** (smooth noise to sparse crackle)
- Filter and Resonance; **Filter Env** (+ starts bright and closes, - opens up) and its Env Time

**Motion**: things that move
- LFO Rate with LFO to Pitch (warble, vibrato), Amp (tremolo, stutter, growl at high rates) and Filter (wah, breath)
- **Repeats + Gap**: re-hits the sound (flam, clap, heartbeat, ratchet, chain rattle)
- **Chaos**: every hit varies a little in pitch, tone, length and timing

**Resonator**: a tuned ringing body. Res Pitch, Feedback (higher rings longer), Mix. Great for drones, ghosts and metal.

**Character**: Click (attack snap), **Swell** (fades in, and decays wait until it's done, so it sounds reversed),
Drive, **Fold** (aggressive wavefolding), Crush (lo-fi)

**Output**: Volume, Pan, **Space** (send to the global reverb), Velocity sensitivity

**Trigger**: MIDI Note (or **Learn**) and Choke group (pads in the same group cut each other off)

**Global**: Space Size / Dark / Level (one big shared reverb, up to ~12 s tails) and Master.

## Sound library (64 starting points)
- **Rock**: Rock Kick, Rock Snare, Rock Rimshot, Cross Stick, Rock Tom, Rock Floor Tom, Hat Closed, Hat Pedal,
  Hat Open, Crash, Ride, Ride Bell (acoustic), China, Splash, Tambourine
- **Jazz**: Jazz Kick, Jazz Snare, Jazz Tom, Jazz Floor Tom, Jazz Ride, Jazz Hat, Brush Tap, Brush Swirl
- **Metal**: Metal Kick, Metal Snare, Metal Tom, Metal Floor Tom, Trash Stack
- **Electronic Drums**: Kick, Punch Kick, Sub Boom, Snare, Fat Snare, Rimshot, Clap, Closed Hat, Open Hat, Cymbal, Ride Bell,
  Tom, Cowbell, Shaker
- **Electronic**: Zap, Laser, Blip, Glitch, Bit Noise, Ratchet
- **Horror**: Dread Boom, Heartbeat, Iron Bell, Ghost Swell, Bone Crack, Chain Rattle, Banshee, Metal Scrape,
  Hellgate Hit, Cave Drip, Creaking Door, Geiger Crackle, Whisper Breath, Doom Drone, Glass Shard, Tension Riser

## Build on Linux
1. Install the build tools (Ubuntu/Debian; see the VoxChain README for Fedora/Arch):
   ```
   sudo apt install build-essential cmake git pkg-config libasound2-dev libjack-jackd2-dev \
     libfreetype-dev libfontconfig1-dev libx11-dev libxcomposite-dev libxcursor-dev \
     libxext-dev libxinerama-dev libxrandr-dev libxrender-dev libglu1-mesa-dev mesa-common-dev
   ```
2. In this folder:
   ```
   cmake -B build -DCMAKE_BUILD_TYPE=Release
   cmake --build build -j$(nproc)
   ```
3. Installed to `~/.vst3/PercForge.vst3` and `~/.lv2/PercForge.lv2`. Rescan plugins in your DAW.

Standalone test app: `build/PercForge_artefacts/Release/Standalone/PercForge` (set MIDI input under Options).

## Code layout
- `Source/DrumEngine.h`: the sound engine, reverb and sample playback (plain C++, no JUCE)
- `Source/Sounds.h`: the 36 sound templates and 3 kits (easy to add your own)
- `Source/Params.h`: the table of per-pad controls
- `Source/PluginProcessor.*`: parameters, MIDI, kits, sample loading, saving
- `Source/PluginEditor.*`: the interface
