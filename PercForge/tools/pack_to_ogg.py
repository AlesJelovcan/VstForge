#!/usr/bin/env python3
"""Turns built packs (make_packs.py: FLAC + pack.json) into Ogg Vorbis packs, about 3x smaller for the download.
PercForge reads Ogg with JUCE's built-in decoder (registerBasicFormats), so nothing else changes; packs already
installed as FLAC keep working.      python3 pack_to_ogg.py SRC_DIR OUT_DIR [--q 4]
SRC_DIR holds <pack>/pack.json folders (Lite or Full); each becomes OUT_DIR/<pack>/ and OUT_DIR/PercForge-<pack>.zip.
Quality: 4 (~128 kb/s) is close to transparent on drums; cymbals are where to listen first. 3 saves another ~20 %."""
import json, os, shutil, subprocess, sys, zipfile
import numpy as np
from concurrent.futures import ThreadPoolExecutor

args = [a for a in sys.argv[1:] if not a.startswith("--")]
q = sys.argv[sys.argv.index("--q") + 1] if "--q" in sys.argv else "4"
if "--q" in sys.argv: args.remove(q)
src, out = args[0], args[1]

def encode(job):
    a, b = job
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", a, "-c:a", "libvorbis", "-q:a", q, b], check=True)

def decode(path):
    raw = subprocess.run(["ffmpeg", "-v", "error", "-i", path, "-f", "f32le", "-ac", "2", "-"], capture_output=True, check=True).stdout
    return np.frombuffer(raw, dtype=np.float32).reshape(-1, 2)

def add_peaks(v, d):
    # each hit gets the original recording's peak (max |L|, |R|; a Full pack's mic files summed, as they play by
    # default): the plugin levels kits by it, so an Ogg pack plays at the same level as the FLAC one
    if isinstance(v, list):
        for x in v: add_peaks(x, d)
    elif isinstance(v, dict):
        files = [v["file"]] if isinstance(v.get("file"), str) else list(v["files"].values()) if isinstance(v.get("files"), dict) else []
        if files:
            xs = [decode(os.path.join(d, f)) for f in files]
            n = max(len(x) for x in xs)
            mix = np.zeros((n, 2), np.float32)
            for x in xs: mix[:len(x)] += x
            v["peak"] = round(float(np.abs(mix).max()), 5)
        else:
            for x in v.values(): add_peaks(x, d)

def ogg_names(v):
    # every "x.flac" in pack.json (zones, mic groups...) becomes "x.ogg"
    if isinstance(v, dict): return {k: ogg_names(x) for k, x in v.items()}
    if isinstance(v, list): return [ogg_names(x) for x in v]
    if isinstance(v, str) and v.endswith(".flac"): return v[:-5] + ".ogg"
    return v

for name in sorted(os.listdir(src)):
    d = os.path.join(src, name)
    if not os.path.exists(os.path.join(d, "pack.json")): continue
    o = os.path.join(out, name)
    os.makedirs(o, exist_ok=True)
    jobs = []
    for f in sorted(os.listdir(d)):
        if f.endswith(".flac"): jobs.append((os.path.join(d, f), os.path.join(o, f[:-5] + ".ogg")))
        elif f != "pack.json": shutil.copy (os.path.join(d, f), o)
    with ThreadPoolExecutor(os.cpu_count() or 2) as ex: list(ex.map(encode, jobs))
    meta = json.load(open(os.path.join(d, "pack.json")))
    add_peaks(meta.get("pieces", []), d)
    meta = ogg_names(meta)
    json.dump(meta, open(os.path.join(o, "pack.json"), "w"), indent=1)
    zpath = os.path.join(out, f"PercForge-{name}.zip")
    with zipfile.ZipFile(zpath, "w", zipfile.ZIP_STORED) as z:   # Ogg is compressed already
        for f in sorted(os.listdir(o)): z.write(os.path.join(o, f), f)
    print(f"{name}: {len(jobs)} files, {os.path.getsize(zpath) / 1e6:.0f} MB")
