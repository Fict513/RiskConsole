# Risk Urban Assault 1.6-rc1

A Windows strategy game with six city maps, ten commanders, a five-mission campaign and local matches against friends or computer opponents. Play on a shared PC, watch an AI match, or connect an offline bot through the local seat protocol.

[**Download for Windows x64**](https://github.com/Fict513/RiskConsole/releases/download/v1.6-rc1/RiskConsole-1.6-rc1-Windows-x64.zip) · [Release notes](https://github.com/Fict513/RiskConsole/releases/tag/v1.6-rc1) · [Full player guide](docs/Quick%20start.txt)

## Start playing

1. Download **RiskConsole-1.6-rc1-Windows-x64.zip** and extract the **entire archive**.
2. Open **RiskConsole.exe** in the extracted folder. Keep `boards`, `cities`, `commanders` and `media` beside it.
3. Choose **Play match** to start in London against two computer opponents. Use **Setup** to change the players, commanders or rules.

For a guided example, press **J**, then **Home** in the city browser. Use **Right** to step through a nine-order London victory, with an explanation beside each move. Press **Esc** twice to return and start your own match.

This is the **1.6-rc1 prerelease**. The playable ZIP includes the maps and media; GitHub's source archives are for building the game.

## What you can play

- **Six cities:** London, Shanghai, New York, Paris, Hamburg and Port Meridian. Switch between a 2D board and a 3D city view.
- **Campaign:** five missions with objectives, permanent medals, city unlocks and separate checkpoints.
- **Custom matches:** shared-PC human seats, computer opponents or an all-AI match. Choose automatic or manual claims, neutral factions, negotiations, town-hall or conquest victory, and an optional round limit.
- **Ten commanders:** compare faction abilities in the commander picker. Trade stars for troops, facilities or a commander rehire during Draft.
- **Adjustable opponents:** Easy, Normal, Hard and Expert difficulty, with Defensive, Balanced, Aggressive or Mixed personalities.
- **Help and review:** IRIS suggestions, attack forecasts, turn recaps, saves, autosaves and replay journals. The bundled London example works offline.

## Screenshots

| Commander selection | Menu |
| --- | --- |
| ![Commander selection](docs/screenshots/commander-selection.png) | ![Pause menu](docs/screenshots/pause-menu.png) |

| Reduced motion | Player setup |
| --- | --- |
| ![Reduced-motion view](docs/screenshots/reduced-motion.png) | ![Player setup](docs/screenshots/player-setup.png) |

| City overview | Battle |
| --- | --- |
| ![City overview](docs/screenshots/city-overview.png) | ![Live battle](docs/screenshots/live-battle.png) |

## Your turn and controls

Deploy troops, attack a neighboring district, then fortify your position. Complete boroughs to place town halls and reach the chosen victory target. Each turn starts with a fitted 3D overview; select a district to zoom into the city. The camera can follow battles automatically; **F3** toggles tracking.

IRIS marks a suggested district in mint or highlights an action in gold. Focus the suggestion, check the deployment amount or dice, then confirm.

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

**F2 → Lighting → Graphics presets** offers Performance, Quality and Cinematic. Individual settings include DXR global illumination and soft shadows, ambient occlusion, water and wet-street reflections, explosion lighting, bloom, dusk lighting and weather. Ray tracing requires compatible hardware; run `RiskConsole.exe --no-dxr` to start without it. Options includes supported MSAA levels, V-Sync and uncapped, 60 or 30 fps limits.

Street battles show individual soldiers and support vehicles. Commander scenes, dropship landings and battle tracking provide close-up views without changing dice or orders. Anika Vale's dossier plays a selection gesture followed by an idle loop; **Presentation → Reduced motion** restores her still portrait and suppresses automatic motion effects. Scenes can also be previewed from the Presentation menu.

Options includes high contrast, player numbers, interface scaling and rebindable letter shortcuts. Music, effects and voice have separate volume controls. Camera-relative sounds, voice-language selection and English captions are available; captions also work with voices switched off.

Settings and default saves are stored in `%LOCALAPPDATA%\RiskConsole`. Custom saves, campaign checkpoints and replay journals are described in the [player guide](docs/Quick%20start.txt).

## Build and package

The source includes the native C++ game, shaders, campaign data, embedded artwork and packaging tools. The converted maps and media are supplied in the playable ZIP above.

Requirements: Visual Studio x64 C++ build tools, a Windows SDK with C++/WinRT, and the `fxc` and `dxc` shader compilers. Packaging and local seat scripts require Python 3.9 or newer.

From the repository root in PowerShell:

```powershell
.\build.cmd
```

This compiles the shaders and produces `build\RiskConsole-1.6-rc1.exe`. Copy `boards`, `cities`, `commanders` and `media` from the extracted Windows game into `build\`, keeping their contents together, then run:

```powershell
.\build\RiskConsole-1.6-rc1.exe
```

`build.cmd` also copies the supplied Vale clips into `build\commanders\vale`. Keep that subfolder when assembling a portable game. Selection, idle and optional full-gesture clips are included in the source.

To create `build\RiskConsole-1.6-rc1-Windows-x64.zip` after building and adding the game data:

```powershell
python -B tools\package_build.py --focus
```

The package uses **RiskConsole.exe** as its launcher filename and includes the runtime assets and versioned quick-start guide. Packaging checks Windows version metadata and archive integrity.

## Technical documentation and tools

| Area | Where to look |
| --- | --- |
| Player settings, maps, rules and controls | [Full player guide](docs/Quick%20start.txt) |
| Offline bot integration | [Local seat protocol](SEAT_PROTOCOL.md): versioned JSON Lines over standard input/output, legal orders, forecasts, notes, journals, resume and verified replay |
| Example bot and configuration | [play_seat.py](tools/play_seat.py) and [seat-example.json](tools/seat-example.json) |
| Protocol verification | [verify_seat.py](tools/verify_seat.py) |
| Native game and rendering | [native/](native/) |
| Windows build and portable package | [build.cmd](build.cmd) and [package_build.py](tools/package_build.py) |
| Commander portrait assets | [Vale asset notes](assets/commanders/vale/README.md) |

The local seat protocol runs a separate offline match using the game's rules; no model, API key or server is required. It supports deterministic journal verification and campaign scenarios independently of player unlocks. See the protocol document for its full schema, privacy boundaries and limits.

The game can load Map Studio placement layouts and includes `London-layout.json`. The separate Map Kit provides the offline editor, city maps, structures, alignment data and GLB export for Blender; see the player guide for how layouts are loaded.

## Verification

To check the animated commander portrait:

```powershell
.\build\RiskConsole-1.6-rc1.exe --no-dxr --portrait-check build\portrait-check.txt build\vale-selection.bmp
```

This checks selection-to-idle playback, frame order, loop seams, F2/Start menu pause, F2/Esc/B resume, Presentation-menu Reduced Motion, missing or corrupt media, and roster lifecycle. It uses isolated settings and captures the picker at compact and desktop sizes.

The corrected **1.6-rc1** Windows build passed the [portrait and menu checks](reports/rc1-portrait-check.txt), [release checks](reports/rc1-release-check.txt), and [fresh portable-package check](reports/rc1-portable-check.txt). Release checks cover save/replay behavior and all six maps through 3840 × 2160 at 200% scaling. The package validator checks version `1.6-rc1`, numeric Windows version `1.6.0.0`, and the prerelease flag. Controller checks used simulated XInput; physical-controller testing remains outstanding.

The historical **1.5** [portable release checks](reports/portable-check.txt) remain available for comparison. Historical [frame timings](reports/final-pace-profile.txt) cover 30 Cinematic battles at 2560 × 1440 on a GeForce RTX 4060 Ti.
