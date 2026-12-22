"""Static archive checks. These do not compile the Xcode project."""
import plistlib
import sys
import re
from pathlib import Path
from zipfile import ZipFile, ZIP_STORED

root = Path(__file__).resolve().parent.parent / "build/mobile"
filename = "RiskConsole-0.5-Android.apk" if "--release" in sys.argv else "RiskConsole-debug.apk"
assert (root / filename).stat().st_size < 500_000_000, "Android package exceeds 500 MB"
with ZipFile(root / filename) as apk, ZipFile(root / "RiskConsole-iOS.zip") as ios:
    assert apk.testzip() is None and ios.testzip() is None
    assert {"AndroidManifest.xml", "classes.dex"} <= set(apk.namelist())
    assert {"main.m", "Info.plist", "RiskConsole.xcodeproj/project.pbxproj"} <= set(ios.namelist())
    info = plistlib.loads(ios.read("Info.plist"))
    assert info["CFBundleName"] == "RiskConsole"
    assert info["CFBundleShortVersionString"] == "0.5" and info["CFBundleVersion"] == "5"
    assert {"testflight.sh", "Assets.xcassets/AppIcon.appiconset/Store.png"} <= set(ios.namelist())
    assert b"\r" not in ios.read("testflight.sh")
    assert plistlib.loads(ios.read("PrivacyInfo.xcprivacy"))["NSPrivacyTracking"] is False
    scenes = info["UIApplicationSceneManifest"]["UISceneConfigurations"]
    delegate = scenes["UIWindowSceneSessionRoleApplication"][0]["UISceneDelegateClassName"]
    assert "@implementation " + delegate in ios.read("main.m").decode()
    project = ios.read("RiskConsole.xcodeproj/project.pbxproj").decode()
    assert 'path = "www";' in project and "../" not in project
    assert "AVFoundation.framework" in project and "WebKit.framework" in project
    definitions = re.findall(r"([A-F0-9]{24}) = \{", project)
    assert len(definitions) == len(set(definitions))
    assert set(definitions) == set(re.findall(r"\b[A-F0-9]{24}\b", project))
    assert project.count("{") == project.count("}") and project.count("(") == project.count(")")
    files = {p.name for p in (root / "www").iterdir() if p.is_file()}
    assert {"portraits.js", "ink.js", "operations.js"} <= files
    assert {"index.html", "risk.js", "maps.js", "effects.js", "style.css", "board.js", "game.js",
            "city.js", "library.js", "media.js", "portrait_5_idle.mp4", "portrait_5_selection.mp4"} <= files
    assert sum(name.startswith("cue_") for name in files) == 4
    assert sum(name.startswith("film_") for name in files) == 236
    assert sum(name.startswith("voice_") for name in files) == 15
    assert sum(name.startswith("score_") for name in files) == 10
    assert sum(name.startswith("city_") for name in files) == 14
    assert sum(name.startswith("card") for name in files) == 15
    assert sum(name.startswith("radio_") for name in files) == 60
    for name in files:
        if name.endswith((".mp4", ".m4a")):
            assert apk.getinfo("assets/" + name).compress_type == ZIP_STORED, name
        data = (root / "www" / name).read_bytes()
        assert data and apk.read("assets/" + name) == data == ios.read("www/" + name), name
    print(f"PASS archives, plist, Xcode references, {len(files)} identical game files")
