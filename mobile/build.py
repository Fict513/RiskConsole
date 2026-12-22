"""Build the offline client, then optionally package it for Android or Xcode."""
import argparse
import base64
import io
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import wave
from zipfile import ZipFile, ZIP_DEFLATED, ZIP_STORED

import city
import media

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
OUT = ROOT / "build/mobile"
WWW = OUT / "www"
SDK = Path(os.environ.get("RISK_MOBILE_SDK", OUT / "sdk"))


def run(*cmd):
    subprocess.run([str(x) for x in cmd], check=True, cwd=ROOT)


def engine():
    run(sys.executable, "-B", ROOT / "tools/expansion.py")
    run(sys.executable, "-B", HERE / "core/generate.py")
    # Also support an unpacked Windows Emscripten release in the build tree.
    local = SDK / "install/emscripten/em++.py"
    if local.exists() and not os.environ.get("EM_CONFIG"):
        conf = SDK / ".emscripten"
        base = local.parent.parent
        conf.write_text(f"LLVM_ROOT = {str(base / 'bin')!r}\nBINARYEN_ROOT = {str(base)!r}\n"
                        f"NODE_JS = {shutil.which('node')!r}\n", encoding="utf8")
        os.environ["EM_CONFIG"] = str(conf)
        compiler = [sys.executable, local]
    else:
        compiler = [sys.executable, local] if local.exists() else [shutil.which("em++") or "em++"]
    api = ["begin", "portable", "week", "preset", "start", "play", "state", "restore", "catalog", "hint", "forecast"]
    run(*compiler, "-std=c++17", "-DRISK_MOBILE", "-Inative", "-Ibuild/mobile",
        "-O2", "-fexceptions", "mobile/core/bridge.cpp", "native/match.cpp",
        "native/orders.cpp", "native/strategy.cpp", "native/campaign.cpp",
        "--no-entry", "-sMODULARIZE", "-sEXPORT_NAME=createRisk", "-sSINGLE_FILE",
        "-sALLOW_MEMORY_GROWTH", "-sSTACK_SIZE=1048576", "-sENVIRONMENT=web,node",
        "-sEXPORTED_FUNCTIONS=" + ",".join("_rc_" + k for k in api),
        "-sEXPORTED_RUNTIME_METHODS=ccall", "-o", WWW / "risk.js")


def sound_effects():
    # Short interactive effects are separate from streamed music and film tracks.
    media = ROOT / "build/media"
    wanted = {"UI_Map_SelectDeploy", "UI_Button_EndPhase", "Battle_Tank_Fire", "Toast_TownHall"}
    effects = {}
    if (media / "sound.txt").exists() and (media / "sound.pcm").exists():
        with (media / "sound.pcm").open("rb") as pcm:
            for line in (media / "sound.txt").read_text(encoding="utf8").splitlines():
                fields = line.split()
                if len(fields) != 9 or not fields[0].startswith("0/"):
                    continue
                key = fields[0][2:]
                if key not in wanted or key in effects or fields[1] != "0":
                    continue
                offset, size, rate, channels = map(int, fields[4:8])
                if offset < 0 or not 0 < size <= 1000000 or channels not in (1, 2):
                    raise ValueError(f"Invalid cue {key}")
                pcm.seek(offset)
                samples = pcm.read(size)
                if len(samples) != size:
                    raise ValueError(f"Incomplete cue {key}")
                buf = io.BytesIO()
                with wave.open(buf, "wb") as wav:
                    wav.setparams((channels, 2, rate, 0, "NONE", ""))
                    wav.writeframes(samples)
                (WWW / f"cue_{key}.wav").write_bytes(buf.getvalue())
                effects[key] = base64.b64encode(buf.getvalue()).decode("ascii")
    (WWW / "effects.js").write_text("const effects=" + json.dumps(effects) + ";\n", encoding="ascii")


def assets():
    city.build(ROOT, WWW)
    media.build(ROOT, WWW)
    sound_effects()
    boards = ROOT / "build/boards"
    art = boards / "art"
    maps = json.loads((boards / "boards.json").read_text(encoding="utf-8-sig"))
    for board in maps:
        if board["city"] == "Port Meridian":
            board.pop("experimental", None)
    (WWW / "maps.js").write_text("const maps=" + json.dumps(maps, separators=(",", ":")) + ";\n",
                                  encoding="utf8")
    for board in maps:
        if board.get("art"):
            name = f"pic{board['art']}.png"
            shutil.copyfile(art / name, WWW / name)
    for i, name in enumerate(("Brin", "Chen", "Ross", "Brook", "Weller",
                              "vale", "rojas", "venn", "okoro", "kade")):
        folder = art if i < 5 else ROOT / "build/commanders"
        shutil.copyfile(folder / (name + ".png"), WWW / f"card{i}.png")
    shutil.copyfile(ROOT / "assets/commanders/vale-ink.png", WWW / "vale-ink.png")
    for i in range(10,15):
        shutil.copyfile(ROOT / f"build/commanders/card{i}.png", WWW / f"card{i}.png")
    for path in (ROOT / "build/commanders/voice").glob("*.wav"):
        shutil.copyfile(path, WWW / ("radio_"+path.name))
    # A data URL keeps the WebGL texture origin-clean under WKWebView file URLs.
    atlas = base64.b64encode((ROOT / "assets/commanders-ink.png").read_bytes()).decode("ascii")
    extra = base64.b64encode((ROOT / "assets/expedition/atlas.png").read_bytes()).decode("ascii")
    (WWW / "ink.js").write_text("const inkURL='data:image/png;base64," + atlas +
                                "', expeditionURL='data:image/png;base64," + extra + "';\n", encoding="ascii")
    for path in (HERE / "web").iterdir():
        if path.is_file():
            shutil.copyfile(path, WWW / path.name)


