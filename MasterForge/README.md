# MasterForge: mastering suite (VST3 / AU / LV2 / standalone)

![MasterForge](../docs/screenshots/masterforge.jpg)

Put it last on your master bus. Signal flow, each module with its own **ON** switch:

**Input → EQ → Dynamics (3 bands) → Width (same 3 bands) → Saturation + Air → Limiter → Output**

Pick a starting point from the menu at the top (Clean Start, Gentle Polish, Loud Pop, Rock Punch, Metal Wall,
Hip-Hop Low End, Club Electronic, Acoustic & Jazz, Warm Lo-fi, Spoken Word), then adjust to taste.

## The modules
- **EQ:** low cut, low shelf, two bells, high shelf. Drag the dots on the spectrum (scroll on a bell to make it wider
  or narrower, double-click a dot to reset it), or use the knobs.
- **Dynamics:** three bands, split where the dashed lines are (drag them). Each band has its own threshold, ratio and
  makeup. Attack and release are shared. The blue bars show how much each band is turned down. **Solo** lets you hear
  one band alone.
- **Width:** stereo width per band (0 % = mono, 100 % = unchanged, 200 % = extra wide). **Mono Bass** makes everything
  below the chosen frequency mono, which keeps kick and bass solid on club systems and vinyl.
- **Saturation:** **Drive** rounds off peaks like tape (quiet parts keep their level), **Mix** blends it in.
  **Air** adds sheen above **Air Freq**. Runs 4x oversampled, so even heavy drive stays clean.
- **Limiter:** **Push** drives into it (this makes the song louder), **Ceiling** is the highest level that gets out,
  **Release** sets how fast it lets go. **True peak** also catches the peaks between samples, so the file stays under
  the ceiling after MP3/streaming conversion. Leave it on.

## The meters (right)
- **LUFS short-term** (big number), **integrated** (the whole song since you pressed play or **Reset**), **momentary**.
  Streaming services turn everything to about -14 LUFS integrated, so going much louder only costs dynamics.
- **True peak (highest)** turns red if it ever goes over the ceiling.
- **Louder than the original:** how much louder the result is than what came in.
- **Stereo correlation:** right = mono-safe, left of the centre line = parts cancel out in mono.

## Compare at same loudness
Louder always sounds "better" at first. This button plays your original mix, turned up to the same loudness as the
result, so you can judge whether the processing really helps.

## Look
Same hardware look as VoxChain: metal knobs, LED buttons, LCD windows and needle VU meters. The painting behind the
rack is built in from `MasterForge/art/` (the first picture there). Put a different picture there and rebuild to
change it; with no picture a night sky is drawn.

## A plugin of your own (+ Plug-in)
**+ Plug-in** (top right) loads any VST3 into MasterForge: tape, an outboard compressor, TONE3000 with a capture.
Its window opens when it loads. Click the button again to open it, move it, turn it off, swap or remove it. It sits
**before** MasterForge by default, so the limiter still guards the ceiling; **after** puts it last (then nothing guards
the ceiling). Saved with the project; its latency is added to MasterForge's and reported to the host. Works in the
**VST3** MasterForge only (hosting plugins inside an LV2 can hang when the project closes).

## Latency
About 3.6 ms (oversampling + the limiter looking ahead). It is the same whatever is switched on, and the plugin
reports it to the host, so REAPER keeps everything in time.

## Tests
`MasterForge/tests/run.sh` checks the engine (levels, latency, true-peak ceiling, the EBU loudness test cases,
dynamics, width, no memory allocation while playing, every preset). `run.sh --render [your_mix.wav]` renders every
preset into `tests/renders` and measures clicks while knobs move and aliasing from the saturation.
