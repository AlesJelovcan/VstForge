# CLAUDE.md

Three JUCE audio plugins plus REAPER scripts, in one repo. The owner uses Linux + REAPER, builds locally,
and shares Windows builds made by GitHub Actions. Keep explanations to the user short; give exact commands.

## Layout
- `CMakeLists.txt` top level: fetches JUCE 8.0.4 once, `add_subdirectory` for each plugin (`BUILD_<NAME>` options).
  Each plugin's own `CMakeLists.txt` also works standalone (its FetchContent is a no-op when the top level ran first).
- `PLUGINS_INSTALL_AFTER_BUILD` (ON) copies results into ~/.vst3, ~/.lv2. CI sets it OFF.
- `CMAKE_MSVC_RUNTIME_LIBRARY` = static, so Windows builds need no redistributable. Keep it.
- `.github/workflows/build.yml`: engine tests + Windows/Linux builds, uploads `plugins-<OS>` artifacts.
- `VoxChain/Source`: processor + editor only.
- `PercForge/Source`: `Params.h` (parameters), `Sounds.h` (sound library / kits), `DrumEngine.h` (synthesis, modal
  body model, sample buckets; plain C++), processor, editor.
- `PedalForge/Source` (most active):
  - `PedalParams.h`: modules, the parameter table `kParams` + `ParamIndex` enum, `inactiveReason()` rules, presets.
  - `PedalEngine.h`: every effect + the chain/routing `Engine`. Plain C++, no JUCE, real-time safe.
  - `BoardLayout.h`: pedalboard geometry (two rows, split/merge, cables, drop targets). Plain C++.
  - `PedalGraphics.h`: drawing helpers (enclosures, knobs, cables, footswitch).
  - `PluginProcessor.*`: parameters (APVTS), state, presets, lanes/routing, FX-loop plugin hosting, amp presets.
  - `PluginEditor.*`: the pedalboard UI.
  - `tests/`: engine tests (g++ only), `tests/reference/reverb_v1` = previous reverb for A/B measurements.
- `reaper/`: `PercForge_Humanizer.jsfx`, `Keep odd/even notes in MIDI selection.lua`.

## Build / test
```
cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j$(nproc)    # all plugins (needs network once for JUCE)
cmake -B build -DBUILD_VOXCHAIN=OFF -DBUILD_PERCFORGE=OFF ...                    # just PedalForge
PedalForge/tests/run.sh            # quick engine tests (~1 min)
PedalForge/tests/run.sh --full     # + dimmed-controls scan (~4 min) + ASan
PedalForge/tests/run.sh --reverb   # reverb metrics new vs reference + before/after renders
```
Show compile errors compactly: `cmake --build build 2>&1 | grep -E "error" -A3 | head -80`.
Linux build deps are listed in README.md. If JUCE can't be downloaded in a sandbox, the engine tests still run.

## PedalForge rules (things that break silently)
- `kParams` order must match `ParamIndex` (there is a static_assert). Never rename or remove a parameter **id**:
  saved REAPER projects and automation use them. New parameters can go anywhere in the table (state is saved by id).
- `ModuleId`: append new modules **at the end only** (saved chain orders store module numbers). Then update
  `kModules`, `kOnParam`, `kDefaultOrder`, the editor's `kFaces` and `displayText`, the Engine's `modules[]`.
  The layout is packed 4 bits per module (order) and 2 bits (lane): **max 16 modules**.
- Lanes: 0 Pre, 1 Path A, 2 Path B, 3 Post. Split/merge params belong to pseudo-modules
  `kSplitBlock` (-2) / `kMergeBlock` (-3). With A and B both empty, `setLaneLists` folds Post back into Pre.
- Every control that has no effect in some setting needs a rule in `inactiveReason()`; the UI dims it and shows
  the reason. `tests/verify.cpp` (in `--full`) proves the rules: it must report 0 mismatches.
- Audio thread (`Engine::process`, module `process`): no allocation, no locks, no logging. UI -> audio via atomics;
  the chain layout via the seqlock in `Engine::setLayout`.
- Zero added latency except the hosted plugin in the FX Loop. Its latency is reported to the host, applied to the
  loop's own dry path, and compensated on the other path when the loop sits on Path A/B.
- FX Loop hosting: `JUCE_PLUGINHOST_VST3=1` must stay a directory-level `add_compile_definitions` in
  PedalForge/CMakeLists.txt (a target-level define wasn't enough). The audio thread only `tryLock`s the hosted
  plugin; close `loopWindow` before destroying the instance. Amp presets call `setStateInformation` without the
  lock on purpose (VST3 allows it; locking would blast the clean signal during the swap).
- Levels: effects are calibrated to unity / matched wet levels (`tests/unity.cpp`). Keep new types level-matched
  to existing ones (the reverb types were matched to the previous engine with `rvmetrics`).
- Keep presets' `settings` strings using real param ids; `pathA=` / `pathB=` list module numbers for routing.

## Style
JUCE style: 4 spaces, a space before `(` in calls, `juce::` qualified, braces on their own lines for functions.
Comments explain *why*, briefly. UI text: plain language for a guitarist, no jargon.
Before finishing a change: run `PedalForge/tests/run.sh` (and `--full` if params/rules changed); if UI or
processor code changed, build the plugin.
