"""Package the native x64 executable and the local assets it loads at runtime."""

import argparse
import ctypes
from dataclasses import dataclass
import json
import subprocess
import tempfile
import zipfile
from pathlib import Path


@dataclass(frozen=True)
class Edition:
    exe: str
    archive: str
    label: str


def edition_args(parser):
    parser.add_argument("--build", type=Path, default=Path("build"))
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--3d", dest="side_by_side", action="store_true")
    group.add_argument("--remaster", action="store_true")
    group.add_argument("--candidate", action="store_true")
    group.add_argument("--release", action="store_true")
    group.add_argument("--commander", action="store_true")
    group.add_argument("--streets", action="store_true")
    group.add_argument("--field", action="store_true")
    group.add_argument("--light", action="store_true")
    group.add_argument("--pace", action="store_true")
    group.add_argument("--focus", action="store_true")


def edition(args):
    if getattr(args, "focus", False):
        return Edition("RiskConsole-1.7.exe", "RiskConsole-1.7-Windows-x64.zip", "1.7")
    if getattr(args, "pace", False):
        return Edition("RiskConsole-1.4.exe", "RiskConsole-1.4-Windows-x64.zip", "1.4")
    if getattr(args, "light", False):
        return Edition("RiskConsole-1.3.exe", "RiskConsole-1.3-Windows-x64.zip", "1.3")
    if getattr(args, "field", False):
        return Edition("RiskConsole-1.2.exe", "RiskConsole-1.2-Windows-x64.zip", "1.2")
    if getattr(args, "streets", False):
        return Edition("RiskConsole-1.1-Streets.exe", "RiskConsole-1.1-Streets-Windows-x64.zip", "1.1")
    if args.commander:
        return Edition("RiskConsole-1.1.exe", "RiskConsole-1.1-Windows-x64.zip", "1.1")
    if args.candidate:
        return Edition("RiskConsole-0.99.exe", "RiskConsole-0.99-Windows-x64.zip", "0.99 RC")
    if args.release:
        return Edition("RiskConsole-1.0.exe", "RiskConsole-1.0-Windows-x64.zip", "1.0")
    name = "RiskConsole-Remaster" if args.remaster else "RiskConsole-3D" if args.side_by_side else "RiskConsole"
    return Edition(name+".exe", "RiskConsole-Windows-x64.zip", "0.99 RC")


def check_stamp(path, label):
    version = ctypes.windll.version
    length = version.GetFileVersionInfoSizeW(str(path), None)
    data = ctypes.create_string_buffer(length)
    if not length or not version.GetFileVersionInfoW(str(path), 0, length, data):
        raise ValueError(f"Missing Windows version resource in {path}")
    def field(key):
        value = ctypes.c_void_p()
        count = ctypes.c_uint()
        if not version.VerQueryValueW(data, key, ctypes.byref(value), ctypes.byref(count)):
            raise ValueError(f"Missing version field {key}")
        return value
    fixed = ctypes.cast(field("\\"), ctypes.POINTER(ctypes.c_uint32))
    prerelease = bool(fixed[7] & 2)
    stamp = ctypes.wstring_at(field(r"\StringFileInfo\040904b0\ProductVersion"))
    file_version = ctypes.wstring_at(field(r"\StringFileInfo\040904b0\FileVersion"))
    base = label.split()[0].split("-")[0]
    expected = base + ".0.0"
    major, minor = map(int, base.split("."))
    expected_numbers = (major << 16 | minor, 0)
    file_numbers = (fixed[2], fixed[3])
    product_numbers = (fixed[4], fixed[5])
    expected_prerelease = label.endswith(" RC") or "-rc" in label
    if (stamp != label or prerelease != expected_prerelease or file_version != expected
            or file_numbers != expected_numbers or product_numbers != expected_numbers):
        raise ValueError(f"Unexpected build {stamp} ({file_version}, prerelease {prerelease}) in {path}")


