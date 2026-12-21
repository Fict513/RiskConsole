"""Verify packaged frame counts, video quality, decoded score lengths and signal alignment."""
from concurrent.futures import ThreadPoolExecutor
import json
import math
import os
import re
from pathlib import Path
import subprocess

import numpy as np
from media import COMMANDERS, portrait_folder, rows

root = Path(__file__).resolve().parents[1]
www = root / "build/mobile/www"
media = root / "build/media"
ffmpeg = os.environ.get("FFMPEG", "ffmpeg")
data = json.loads((www / "library.js").read_text(encoding="utf8").split("=", 1)[1].strip()[:-1])


def run(*args):
    return subprocess.check_output([ffmpeg, "-nostdin", "-loglevel", "error", "-xerror", *args])


def check_clip(pair):
    src, dst, audio = pair
    def digest(path):
        return run("-i", path, "-map", "0:v:0", "-c:v", "copy", "-f", "hash", "-")
    if dst.name.startswith("portrait_"):
        assert digest(src) == digest(dst), src
        quality = 1.
    else:
        # Count both inputs independently. SSIM alone would repeat a missing last frame.
        def count(path):
            frames = run("-threads", "2", "-i", path, "-an", "-vf", "scale=2:2", "-pix_fmt", "gray",
                         "-fps_mode", "passthrough", "-f", "rawvideo", "-")
            return len(frames) // 4
        assert count(src) == count(dst), dst
        report = subprocess.check_output([ffmpeg, "-nostdin", "-xerror", "-threads", "2", "-i", src,
            "-threads", "2", "-i", dst, "-filter_complex_threads", "2", "-filter_complex", "[0:v][1:v]ssim",
            "-an", "-f", "null", "-"], stderr=subprocess.STDOUT)
        quality = float(re.search(rb"All:([0-9.]+)", report)[1])
        assert quality > .94, (dst, quality)
    if audio:
        samples = run("-i", dst, "-map", "0:a:0", "-ac", "1", "-ar", "8000", "-f", "s16le", "-")
        assert np.max(np.abs(np.frombuffer(samples, dtype="<i2"))) > 10, dst
    return quality


pairs = [(media / "clips" / (name + ".mp4"), www / f"film_{name}.mp4", item["audio"])
         for name, item in data["films"].items()]
assert len(pairs) == 236
for index in data["portraits"]:
    source = portrait_folder(root, COMMANDERS[int(index)])
    for stem, count, _, _, event in rows(source / "clips.txt"):
        if stem not in ("selection", "idle"):
            continue
        target = www / f"portrait_{index}_{stem}.mp4"
        frames = run("-i", target, "-map", "0:v:0", "-vf", "scale=2:2", "-pix_fmt", "gray",
                     "-f", "rawvideo", "-")
        assert len(frames) == 4 * int(count)
        pairs.append((source / "clips" / (stem + ".mp4"), target, event == "headset"))
with ThreadPoolExecutor(max_workers=4) as pool:
    quality = list(pool.map(check_clip, pairs))
voices = [www / f"voice_{name}.m4a" for name, info in data["films"].items() if info.get("voice")]
assert len(voices) == 15
for voice in voices:
    pcm = run("-i", voice, "-ac", "1", "-ar", "8000", "-f", "s16le", "-")
    assert np.max(np.abs(np.frombuffer(pcm, dtype="<i2"))) > 10, voice
print(f"PASS {len(pairs)} videos (min SSIM {min(quality):.4f}), {len(voices)} dialogue stems, {sum(p[2] for p in pairs)} decoded mixes")
seen = set()
with (media / "score.pcm").open("rb") as bank:
    for cue, take, key, offset, count in rows(media / "score.txt"):
        assert data["score"][cue][int(take)] == key
        if key in seen:
            continue
        seen.add(key)
        bank.seek(int(offset))
        ref = np.frombuffer(bank.read(4*int(count)), dtype="<i2")
        samples = run("-i", www / f"score_{key}.m4a", "-f", "s16le", "-")
        audio = np.frombuffer(samples, dtype="<i2")
        assert len(ref) <= len(audio) < len(ref)+2048, cue
        for channel in (0, 1):
            r = np.corrcoef(ref[channel::80], audio[channel:len(ref):80])[0, 1]
            assert math.isfinite(r) and r > .98, (cue, r)
print(f"PASS {len(seen)} full stereo recordings, both channels aligned")
