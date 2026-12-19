# Risk Urban Assault

Take command of a faction and fight for control of six cities. Play a five-mission campaign, challenge the computer, or share one Windows PC with friends.

[![Stable release](https://img.shields.io/badge/Release-Latest%20stable-207047?style=flat-square&logo=github&logoColor=white)](https://github.com/Fict513/RiskConsole/releases/latest)
[![Prerelease 1.6-rc1](https://img.shields.io/badge/Preview-1.6--rc1-b45309?style=flat-square&logo=github&logoColor=white)](https://github.com/Fict513/RiskConsole/releases/tag/v1.6-rc1)
[![Download Windows x64 preview](https://img.shields.io/badge/Windows%20x64-Preview%20ZIP-0969da?style=flat-square)](https://github.com/Fict513/RiskConsole/releases/download/v1.6-rc1/RiskConsole-1.6-rc1-Windows-x64.zip)
[![Build from C++ source](https://img.shields.io/badge/Build-C%2B%2B-31465b?style=flat-square&logo=cplusplus&logoColor=white)](#build-and-package)

**[Get the latest stable release](https://github.com/Fict513/RiskConsole/releases/latest)** · [Try the 1.6-rc1 preview for Windows x64](https://github.com/Fict513/RiskConsole/releases/download/v1.6-rc1/RiskConsole-1.6-rc1-Windows-x64.zip) · [Read the preview notes](https://github.com/Fict513/RiskConsole/releases/tag/v1.6-rc1)

[First match](#start-playing) · [Screenshots](#screenshots) · [Controls](#your-turn-and-controls) · [Settings](#graphics-sound-and-accessibility) · [Full player guide](docs/Quick%20start.txt)

![A 3D city overview showing the board in Risk Urban Assault](docs/screenshots/city-overview.png)

## Start playing

1. **Download the game.** On the release page, expand **Assets** and choose the Windows x64 ZIP. For the 1.6-rc1 preview, choose `RiskConsole-1.6-rc1-Windows-x64.zip`. The **Source code** archives omit the maps and media you need to play.
2. **Extract the entire ZIP.** Right-click the ZIP in Windows and choose **Extract All**. Open the extracted folder and run **RiskConsole.exe**. Keep `boards`, `cities`, `commanders` and `media` beside it.
3. **Start in London.** Choose **Play match** to face two computer opponents. To pick another commander or play with friends on the same PC, open **Setup** first.

**Want to see a turn before playing?** In the city browser, press **J** and then **Home**. Press **→** to step through a nine-order London victory. Each move comes with an explanation. Press **Esc** twice to return. The example leaves your saves untouched.

The features and controls below describe the **1.6-rc1 preview**.

## What you can play

| Choose | What to expect |
| --- | --- |
| Campaign | Complete five missions, earn medals and unlock cities. Campaign checkpoints are separate from regular saves. |
| Play match | Pick from London, Shanghai, New York, Paris, Hamburg and Port Meridian. Switch between a 2D board and a 3D city. |
| Setup | Compare ten commanders, choose human or computer players and set the victory target. Options include manual claims, neutral factions, negotiations and a round limit. |
| Watch AI match | Watch computer opponents play. Try Easy, Normal, Hard or Expert difficulty with Defensive, Balanced, Aggressive or Mixed personalities. |

## Screenshots

| Commander selection | Street battle |
| --- | --- |
| ![Commander selection](docs/screenshots/commander-selection.png) | ![Live battle](docs/screenshots/live-battle.png) |

<details>
<summary>See player setup, the pause menu and reduced motion</summary>

![Player setup](docs/screenshots/player-setup.png)

![Pause menu](docs/screenshots/pause-menu.png)

![Reduced-motion view](docs/screenshots/reduced-motion.png)

</details>

## Your turn and controls

Follow the **gold tab** to see which phase you’re in. Deploy troops, attack a neighboring district, then fortify your position. During Draft, trade stars for troops, facilities or a commander rehire. Complete boroughs to place town halls, or choose conquest for a different victory goal.

**Unsure where to move?** Press **G** or tap **RB** to focus the IRIS suggestion. Mint marks a suggested district and gold highlights an action. Check the troop count or dice, then press **Enter** or **A** to confirm.

Each turn opens with a 3D overview. Select a district to zoom in. Press **F3** to toggle automatic battle tracking.

| Action | XInput controller | Keyboard or mouse |
| --- | --- | --- |
| Focus the suggestion | RB | G or click IRIS |
| Select or confirm | A | Enter or click |
| Move between districts | D-pad | Arrow keys |
| Switch between map and actions | X | Tab or Shift+Tab |
| Leave a close-up or cancel | B | Esc |
| Fit the map | Click left stick | Home |
| Toggle 2D and 3D | Click right stick | V |
| Open the menu | Start | F2 |

Use the mouse wheel to zoom, right-drag to orbit and middle-drag to pan. **F11** or **Alt+Enter** toggles borderless fullscreen. Windows file pickers use the mouse or keyboard. The [player guide](docs/Quick%20start.txt) covers the remaining shortcuts, campaign, trading, diplomacy, saves and replays.

## Graphics, sound and accessibility

| If you want to… | Where to look |
| --- | --- |
| Adjust graphics quality | **F2 → Lighting → Graphics presets** offers Performance, Quality and Cinematic. |
| Limit frame rate | **Options** offers 30 fps, 60 fps or uncapped, plus V-Sync and supported MSAA levels. |
| Reduce camera and portrait motion | **Presentation → Reduced motion** suppresses automatic effects and replaces Anika Vale’s selection gesture and idle loop with a still portrait. |
| Make the board easier to read | In **Options**, adjust interface scaling, enable high contrast or show player numbers. You can also rebind letter shortcuts. |
| Play with captions | Enable English captions even with voices off. Music, effects and voice each have a separate volume control. |
| Find saves and settings | Paste `%LOCALAPPDATA%\RiskConsole` into the File Explorer address bar. |

Ray tracing requires compatible hardware. To launch without it, run `RiskConsole.exe --no-dxr`. Individual graphics settings cover DXR global illumination and soft shadows, ambient occlusion, water and wet-street reflections, explosion lighting, bloom, dusk lighting and weather.

Preview scenes in **Presentation**. Street battles, commander scenes and dropship landings leave dice and orders unchanged. Audio options include camera-relative sound and voice-language selection.

The [player guide](docs/Quick%20start.txt) covers custom saves, autosaves, turn recaps, campaign checkpoints and replay journals.

---

## Build and package

The source includes the native C++ game, shaders, campaign data, embedded artwork and packaging tools. For this build, use the maps and media from the [matching 1.6-rc1 Windows ZIP](https://github.com/Fict513/RiskConsole/releases/download/v1.6-rc1/RiskConsole-1.6-rc1-Windows-x64.zip).

You’ll need Visual Studio x64 C++ build tools, a Windows SDK with C++/WinRT, and the `fxc` and `dxc` shader compilers. Packaging and local seat scripts require Python 3.9 or newer.

Run this command in PowerShell from the repository root.

```powershell
.\build.cmd
```

This compiles the shaders and produces `build\RiskConsole-1.6-rc1.exe`. Copy `boards`, `cities`, `commanders` and `media` from the extracted Windows game into `build\`, keeping their contents together, then run:

```powershell
.\build\RiskConsole-1.6-rc1.exe
```

`build.cmd` also copies the supplied Vale clips into `build\commanders\vale`. Keep that subfolder when assembling a portable game. Selection, idle and optional full-gesture clips are included in the source.

To create `build\RiskConsole-1.6-rc1-Windows-x64.zip` after building and adding the game data, run the following command.

```powershell
python -B tools\package_build.py --focus
```

The package uses **RiskConsole.exe** as its launcher filename and includes the runtime assets and versioned quick-start guide. Packaging checks Windows version metadata and archive integrity.

## Technical documentation and tools

| Area | Where to look |
| --- | --- |
| Player settings, maps, rules and controls | [Full player guide](docs/Quick%20start.txt) |
| Offline bot integration | [Local seat protocol](SEAT_PROTOCOL.md) covers versioned JSON Lines over standard input/output, legal orders, forecasts, notes, journals, resume and verified replay |
| Example bot and configuration | [play_seat.py](tools/play_seat.py) and [seat-example.json](tools/seat-example.json) |
| Protocol verification | [verify_seat.py](tools/verify_seat.py) |
| Native game and rendering | [native/](native/) |
| Windows build and portable package | [build.cmd](build.cmd) and [package_build.py](tools/package_build.py) |
| Commander portrait assets | [Vale asset notes](assets/commanders/vale/README.md) |

The local seat protocol runs a separate offline match using the game's rules. No model, API key or server is required. It supports deterministic journal verification and campaign scenarios independently of player unlocks. See the protocol document for its full schema, privacy boundaries and limits.

The game can load Map Studio placement layouts and includes `London-layout.json`. The separate Map Kit provides the offline editor, city maps, structures, alignment data and GLB export for Blender. See the player guide for how layouts are loaded.

## Verification

From the repository root, run `.\test.cmd` for headless regression tests or `.\test.cmd --desktop` for the full local suite. Both rebuild the game, check the Windows version stamp and bundled journal, simulate matches and saves, and verify native seats, redirected pipes and replay determinism. The desktop suite also checks the portable runtime inventory, portrait playback and release UI across all six cities.

Use Python 3.9+ with the Windows build tools listed above. The wrapper tries the Windows Python launcher, the Codex bundled interpreter and then Python on PATH. You can also run `python -B tools/regression.py` with the same arguments.

- **Fresh checkout, headless** — Run `python -B tools/ci_boards.py --archive path\to\RiskConsole-1.6-rc1-Windows-x64.zip` once. Omit `--archive` and its path to download the matching Windows ZIP (about 1.3 GB) if data is missing. The helper checks SHA-256 and copies only two JSON files. It refuses to overwrite modified data. For custom board tests, stage your inputs yourself and run the test command directly.
- **Desktop** — Stage all four runtime folders from the matching playable ZIP before running the suite. Use an interactive Windows desktop with a suitable graphics adapter. Controller events in the suite are simulated.
- **Results** — Check the process exit code and `build/regression/status.txt`. Each stage writes a log and successful tests produce text reports. A headless run leaves any prior desktop captures in place. The desktop suite uses isolated game settings.

[Windows regression](.github/workflows/regression.yml) runs the headless suite on pull requests, pushes to `main` and manual dispatch. It caches the two verified inputs and retains logs and reports for 14 days. Run desktop tests locally before shipping graphics or media changes.

The [project instructions](AGENTS.md) link to six [Codex skills](.agents/skills/) for development, testing and releases.

### Focused portrait check

Run the portrait check from the repository root.

```powershell
.\build\RiskConsole-1.6-rc1.exe --no-dxr --portrait-check build\portrait-check.txt build\vale-selection.bmp
```

This checks selection-to-idle playback, frame order, loop seams, F2/Start menu pause, F2/Esc/B resume, Presentation-menu Reduced Motion, missing or corrupt media, and roster lifecycle. It uses isolated settings and captures the picker at compact and desktop sizes.

The corrected **1.6-rc1** Windows build passed the [portrait and menu checks](reports/rc1-portrait-check.txt), [release checks](reports/rc1-release-check.txt), and [fresh portable-package check](reports/rc1-portable-check.txt). Release checks cover save/replay behavior and all six maps through 3840 × 2160 at 200% scaling. The package validator checks version `1.6-rc1`, numeric Windows version `1.6.0.0`, and the prerelease flag. Controller checks used simulated XInput. Physical-controller testing remains outstanding.

The historical **1.5** [portable release checks](reports/portable-check.txt) remain available for comparison. Historical [frame timings](reports/final-pace-profile.txt) cover 30 Cinematic battles at 2560 × 1440 on a GeForce RTX 4060 Ti.
