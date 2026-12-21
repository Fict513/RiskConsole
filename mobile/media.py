"""Pack the staged Windows game recordings for offline native WebViews."""
import concurrent.futures
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

COMMANDERS = ("brin", "chen", "ross", "brook", "weller", "vale", "rojas", "venn", "okoro", "kade")


def rows(path):
    return [s.split() for s in path.read_text(encoding="utf-8-sig").splitlines() if s.strip()]


def encode(target, inputs, args):
    if target.exists() and target.stat().st_size and all(
            f.stat().st_mtime_ns <= target.stat().st_mtime_ns for f in [Path(__file__), *inputs]):
        with target.open("rb") as previous:
            if b"moov" in previous.read(4096):  # All outputs use faststart.
                return
    ffmpeg = os.getenv("FFMPEG") or shutil.which("ffmpeg")
    if not ffmpeg:
        raise RuntimeError("Set FFMPEG to a binary with AAC encoding support.")
    with tempfile.TemporaryDirectory(dir=target.parent.parent) as temp:
        result = Path(temp) / target.name
        subprocess.run([ffmpeg, "-nostdin", "-loglevel", "error", *args,
                        "-movflags", "+faststart", result], check=True)
        result.replace(target)


def pcm(path, offset, size, rate, channels):
    if offset < 0 or size <= 0 or offset + size > path.stat().st_size or channels not in (1, 2):
        raise ValueError("Invalid audio segment")
    # trim by sample count, avoiding rounding and timestamps from a previous cue
    return ["-f", "s16le", "-ar", str(rate), "-ac", str(channels), "-skip_initial_bytes", str(offset),
            "-t", f"{size/(2*channels*rate):.9f}", "-i", path]


def music(folder, www):
    index, bank = folder / "score.txt", folder / "score.pcm"
    states, recordings = {}, {}
    for cue, take, key, start, frames in rows(index):
        start, frames = int(start), int(frames)
        if int(take) != len(states.setdefault(cue, [])) or not key.isdigit():
            raise ValueError("Invalid score index")
        states[cue].append(key)
        if key in recordings and recordings[key] != (start, frames):
            raise ValueError("Inconsistent repeated music cue")
        recordings[key] = (start, frames)
    if len(recordings) != 10 or sum(n for _, n in recordings.values()) != 78133321:
        raise ValueError("Incomplete desktop score")
    for key, (start, frames) in recordings.items():
        encode(www / f"score_{key}.m4a", [index, bank], [
            *pcm(bank, start, 4*frames, 48000, 2), "-af", f"atrim=end_sample={frames}",
            "-c:a", "aac", "-b:a", "192k"])
    return states, {key: frames for key, (_, frames) in recordings.items()}


def film_audio(stem, event):
    if event != "-":
        return "0/" + event
    prefix, _, suffix = stem.partition("_")
    if prefix == "welcome":
        return "1/Welcome" + ("NY" if suffix == "NewYork" else suffix) + "_01"
    if prefix == "objective":
        return f"1/Objective_DominationC{suffix}_01"
    if prefix == "victory":
        return "1/PlayerVictory_Dom_" + suffix
    if prefix == "defeat":
        return "1/PlayerDefeat_" + suffix
    if prefix == "hall":
        return "0/Toast_TownHall"
    return None