def guide(label):
    header, rest = Path("assets/Quick start.txt").read_bytes().split(b"\n", 1)
    prefix = b"RISK URBAN ASSAULT  |  Windows x64  |  "
    if not header.startswith(prefix) or header[len(prefix):].strip() not in (b"1.0", b"0.99 RC"):
        raise ValueError("Check the quick-start edition header")
    newline = b"\r\n" if header.endswith(b"\r") else b"\n"
    if label in ("1.1", "1.2", "1.3", "1.4", "1.7"):
        rest += newline.join((b"", b"Commander scenes", b"",
                              b"Select a district and open Menu (F2), then Presentation and Commander",
                              b"scenes. Choose DomCommander for the nuclear explosion or Brin for the",
                              b"full orbital sequence. Esc ends the preview and restores your view.",
                              b"Reduced motion suppresses automatic scenes during play.", b""))
    if label in ("1.2", "1.3", "1.4", "1.7"):
        rest = rest.replace(b"Faction leaders occupy the top row and field commanders the bottom row.",
                            b"Switch between Leaders and Field team with Left, Right or Tab.")
        rest += newline.join((b"", b"Player setup and trading", b"",
                              b"In Player setup, use + or - for the seat count. Click a role to",
                              b"change the local lineup. Choose a human seat to edit its commander.",
                              b"Space applies the lineup. Esc discards the pending changes.",
                              b"During Draft, open Star trading for troops, facilities or a rehire.",
                              b"", b"Street battles", b"",
                              b"Use F2, then Presentation and Street battle in the city browser for a",
                              (b"5 vs 3" if label in ("1.4","1.7") else b"50 vs 30") +
                              b" demonstration. Press Esc to exit. In a 3D game, zoom with the",
                              b"wheel or point at a district and press Z to see its garrison.",
                              b"F3 toggles the close-up camera for your attacks. Esc exits a close-up.",
                              *((
                                  b"Each troop has one soldier. Vehicles serve as support. When five or",
                                  b"more troops attack on foot, one soldier charges. Each loss leaves",
                                  b"one mark. A damaging six slows the fall animation. The effects",
                              ) if label in ("1.4","1.7") else (
                                  b"Each troop has ten figures. When a stack of five or more attacks, ten",
                                  b"figures charge. A damaging six slows the fall animation. The effects",
                              )),
                              b"leave the dice and orders unchanged. Reduced motion skips the action.", b""))
    if label in ("1.3", "1.4", "1.7"):
        start = rest.index(b"Lighting > Graphics presets")
        end = rest.index(b"Presentation > Reduced motion", start)
        presets = newline.join((
            b"Press F2 and choose Lighting > Graphics presets.",
            b"  Performance keeps shadows simple for faster play.",
            b"  Quality adds explosion lighting and, on supported hardware,",
            b"  ray-traced soft shadows. Try Quality first at 2560 x 1440.",
            b"  Cinematic adds wet street reflections and higher lighting detail.",
            b"",
            b"Under Lighting you can change DXR soft shadows, Explosion lighting,",
            b"Wet street reflections and Cinematic lighting detail independently.",
            b"Try wet streets in clear weather or combine them with rain. Choose",
            b"Options > 60 fps limit to cap the frame rate. If play feels uneven,",
            b"try Performance or lower the Anti-aliasing setting.",
            b"",
            b"Lighting > Weather adds moving water, light rain or heavy rain.",
            b"Clear skies and still water are the default.",
            b""))
        if label in ("1.4","1.7"):
            presets=presets.replace(b"try Performance or lower the Anti-aliasing setting.",
                                    b"check your V-Sync and frame limit settings under Options.")
        rest = rest[:start] + presets + rest[end:]
    if label=="1.7":
        rest=rest.replace(b"all ten commanders",b"all fifteen commanders")
        rest=rest.replace(b"the five cities",b"the twelve missions").replace(
            b"at 3, Paris at 6 and Hamburg at 10. Replay any unlocked city for more.",
            newline.join((b"at 3, Paris at 6, Hamburg at 10, Port Meridian at 12 and the return to",
                          b"London at 15. Oslo, Tokyo and Dubai open at 18, 21 and 24 medals.",
                          b"Revisit Oslo at 27 and Tokyo at 30. Earn up to 60 medals.")))
        rest=rest.replace(b"checkpoint in each city",b"checkpoint in each mission").replace(
            b"city's checkpoint",b"mission's checkpoint")
        rest=rest.replace(b"Aggressive or Mixed personality setting separately under Opponent presets.",
            newline.join((b"Aggressive, Opportunistic, Strategic or Mixed personality setting",
                          b"separately under Opponent presets.")))
        start=rest.index(b"On your turn, click IRIS advice")
        end=rest.index(b"Controls and accessibility",start)
        rest=rest[:start]+newline.join((
            b"IRIS marks the next suggested district in mint or lights up an action",
            b"in gold. Click the IRIS strip, press G or tap RB to focus it. Confirm",
            b"with Enter or A. Check the deployment amount or dice before confirming.",
            b"A mint arrow points to a suggestion outside the current view.",
            b"",
            b"The next player gets a fitted 3D overview. Press a district to zoom",
            b"back into the city and perform the usual selection or order. Home or",
            b"the left stick button fits the map. Pan or rotate to take control.",
            b"",b""))+rest[end:]
        start=rest.index(b"On an XInput controller")
        end=rest.index(b"Windows file pickers",start)
        rest=rest[:start]+newline.join((
            b"On an XInput controller, Start opens the menu. Use the D-pad to move",
            b"between districts and actions. Hold a direction to repeat. A confirms.",
            b"B leaves a close-up, backs out of a menu or cancels the selection.",
            b"X switches between the map and actions. Y advances a completed phase.",
            b"Hold X and press Left or Right to cycle every district. RB focuses IRIS.",
            b"LB arms a commander power when available. Use Actions for ceasefires.",
            b"Left stick pans, right stick orbits and triggers zoom. Press the left",
            b"stick for the overview or the right for 2D/3D. In menus the left stick",
            b"also navigates. Back saves in a match or resumes from the browser.",
            b"On the city screen LB and RB change city and Y opens commanders.",
            b"During an AI turn either shoulder button changes the playback speed.",
            b""))+rest[end:]
        rest=rest.replace(b"F3 toggles the close-up camera for your attacks. Esc exits a close-up.",
                          b"F3 toggles automatic battle tracking. Esc or B leaves a close-up.")
        rest+=newline.join((b"",b"New in 1.7",b"",
            b"Expedition sets a starting district and bonuses, enables fog of war,",
            b"opens weekly operations and transfers saves. Copy a new match code",
            b"to mobile Play more > Transfer a save. Use Host LAN table for a",
            b"two-player match on a trusted private network (unencrypted).",
            b"Select one of 15 commanders. Win 1, 5 or 15 matches for a frame.",
            b"Set the camera pace under Presentation. Mark [ and ] during replay,",
            b"preview the interval and press E to export silent 720p video.",b"",
            b"Also available",b"",
            b"Match > Skirmish presets starts a duel for two halls, ten rounds of",
            b"Survival or a four-faction Domination match. Daily challenge uses one",
            b"offline deal per UTC date, including city, commander and AI settings.",
            b"F4 opens local achievements and the current match or replay report.",
            b"The graph tracks districts held. Dice include attack and defence rolls.",
            b"",
            b"Use F3 for battle tracking. Presentation > Slow motion in battles",
            b"slows upcoming encounters. Reduced motion disables automatic shots.",
            b"Options > Controller vibration switches XInput impacts on or off.",
            b"",
            b"F6 or Options > Photo mode pauses orders and hides the interface.",
            b"Pan with arrows or middle drag, orbit with Q/E, W/S or right drag,",
            b"and zoom with the wheel or +/-. Sticks and triggers also work.",
            b"F12 or A saves a BMP to %LOCALAPPDATA%\\RiskConsole\\Photos.",
            b"Esc, F6 or B restores your view. Home resets the photo camera.",b""))
    return prefix + label.encode("ascii") + newline + rest


