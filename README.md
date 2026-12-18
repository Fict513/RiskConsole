# Risk Urban Assault 1.5

[**Download the Windows x64 game**](https://github.com/Fict513/RiskConsole/releases/download/v1.5/RiskConsole-1.5-Windows-x64.zip) · [Release notes](https://github.com/Fict513/RiskConsole/releases/tag/v1.5) · [Quick start](docs/Quick%20start.txt)

Choose a commander and play a campaign, set up a local match with friends or watch the computer play. The six maps are London, Shanghai, New York, Paris, Hamburg and Port Meridian.

1. Download **RiskConsole-1.5-Windows-x64.zip** (1.29 GB) and extract the entire archive.
2. Open **RiskConsole.exe** in the extracted folder. Keep `boards`, `cities`, `commanders` and `media` beside it.
3. Choose **Play match** to start in London against two computer opponents. Use **Setup** to change the lineup.

![London overview with the recommended district highlighted](docs/overview.png)

## Your turn

Each turn starts on a 3D map. Select a district to zoom into the city. The camera follows a battle and returns when the action ends. Press **F3** to toggle automatic tracking.

IRIS marks a suggested district in mint or highlights an action in gold. Focus the suggestion to inspect it before confirming.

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

Under **F2 → Lighting**, choose Performance, Quality or Cinematic. Ray-traced shadows require compatible hardware. Use `RiskConsole.exe --no-dxr` to launch without ray tracing.

## Build the Windows game

The source archive contains the C++ game, shaders, campaign data, embedded artwork and packaging tools. The converted maps and media ship in the playable ZIP linked above.

1. Install the Visual Studio x64 C++ build tools and a Windows SDK with C++/WinRT, `fxc` and `dxc`. The optional packaging and local seat scripts need Python 3.9 or newer.
2. From the repository root in PowerShell, run `.\build.cmd`. It compiles the shaders and produces `build\RiskConsole-1.5.exe`.
3. Copy the four folders `boards`, `cities`, `commanders` and `media` from the extracted Windows game into `build\`. Run `.\build\RiskConsole-1.5.exe`.

To create a portable ZIP after building and adding the game data, run `python -B tools\package_build.py --focus`. For offline automation, see the [local seat protocol](SEAT_PROTOCOL.md).

Anika Vale's commander dossier plays her selection gesture once, then a subtle
idle loop. **F2 → Presentation → Reduced motion** restores the still portrait.
The supplied clips are included in the source and copied by `build.cmd` into
`build\commanders\vale`; keep this subfolder when assembling a portable game.
The full gesture loop is also bundled as an optional asset.

## Verification

Run `.\build\RiskConsole-1.5.exe --no-dxr --portrait-check build\portrait-check.txt build\vale-selection.bmp`
to check selection-to-idle playback, frame order, loop seams, actual F2/Start
menu pause and F2/Esc/B resume, Presentation-menu Reduced Motion,
missing or corrupt media, and roster lifecycle. This uses an
isolated settings file and captures the picker at compact and desktop sizes.

The [portable release checks](reports/portable-check.txt) cover simulations, local seats and rendering with and without ray tracing. [Frame timings](reports/final-pace-profile.txt) cover 30 Cinematic battles at 2560 × 1440 on a GeForce RTX 4060 Ti. Controller checks used simulated XInput.

SHA-256 of the Windows game ZIP

```text
97c749f7cfbee6df5b35d1ea8fcdc7b67972d84fe504847f0dff2dc67113d906
```
