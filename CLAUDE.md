# CLAUDE.md

Five JUCE audio plugins plus REAPER scripts, in one repo. The owner uses Linux + REAPER, builds locally,
and shares Windows builds made by GitHub Actions. Keep explanations to the user short; give exact commands.

## Layout
- `CMakeLists.txt` top level: fetches JUCE 8.0.4 once, `add_subdirectory` for each plugin (`BUILD_<NAME>` options).
  Each plugin's own `CMakeLists.txt` also works standalone (its FetchContent is a no-op when the top level ran first).
- `PLUGINS_INSTALL_AFTER_BUILD` (ON) copies results into ~/.vst3, ~/.lv2. CI sets it OFF.
- `CMAKE_MSVC_RUNTIME_LIBRARY` = static, so Windows builds need no redistributable. Keep it.
- `.github/workflows/build.yml`: engine tests + Windows/Linux builds, uploads `plugins-<OS>` artifacts.
- `VoxChain/Source`: `VoxEngine.h` (all DSP, plain C++, real-time safe; reuses PedalForge's `pedal::Reverb`,
  `DelayLine`, `SmoothRandom` via the include path, so changing those changes VoxChain too), processor (parameters, presets in the plugin's own menu, not host programs: REAPER sent the program number back and undid them; mono fold-down; sidechain bus "Follow" for Tune), editor
  (hardware-look modules, meters; the first picture in `VoxChain/art/` is built in as the backdrop, none = a
  drawn night sky). Tests: `VoxChain/tests/run.sh` (`--full` adds ASan). Never rename its parameter ids
  (saved sessions/automation); new ones default to "no change" so old sessions sound the same.
- `PercForge/Source`: `Params.h` (parameters), `Sounds.h` (sound library / kits), `DrumEngine.h` (synthesis, modal
  body model, sample buckets; plain C++), processor, editor.
- `PedalForge/Source` (most active):
  - `PedalParams.h`: modules (pedal types), the per-type parameter table `kParams` + `ParamIndex` enum,
    `inactiveReason()` rules, presets, the library `kCategories`, slot knob mapping (`typeKnobs`, `toNorm`/`fromNorm`).
  - `BoardModel.h`: the board tree (`board::Chain` of pedals and splits; splits nest), its text form
    (`"0 3 [1: 4 5 | 7] 2"` = slots, `[split: path A | path B]`) and edits. Plain C++.
  - `PedalEngine.h`: every effect + the `Engine` (compiles the board into a flat program; snapshots swapped
    lock-free). Plain C++, no JUCE, real-time safe. Also `TunerFeed` (decimated input ring for the tuner).
  - `Snapshots.h`: MIDI assignment of the 8 snapshot footswitches (lock-free match for the audio thread). Plain C++.
  - `PolyTuner.h`: strum tuner analysis (all strings at once, or single note) and the tunings list. UI thread only.
  - `BoardLayout.h`: pedalboard geometry for any split tree (rows, cables, drop targets, scrolling). Plain C++.
  - `PedalGraphics.h`: drawing helpers (enclosures, skinned enclosures, knobs, cables, footswitch).
  - `PedalFace.h`: what each pedal shows and where (every control on the pedal: big knobs, minis, toggles, selectors),
    each type's width (`widthUnits`, fed to `BoardLayout::slotWidth`) and engage switch style. Plain C++, `tests/facetest.cpp`.
  - `Skins.h`: pedal skins = folders of pictures in `<user app data>/PedalForge/Skins/<name>/` (`delay.png`, ...: the
    module's shortName lower-cased; `pedal.png` fallback; `colours.txt` settings: colour, `.switch`, `.font` (TTF in the skin), `.label`, `.title` colour; `<pedal>.title.png`). The chosen skin is a user
    setting (`PropertiesFile`), not plugin state. `PedalForge/skins/Faces` is the owner's skin.
  - `PluginProcessor.*`: parameters (APVTS), board edits, state + old-session migration, presets, FX-loop
    hosting (one per FX Loop slot), amp presets, tuner settings.
  - `PluginEditor.*`: the pedalboard UI (library panel, drag and drop, tuner screen).
  - `tests/`: engine tests (g++ only), `tests/reference/reverb_v1` = previous reverb for A/B measurements.
- `SynthForge/Source` (MIDI instrument, GarageBand-style sounds; see SynthForge/README.md for the pack roadmap):
  - `Models.h`: `ModelId` (Piano, Organ, Strings, Choir) and `kModels` (each model's 6 knob names + defaults).
  - `Dsp.h`: oscillators (rotating sine, polyBLEP saw), SVF, one-pole, noise, `ScopedFlushDenormals`.
  - `Piano.h`, `Organ.h` (+ `OrganBus`: drive, rotating speaker), `Strings.h`, `Choir.h`: one voice struct per model.
  - `SynthEngine.h`: voices, shared envelope, sustain pedal, `modelGain`, reverb, `Engine`. Plain C++, real-time safe.
  - `Packs.h`: packs of sounds (model + knobs + attack/release/space + `trimDb`); `allSounds()` order = host programs.
  - `PluginProcessor.*` (params `model`, `m1..m6`, `attack`, `release`, `space`, `volume`), `PluginEditor.*`
    (plates over the artwork: first picture in `SynthForge/art/`, none = night sky). `HardwareLook.h` is a copy of
    MasterForge's (knobs, LED buttons, LCDs) plus one colour per instrument (`Colours::forModel`): keep them in step.
  - `tests/`: `enginetest.cpp` (every model), `leveltest.cpp` (every sound at -23 dB), `render.cpp` (`run.sh --render`).
- `MasterForge/Source`: `MasterParams.h` (parameter table `kSpecs` + enum `P`, presets; plain C++), `MasterEngine.h`
  (EQ, 3-band LR4 dynamics + width, 4x oversampled saturation/air, true-peak look-ahead limiter, BS.1770 loudness,
  spectrum feeds; plain C++, real-time safe, constant latency reported to the host), processor, editor.
  `HardwareLook.h` = a copy of VoxChain's `VoxLook` (keep the two looks in step); backdrop from `MasterForge/art/`.
  Param ids are stored in sessions: never rename/remove, append at the end of `P`/`kSpecs`.
  `MasterForge/tests/run.sh` (engine tests, `--full` + sanitizers, `--render [mix.wav]` presets/clicks/aliasing).
- `reaper/`: `PercForge_Humanizer.jsfx`, `Keep odd/even notes in MIDI selection.lua`.

## Build / test
```
cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j$(nproc)    # all plugins (needs network once for JUCE)
cmake -B build -DBUILD_VOXCHAIN=OFF -DBUILD_PERCFORGE=OFF -DBUILD_MASTERFORGE=OFF -DBUILD_SYNTHFORGE=OFF  # just PedalForge
PedalForge/tests/run.sh            # quick engine tests (~1 min)
PedalForge/tests/run.sh --full     # + dimmed-controls scan (~4 min) + ASan
PedalForge/tests/run.sh --reverb   # reverb metrics new vs reference + before/after renders
VoxChain/tests/run.sh              # VoxChain engine tests (seconds)
SynthForge/tests/run.sh            # SynthForge engine + level tests (seconds)
MasterForge/tests/run.sh           # MasterForge engine tests (--full: sanitizers, --render: presets on a mix)
MasterForge/tests/run.sh           # mastering engine tests (~40 s); --full adds sanitizers
```
Show compile errors compactly: `cmake --build build 2>&1 | grep -E "error" -A3 | head -80`.
Linux build deps are listed in README.md. If JUCE can't be downloaded in a sandbox, the engine tests still run.

## PedalForge rules (things that break silently)
- The board is **generic slots**: up to 24 slots (`kMaxSlots`), each holds any pedal type, and 8 splits
  (`kMaxSplits`, nesting depth 3 in the UI). Host parameters are `s{n}on`, `s{n}k{k}` (14 knobs per slot,
  normalised 0..1, `SlotParam`: name/text follow the slot's type, e.g. "P3 Delay Time") and `j{n}_<splitParamId>`.
  Never rename or remove these ids or the global ones (`inGain`, `outGain`, `width`, `balance`, `trails`, `tuner`).
- The state stores `board` (text form) and `types` (one module number per slot). `kParams` order must match
  `ParamIndex` (static_assert); its ids are still used inside presets and for migrating old sessions
  (`migrateOldSession`: the old one-pedal-per-type sessions with `order`/`lanes`), so never rename them.
  A knob's position in `typeKnobs()` is its slot knob number: append new params of a type at the end of that type.
- `ModuleId`: append new pedal types **at the end only** (saved `types` store module numbers). Then update
  `kModules`, `kOnParam`, `kCategories`, `face::kMain` and `face::kDefaultSwitch` (PedalFace.h), the editor's
  `displayText`, `makeModule()`. A type has at
  most 14 knobs (`kSlotKnobs`). Split/merge params belong to pseudo-modules `kSplitBlock` (-2) / `kMergeBlock` (-3).
- All board edits go through `applyBoard()` (processor) -> `Engine::setBoard()`. The old `setLayout`/`setOrder`/
  `setLanes` API remains for the old tests only.
- Tuner: the `tuner` parameter mutes the output (if "Mute while tuning") and the editor analyses `TunerFeed`.
  `tests/tunertest.cpp` checks every string of several tunings within about 1 cent; keep it passing.
- Every control that has no effect in some setting needs a rule in `inactiveReason()`; the UI dims it and shows
  the reason. `tests/verify.cpp` (in `--full`) proves the rules: it must report 0 mismatches.
- Audio thread (`Engine::process`, module `process`): no allocation, no locks, no logging. UI -> audio via atomics;
  the board via immutable snapshots (`Engine::setBoard`: atomic pointer swap, the UI frees old ones after the audio
  thread acknowledges them, `collectGarbage`).
- Zero added latency except the hosted plugin in the FX Loop. Its latency is reported to the host, applied to the
  loop's own dry path, and compensated on the other path when the loop sits on Path A/B.
- FX Loop hosting: `JUCE_PLUGINHOST_VST3=1` must stay a directory-level `add_compile_definitions` in
  PedalForge/CMakeLists.txt (a target-level define wasn't enough). The audio thread only `tryLock`s the hosted
  plugin; close a slot's loop window before destroying its instance. Amp presets call `setStateInformation` without the
  lock on purpose (VST3 allows it; locking would blast the clean signal during the swap).
- Levels: effects are calibrated to unity / matched wet levels (`tests/unity.cpp`). Keep new types level-matched
  to existing ones (the reverb types were matched to the previous engine with `rvmetrics`).
- Snapshots (8): stored in the state under `SNAPSHOTS` (normalised values per param id + `t<slot>` = pedal type;
  a slot whose type changed is skipped on recall). Host parameter `snapshot` is appended last in `createLayout()`
  (keep it last). MIDI/automation only set atomics; switching happens on the message thread (processor `Timer`).
  New pedals/splits are written into every stored snapshot (`snapshotsAdopt`), duplicates copy theirs.
- Keep presets' `settings` strings using real param ids; `pathA=` / `pathB=` list module numbers for routing.

## SynthForge rules
- Append only: new `ModelId`s, sounds (`allSounds()` index = saved program number), packs and parameters go at
  the end. Never rename the param ids. A new model: `kModels` entry, a voice struct, the two `switch`es in `Voice`.
- Every new sound must pass `tests/leveltest.cpp` (within 1.5 dB of -23 dB): run `./bin/leveltest --suggest` and
  copy the trim into `Packs.h`. Retune `modelGain` only when a whole model is off.
- Before finishing: `SynthForge/tests/run.sh` (also checks CPU: 8 notes under 25 % of a core).

## Style
JUCE style: 4 spaces, a space before `(` in calls, `juce::` qualified, braces on their own lines for functions.
Comments explain *why*, briefly. UI text: plain language for a guitarist, no jargon.
Before finishing a change: run `PedalForge/tests/run.sh` (and `--full` if params/rules changed); if UI or
processor code changed, build the plugin.