def portrait_files(root):
    script = Path(__file__).resolve().with_name("stage_portraits.ps1")
    inventory = subprocess.run(
        ["powershell.exe", "-NoProfile", "-NonInteractive", "-ExecutionPolicy", "RemoteSigned",
         "-File", script, "-ListOnly"], capture_output=True, text=True, errors="replace")
    if inventory.returncode or not inventory.stdout.strip():
        raise ValueError(inventory.stderr.strip() or "No portrait files listed")
    files = []
    for name in inventory.stdout.splitlines():
        staged = root / name
        if not staged.is_file():
            raise ValueError(f"Missing staged portrait file {staged}")
        if staged.read_bytes() != (Path("assets") / name).read_bytes():
            raise ValueError(f"Staged portrait differs from source: {staged}. Rebuild before packaging.")
        files.append(staged)
    return files


def runtime_files(root, build):
    files = [root / build.exe, root / "boards/boards.json", root / "boards/rules.json"]
    cities = json.loads(files[1].read_text(encoding="utf-8"))
    files.append(root/"cities/facilities.bin")
    files.extend(root/"cities"/name for name in ("landing.bin","Dropship.png"))
    files.extend(root/"cities"/name for name in ("relay.bin","Relay.png"))
    files.extend(root/"cities"/name for name in ("flyover.bin","Flyover.png"))
    files.extend(root/"cities"/name for name in ("walker.bin","Walker.png","cover.bin","Cover.png","orbital.bin",
                                                "Orbital.png","Impact.png","Field.png","Pulse.png","Beam.png"))
    files.extend(root/"cities"/(name+".png") for name in ("MilitaryBase","BroadcastTower","MissileBase","TownHall"))
    for city in cities:
        files.append(root/"cities"/(city.get("art",city["city"].replace(" ",""))+".bin"))
        if "art" in city:
            files.extend(root / "boards/art" / f"pic{city['art']}{suffix}.png" for suffix in ("","Map"))
            for layer in ("streets", "background"):
                files.append(root / "boards/art" / f"{city['art']}-{layer}.dds")
    files.extend(root / "boards/art" / (leader + ".png") for leader in ("Brin", "Chen", "Ross", "Brook", "Weller"))
    files.extend(root / "commanders" / f"card{i}.png" for i in range(10,15))
    files.extend(root / "commanders/voice" / f"{i}_{event}.wav"
                 for i in range(15) for event in ("select","battle","win","loss"))
    files.extend(root / "commanders" / (leader + ".png") for leader in ("vale", "rojas", "venn", "okoro", "kade"))
    files.extend(portrait_files(root))
    media = root / "media"
    files.extend(media / item for item in ("sound.pcm", "sound.txt", "captions.tsv", "clips.txt", "dice.bin"))
    files.extend(media/item for item in ("score.pcm","score.txt"))
    clips = [row.split()[0] for row in (media / "clips.txt").read_text(encoding="ascii").splitlines()]
    if len(clips) != len(set(clips)) or any(not name.replace("_", "").isalnum() for name in clips):
        raise ValueError("Invalid cinematic index")
    files.extend(media / "clips" / (name+".mp4") for name in clips)
    members = {"RiskConsole.exe": files[0]}
    for item in files[1:]:
        name = item.relative_to(root).as_posix()
        if name in members or ".." in item.parts or not item.is_file():
            raise ValueError(f"Invalid or missing runtime member {item}")
        members[name] = item
    members["London-layout.json"] = Path("assets/London-layout.json")
    example = root / "London-example.jsonl"
    if example.read_bytes() != Path("assets/London-example.jsonl").read_bytes():
        raise ValueError("The bundled London example needs a rebuild")
    members[example.name] = example
    return members


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    edition_args(parser)
    args = parser.parse_args()
    root, build = args.build, edition(args)
    check_stamp(root / build.exe, build.label)
    files = runtime_files(root, build)
    quick_start = guide(build.label)
    archive = root / build.archive
    with tempfile.TemporaryDirectory(dir=root) as temporary:
        candidate = Path(temporary) / archive.name
        with zipfile.ZipFile(candidate, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=5) as package:
            for name, source in files.items():
                package.write(source, name,
                              compress_type=zipfile.ZIP_STORED if source.suffix == ".mp4" else zipfile.ZIP_DEFLATED)
            package.writestr("Quick start.txt",quick_start)
        with zipfile.ZipFile(candidate) as package:
            if package.testzip() or len(package.namelist()) != len(files)+1:
                raise ValueError("Portable build archive validation failed")
        candidate.replace(archive)
    print(f"{archive} contains {len(files)+1} files ({archive.stat().st_size:,} bytes).")


if __name__ == "__main__":
    main()