def films(folder, www):
    index, bank, sounds = folder / "clips.txt", folder / "sound.pcm", folder / "sound.txt"
    events = {}
    for key, layer, delay, voice, offset, size, rate, channels, peak in rows(sounds):
        events.setdefault(key, {}).setdefault(layer, tuple(map(int, (delay, voice, offset, size, rate, channels))))
    captions = dict(line.split("\t", 1) for line in (folder / "captions.tsv").read_text(
        encoding="utf-8-sig").splitlines() if "\t" in line)

    def mux(row):
        stem, frames, num, den, event = row
        if not re.fullmatch("[A-Za-z0-9_]+", stem):
            raise ValueError(stem)
        duration = int(frames) * int(den) / int(num)
        src = folder / "clips" / (stem + ".mp4")
        dest = www / ("film_" + stem + ".mp4")
        key = film_audio(stem, event)
        layers = list(events[key].values()) if key else []
        args = ["-i", src]
        filters = []
        inputs = []
        for i, (delay, voice, offset, size, rate, channels) in enumerate(layers):
            if voice:
                # A separate synchronized player lets players set speech volume independently.
                encode(www / ("voice_" + stem + ".m4a"), [bank, sounds, index], [
                    *pcm(bank, offset, size, rate, channels),
                    "-af", f"atrim=end_sample={size//(channels*2)},adelay={delay}:all=1,atrim=duration={duration:.8f}",
                    "-c:a", "aac", "-b:a", "96k"])
                continue
            inputs.append(i)
            args += pcm(bank, offset, size, rate, channels)
            gain = 0.38 if key.startswith("1/") else 0.45
            filters.append(f"[{len(inputs)}:a]atrim=end_sample={size//(channels*2)},"
                           f"adelay={delay}:all=1,volume={gain}[s{i}]")
        if inputs:
            mix = "".join(f"[s{i}]" for i in inputs)
            filters.append(f"{mix}amix=inputs={len(inputs)}:normalize=0,atrim=duration={duration:.8f}[mix]")
            args += ["-filter_complex", ";".join(filters), "-map", "[mix]", "-c:a", "aac", "-b:a", "112k"]
        # Keep source geometry, frame timestamps and duration, including the short phase loops.
        encode(dest, [src, index, sounds, bank], [*args, "-map", "0:v:0", "-c:v", "libx264",
            "-crf", "23", "-preset", "medium", "-threads", "3", "-fps_mode", "passthrough"])
        speech = [(d, d+1000*s/(r*c*2)) for d, v, _, s, r, c in layers if v]
        info = {"frames": int(frames), "duration": duration, "audio": bool(inputs)}
        if speech:
            info.update(voice=True, text=captions.get(key[2:], ""), start=min(s[0] for s in speech)/1000,
                        end=max(s[1] for s in speech)/1000)
        return stem, info

    with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:
        clips = dict(pool.map(mux, rows(index)))
    if len(clips) != 236:
        raise ValueError("Incomplete cinematic index")
    return clips


def portrait_folder(root, key):
    # The mobile preview pins Vale's newer gesture, idle loop and headset cue.
    folder = root / "mobile/commanders" / key
    return folder if folder.is_dir() else root / "assets/commanders" / key


def portraits(root, www):
    result = {}
    for i, key in enumerate(COMMANDERS):
        folder = portrait_folder(root, key)
        index = folder / "clips.txt"
        if not index.exists():
            continue
        clips = {}
        for stem, frames, num, den, event in rows(index):
            if stem not in ("selection", "idle"):
                continue
            src = folder / "clips" / (stem + ".mp4")
            args = ["-i", src, "-map", "0:v:0", "-c:v", "copy"]
            inputs = [src, index]
            if event == "headset":
                chirp = folder / "headset.pcm"
                inputs.append(chirp)
                delay = round(24000*4*int(den)/int(num))
                args = ["-i", src, "-f", "s16le", "-ar", "24000", "-ac", "1", "-i", chirp,
                        "-map", "0:v:0", "-map", "1:a:0", "-c:v", "copy", "-c:a", "aac",
                        "-af", f"adelay={delay}S:all=1,volume=0.42"]
            encode(www / f"portrait_{i}_{stem}.mp4", inputs, args)
            clips[stem] = int(frames)
        if set(clips) != {"selection", "idle"}:
            raise ValueError(f"Incomplete animation for {key}")
        result[i] = clips
    return result


def build(root, www):
    folder = root / "build/media"
    www.mkdir(exist_ok=True, parents=True)
    with concurrent.futures.ThreadPoolExecutor(max_workers=2) as pool:
        songs = pool.submit(music, folder, www)
        animations = portraits(root, www)
        movies = films(folder, www)
        score, frames = songs.result()
    data = dict(score=score, frames=frames, films=movies, portraits=animations)
    (www / "library.js").write_text("const library=" + json.dumps(data, separators=(",", ":")) + ";\n",
                                    encoding="utf8")
    print(f"Packaged {len(frames)} recordings, {len(movies)} films and {len(animations)} animated commanders")


if __name__ == "__main__":
    root = Path(__file__).resolve().parents[1]
    build(root, root / "build/mobile/www")