def android(release=False):
    # A single Activity with no Maven dependencies. Use stock Android SDK tools.
    sdk = Path(os.environ.get("ANDROID_HOME", SDK))
    jar = sdk / "platforms/android-35/android.jar"
    if sdk == SDK:
        jar = SDK / "android-35/android.jar"
    tools = Path(os.environ.get("ANDROID_BUILD_TOOLS", sdk / "build-tools/35.0.0"))
    if sdk == SDK:
        tools = SDK / "android-15"
    java = Path(os.environ["JAVA_HOME"]) / "bin"
    src = HERE / "android"
    key = Path(os.environ["RISK_KEYSTORE"]).resolve() if release else OUT / "debug.keystore"
    apk = OUT / ("RiskConsole-0.5-Android.apk" if release else "RiskConsole-debug.apk")
    if release and (not key.is_file() or not os.environ.get("RISK_STORE_PASS")):
        raise ValueError("Release signing requires an existing keystore and RISK_STORE_PASS")
    with tempfile.TemporaryDirectory(dir=OUT) as tmp:
        work = Path(tmp)
        run(tools / "aapt2", "compile", "--dir", src / "res", "-o", work / "resources.zip")
        # Install alongside the 0.2 debug package, which has a different signing identity.
        package = ["--rename-manifest-package", "com.fict513.riskconsole.mobile"] if release else []
        run(tools / "aapt2", "link", "-I", jar, "--manifest", src / "AndroidManifest.xml", *package,
            "-0", "mp4", "-0", "m4a", "-A", WWW, "-o", work / "app.apk", work / "resources.zip")
        run(java / "javac", "--release", "8", "-classpath", jar, "-d", work, src / "Game.java")
        run(java / "java", "-cp", tools / "lib/d8.jar", "com.android.tools.r8.D8",
            "--min-api", 28, "--lib", jar, "--output", work, *work.rglob("*.class"))
        with ZipFile(work / "app.apk", "a", ZIP_DEFLATED) as archive:
            archive.write(work / "classes.dex", "classes.dex")
        run(tools / "zipalign", "-f", 4, work / "app.apk", work / "aligned.apk")
        if not release and not key.exists():
            run(java / "keytool", "-genkeypair", "-keystore", key, "-alias", "androiddebugkey",
                "-storepass", "android", "-keypass", "android", "-keyalg", "RSA", "-keysize", 2048,
                "-validity", 10000, "-dname", "CN=Android Debug,O=Android,C=US")
        signer = [java / "java", "-jar", tools / "lib/apksigner.jar"]
        credentials = ["--ks-pass", "env:RISK_STORE_PASS", "--ks-key-alias", "riskconsole"] if release else ["--ks-pass", "pass:android"]
        run(*signer, "sign", "--ks", key, *credentials, "--out", apk, work / "aligned.apk")
        run(*signer, "verify", "--verbose", "--print-certs", apk)
        run(tools / "aapt2", "dump", "badging", apk)
    print(apk)


def ios():
    target = OUT / "RiskConsole-iOS.zip"
    with ZipFile(target, "w", ZIP_DEFLATED) as archive:
        for path in (HERE / "ios").rglob("*"):
            if path.is_file() and not {"build", "xcuserdata", ".DS_Store", "project.xcworkspace"}.intersection(path.relative_to(HERE / "ios").parts):
                relative = path.relative_to(HERE / "ios")
                if path.name == "project.pbxproj":
                    project = path.read_text(encoding="utf8").replace("../../build/mobile/www", "www")
                    archive.writestr(relative.as_posix(), project)
                elif path.suffix == ".sh":
                    archive.writestr(relative.as_posix(), path.read_text(encoding="utf8"))
                else:
                    archive.write(path, relative)
        for path in WWW.iterdir():
            if path.is_file():
                archive.write(path, "www/" + path.name,
                              ZIP_STORED if path.suffix in (".mp4", ".m4a") else ZIP_DEFLATED)
    print(target)


if __name__ == "__main__":
    args = argparse.ArgumentParser()
    args.add_argument("--android", action="store_true")
    args.add_argument("--release", action="store_true", help="Sign Android with the local release key")
    args.add_argument("--ios", action="store_true")
    args.add_argument("--reuse-engine", action="store_true", help="UI-only iteration")
    flags = args.parse_args()
    if flags.release and not flags.android:
        args.error("--release requires --android")
    WWW.mkdir(exist_ok=True, parents=True)
    if not flags.reuse_engine:
        engine()
    elif not (WWW / "risk.js").is_file():
        args.error("Compile the engine first")
    assets()
    if flags.android:
        android(flags.release)
    if flags.ios:
        ios()
