# Risk Urban Assault

<p align="center">
  <img src="docs/media/hero-banner.jpg" alt="Risk Urban Assault hero banner showing Anika Vale beside a flooded 3D London battlefield" width="100%">
</p>

<p align="center">
  <a href="https://github.com/Fict513/RiskConsole/releases/download/v1.5/RiskConsole-1.5-Windows-x64.zip"><img src="https://img.shields.io/badge/Windows-Stable%201.5-1f6f4a?style=for-the-badge" alt="Download Windows stable 1.5"></a>
  <a href="https://github.com/Fict513/RiskConsole/releases/download/mobile-v0.3/RiskConsole-0.3-Android.apk"><img src="https://img.shields.io/badge/Android-Mobile%200.3-0f766e?style=for-the-badge" alt="Download Android mobile 0.3"></a>
  <a href="https://github.com/Fict513/RiskConsole/releases/download/mobile-v0.3/RiskConsole-iOS.zip"><img src="https://img.shields.io/badge/iOS-Xcode%20project-1d4e89?style=for-the-badge" alt="Download iOS Xcode project"></a>
  <a href="https://fict513.github.io/RiskConsole/"><img src="https://img.shields.io/badge/Official-Website-b45309?style=for-the-badge" alt="Open the official website"></a>
</p>

<p align="center">
  <a href="https://github.com/Fict513/RiskConsole/releases/tag/v1.5"><img src="https://img.shields.io/github/v/release/Fict513/RiskConsole?label=stable&style=flat-square" alt="Latest stable release"></a>
  <a href="https://github.com/Fict513/RiskConsole/releases/tag/v1.6-rc1"><img src="https://img.shields.io/badge/preview-1.6--rc1-b45309?style=flat-square" alt="Windows preview 1.6-rc1"></a>
  <a href="https://github.com/Fict513/RiskConsole/releases/tag/mobile-v0.3"><img src="https://img.shields.io/badge/mobile-0.3-0f766e?style=flat-square" alt="Mobile preview 0.3"></a>
  <a href="https://github.com/Fict513/RiskConsole/actions/workflows/mobile-ios.yml"><img src="https://github.com/Fict513/RiskConsole/actions/workflows/mobile-ios.yml/badge.svg" alt="Mobile iOS build status"></a>
</p>

Take command of a faction and fight for six flooded cities. Play a five-mission campaign, challenge the computer, or share one device with friends. The game runs offline, with 3D cities, ten commanders, cinematic battles and the full soundtrack.

**[Download and play](#download-and-play)** · **[Your first battle](#your-first-battle)** · **[Commanders](#meet-your-commanders)** · **[Cities](#explore-six-cities)** · **[Documentation](#documentation)** · **[Official website](https://fict513.github.io/RiskConsole/)**

## Welcome to Risk Urban Assault

You lead one of five factions across a city divided into districts. Each turn you reinforce your ground, attack a neighbour and move troops to hold what you captured. Complete a borough for bonus troops. Build or capture town halls to win, or fight until one faction remains.

The Windows game is the full desktop edition. Mobile preview 0.3 brings the same campaign and cities to Android, iPhone and iPad, with touch controls and animated commanders.

<p align="center">
  <img src="docs/media/cinematic-london-attack.gif" alt="Looping London attack cinematic with dropships over a city street" width="720">
</p>

<p align="center"><em>London attack cinematic from the game media. The official website has a playable clip with controls and no autoplay audio.</em></p>

## Download and Play

| Platform | Build | Size | Requirements | Download |
| --- | --- | --- | --- | --- |
| Windows x64 | **Stable 1.5** | 1.29 GB | Windows x64 | [RiskConsole-1.5-Windows-x64.zip](https://github.com/Fict513/RiskConsole/releases/download/v1.5/RiskConsole-1.5-Windows-x64.zip) |
| Windows x64 | **Preview 1.6-rc1** | 1.30 GB | Windows x64 | [RiskConsole-1.6-rc1-Windows-x64.zip](https://github.com/Fict513/RiskConsole/releases/download/v1.6-rc1/RiskConsole-1.6-rc1-Windows-x64.zip) |
| Android | **Mobile 0.3 signed APK** | 695 MB | Android 9 or newer | [RiskConsole-0.3-Android.apk](https://github.com/Fict513/RiskConsole/releases/download/mobile-v0.3/RiskConsole-0.3-Android.apk) |
| iPhone and iPad | **Mobile 0.3 Xcode project** | 694 MB | iOS 16+, Mac, Xcode, device signing | [RiskConsole-iOS.zip](https://github.com/Fict513/RiskConsole/releases/download/mobile-v0.3/RiskConsole-iOS.zip) |

The latest GitHub release marked stable is **Windows 1.5**. Version 1.6-rc1 and mobile 0.3 are previews. The game is not currently on the Microsoft Store, Google Play, the Apple App Store or TestFlight.

- Windows: extract the entire ZIP and run `RiskConsole.exe`. Keep `boards`, `cities`, `commanders` and `media` beside it.
- Android: open the signed APK. Android may ask you to allow installation from your browser or file manager. Version 0.3 installs alongside 0.2 with separate saves.
- iPhone and iPad: the download is an Xcode project, not an installable IPA. Extract it on a Mac, open `RiskConsole.xcodeproj`, and sign the app for a device.

Checksums: [1.5 notes](https://github.com/Fict513/RiskConsole/releases/tag/v1.5) · [1.6-rc1 SHA256SUMS](https://github.com/Fict513/RiskConsole/releases/download/v1.6-rc1/SHA256SUMS.txt) · [mobile 0.3 SHA256SUMS](https://github.com/Fict513/RiskConsole/releases/download/mobile-v0.3/SHA256SUMS.txt)

The **Source code** archives omit the maps and media required to play. Full installation notes are in [docs/installation.md](docs/installation.md).

## Game Features

| Mode | What you can do |
| --- | --- |
| Campaign | Complete five missions, earn medals and unlock cities. |
| Local match | Choose a city, commander, opponents and victory target. |
| Pass-and-play | Share one Windows PC or mobile device. |
| Watch AI | Observe computer opponents at Easy, Normal, Hard or Expert difficulty. |

Switch between a 2D board and a 3D city. Use commander abilities, watch cinematic battles, and play the soundtrack offline. Details: [docs/gameplay.md](docs/gameplay.md).

## Explore Six Cities

| London · 36 districts | Shanghai · 34 districts | New York · 38 districts |
| --- | --- | --- |
| [![London battlefield overview](docs/media/wide-london-overview.jpg)](docs/media/wide-london-overview.jpg) | [![Shanghai battlefield overview](docs/media/wide-shanghai-overview.jpg)](docs/media/wide-shanghai-overview.jpg) | [![New York battlefield overview](docs/media/wide-newyork-overview.jpg)](docs/media/wide-newyork-overview.jpg) |
| Campaign start. Southwark +6 and Tower Hamlets +5. | Unlocks at 2 medals. Huangpu +6 and Pudong +6. | Unlocks at 3 medals. Queens +7. |

| Paris · 38 districts | Hamburg · 42 districts | Port Meridian · 25 districts |
| --- | --- | --- |
| [![Paris battlefield overview](docs/media/wide-paris-overview.jpg)](docs/media/wide-paris-overview.jpg) | [![Hamburg battlefield overview](docs/media/wide-hamburg-overview.jpg)](docs/media/wide-hamburg-overview.jpg) | [![Port Meridian battlefield overview](docs/media/wide-port-meridian-overview.jpg)](docs/media/wide-port-meridian-overview.jpg) |
| Unlocks at 6 medals. Centreville +7. | Unlocks at 10 medals. Mitte +8. | Local matches. Experimental harbour map. Council Isles +5. |

Zoom in and the same cities show streets, buildings, units and water:

| London close view | Hamburg close view | Port Meridian close view |
| --- | --- | --- |
| [![London close 3D view](docs/media/wide-london-close.jpg)](docs/media/wide-london-close.jpg) | [![Hamburg close 3D view](docs/media/wide-hamburg-close.jpg)](docs/media/wide-hamburg-close.jpg) | [![Port Meridian close 3D view](docs/media/wide-port-meridian-close.jpg)](docs/media/wide-port-meridian-close.jpg) |

Click a screenshot for the full image. City notes: [docs/cities.md](docs/cities.md).

## Meet Your Commanders

Each faction has a leader and a field commander. Ability text below matches the game data.

| Commander | Faction | Ability |
| --- | --- | --- |
| [![Brin](docs/media/commander-brin.jpg)](docs/media/commander-brin.jpg)<br>**Brin** · Leader | Future Corp | Orbital strike. Before a roll, remove up to three defenders. At least one remains. |
| [![Chen](docs/media/commander-chen.jpg)](docs/media/commander-chen.jpg)<br>**Chen** · Leader | Cressian Cartel | Gunships. Double the defender's losses on a roll, up to four troops. |
| [![Ross](docs/media/commander-ross.jpg)](docs/media/commander-ross.jpg)<br>**Ross** · Leader | Arkadia | Forcefield. Protect the attacking district against the next three incoming attack rolls. |
| [![Brook](docs/media/commander-brook.jpg)](docs/media/commander-brook.jpg)<br>**Brook** · Leader | Confederation of Gaia | Anti-air cover. Prevent two double-loss rolls against this target while Brook leads the attack. |
| [![Weller](docs/media/commander-weller.jpg)](docs/media/commander-weller.jpg)<br>**Weller** · Leader | Obsidian Order | Mech support. Roll a support die. Two charges per turn. |
| [![Anika Vale](docs/media/commander-vale.jpg)](docs/media/commander-vale.jpg)<br>**Anika Vale** · Field commander | Future Corp | Field reserve. Spend one star to bring two extra troops to Vale's district before a roll. |
| [![Mateo Rojas](docs/media/commander-rojas.jpg)](docs/media/commander-rojas.jpg)<br>**Mateo Rojas** · Field commander | Cressian Cartel | Street relay. Draw one troop from each of up to two neighbouring friendly districts. |
| [![Mara Venn](docs/media/commander-venn.jpg)](docs/media/commander-venn.jpg)<br>**Mara Venn** · Field commander | Arkadia | Vigil. Shield a captured district, or her starting district if she stays. |
| [![Nia Okoro](docs/media/commander-okoro.jpg)](docs/media/commander-okoro.jpg)<br>**Nia Okoro** · Field commander | Confederation of Gaia | Triage. Prevent one attacking casualty on Okoro's next roll. |
| [![Jun Kade](docs/media/commander-kade.jpg)](docs/media/commander-kade.jpg)<br>**Jun Kade** · Field commander | Obsidian Order | Dual telemetry. Add one to Kade's second-highest attacking die on a roll with at least two dice. |

Anika Vale uses recorded selection and idle animation on Windows 1.6-rc1 and mobile. On mobile 0.3 the other nine commanders use animated illustrated portraits. Windows 1.6-rc1 keeps still artwork for those nine.

<p align="center">
  <img src="docs/media/vale-selection.gif" alt="Anika Vale selection animation" width="240">
  <img src="docs/media/vale-idle.gif" alt="Anika Vale idle animation" width="240">
</p>

Full roster: [docs/commanders.md](docs/commanders.md).

## Cinematic Warfare

| Windows street battle | Mobile battle effects |
| --- | --- |
| [![Live battle in London](docs/media/live-battle.jpg)](docs/screenshots/live-battle.png) | [![Battle impact in Knightsbridge](docs/media/mobile-impact.jpg)](docs/screenshots/mobile-impact.png) |

Street battles, commander scenes and dropship landings are presentation. They do not change the dice or the orders. Reduced motion skips automatic scenes.

## Take Command Anywhere

| Windows | Phone | Tablet |
| --- | --- | --- |
| [![Windows London overview](docs/media/city-overview.jpg)](docs/screenshots/city-overview.png) | [![Phone London match](docs/media/mobile-london-3d.jpg)](docs/media/mobile-london-3d.jpg) | [![Tablet London match](docs/media/tablet-london-3d.jpg)](docs/media/tablet-london-3d.jpg) |

| Feature | Windows | Mobile 0.3 |
| --- | --- | --- |
| Campaign, local matches, pass-and-play, AI | Yes | Yes |
| 2D and 3D rendering | Yes | Yes |
| Commander animations | Vale on 1.6-rc1 | All ten |
| Cinematics and soundtrack | Yes | Yes |
| Graphics presets | Performance, Quality, Cinematic | Low, Balanced, High |
| Frame-rate targets | 30, 60, uncapped | 30, 60, 120 FPS targets |
| Ray tracing | Optional DXR | Not included |
| Touch controls | Mouse and keyboard first | Yes |
| Controller | XInput; physical testing outstanding | Not documented |
| Autosaves | `%LOCALAPPDATA%\RiskConsole` | Separate from desktop saves |
| Map Studio layouts | Can load layouts | Outside this build |
| Offline play | Yes | Yes |
| Online multiplayer | Not available | Not available |

Mobile frame rates depend on the device, display and WebView. Physical device performance remains unverified.

## Your First Battle

1. **Download** the build for your platform from [Download and Play](#download-and-play).
2. **Install or extract** it. Windows users extract the ZIP. Android users open the APK. iOS users build the Xcode project on a Mac.
3. **Select a city.** Start with London.
4. **Choose a commander.** Read the ability before you confirm.
5. **Configure opponents.** Pick computer players, or add local players for pass-and-play.
6. **Deploy troops** onto districts you already control.
7. **Attack** a neighbouring enemy district and roll the dice.
8. **Reinforce** by moving troops between friendly districts.
9. **Use your commander ability** when it can change the next roll.
10. **Win** by taking the required town halls, or by holding the city if that is the victory rule.

![Deploy troops to Chelsea](docs/media/mobile-deploy.jpg)

*Draft: choose a friendly district, set the troop count, then deploy.*

![Attack from Hyde Park to Knightsbridge](docs/media/mobile-attack.jpg)

*Attack: choose your district, then a highlighted neighbour, then roll.*

Windows and mobile controls: [docs/controls.md](docs/controls.md). Illustrated walkthrough: [docs/getting-started.md](docs/getting-started.md).

## Game Modes

- **Campaign** starts in London. Shanghai unlocks at 2 medals, New York at 3, Paris at 6 and Hamburg at 10.
- **Play match** lets you choose any of the six cities, including experimental Port Meridian.
- **Setup** chooses commanders, human or computer seats, and optional rules such as negotiations or a round limit.
- **Watch AI match** plays every seat automatically.

There is no online multiplayer in the current releases.

## Graphics and Sound

Windows offers Performance, Quality and Cinematic presets, 30/60/uncapped frame limits, and optional ray tracing on compatible hardware. Launch with `RiskConsole.exe --no-dxr` to start without ray tracing.

Mobile 0.3 offers Low, Balanced and High graphics, plus 30, 60 and 120 FPS targets. Balanced at 60 is the default.

Music, effects and voice have separate controls. English captions can stay on when voices are off. Reduced motion replaces automatic animation with still presentation.

See [docs/graphics-settings.md](docs/graphics-settings.md).

## Controls

| Action | Windows | Mobile |
| --- | --- | --- |
| Select or confirm | Enter or click | Tap, then confirm |
| Cancel | Esc | Clear or back |
| Move the camera | Wheel, right-drag, middle-drag | Pinch, drag, twist |
| Switch 2D and 3D | V | 2D / 3D button |
| Open the menu | F2 or Start | Menu button |
| Hint | G or RB | Hint |

Full lists: [docs/controls.md](docs/controls.md).

## System Requirements

| Platform | Requirement |
| --- | --- |
| Windows | x64 build. Ray tracing is optional. No CPU or memory minimum is published in this repository. |
| Android | Android 9 or newer. An up-to-date Android System WebView is recommended. |
| iPhone and iPad | iOS 16 or newer. A Mac and Xcode are required to build the current project. |

Details: [docs/system-requirements.md](docs/system-requirements.md).

## Installation

Follow [docs/installation.md](docs/installation.md). Keep the release package intact. Do not rely on the automatic source archives for playable game data.

## Frequently Asked Questions

**Does the game need an internet connection?** No. Play is offline after download.

**Can I play online with friends?** Not in the current releases. Pass-and-play uses one shared device.

**Where are my saves?** Windows: `%LOCALAPPDATA%\RiskConsole`. Mobile saves are separate and may be removed if the app is uninstalled.

**Why is the iOS download a ZIP?** The current preview ships an Xcode project. It needs a Mac and signing for a device.

More answers: [docs/faq.md](docs/faq.md) and [docs/troubleshooting.md](docs/troubleshooting.md).

## Development Roadmap

Released builds include Windows 1.5, Windows 1.6-rc1, and mobile 0.2 and 0.3. No unreleased game feature is currently marked planned in this repository. Ideas such as online multiplayer, store distribution and extra cities are listed only as under consideration.

See [ROADMAP.md](ROADMAP.md).

## Documentation

| Players | Developers |
| --- | --- |
| [Getting started](docs/getting-started.md) | [Building](docs/building.md) |
| [Installation](docs/installation.md) | [Architecture](docs/architecture.md) |
| [Gameplay](docs/gameplay.md) | [GitHub Pages](docs/pages.md) |
| [Commanders](docs/commanders.md) | [Seat protocol](SEAT_PROTOCOL.md) |
| [Cities](docs/cities.md) | [Vale portrait assets](assets/commanders/vale/README.md) |
| [Controls](docs/controls.md) | [Mobile build notes](mobile/README.md) |
| [Mobile](docs/mobile.md) | [iOS project notes](mobile/ios/Readme.md) |
| [Graphics settings](docs/graphics-settings.md) | [Changelog](CHANGELOG.md) |
| [System requirements](docs/system-requirements.md) | [Contributing](CONTRIBUTING.md) |
| [Troubleshooting](docs/troubleshooting.md) | [Original Windows guide](docs/Quick%20start.txt) |
| [FAQ](docs/faq.md) | [Roadmap](ROADMAP.md) |

## Building from Source

Windows builds need Visual Studio x64 C++ tools, a Windows SDK, and the `fxc` and `dxc` shader compilers. From the repository root:

```powershell
.\build.cmd
```

Copy `boards`, `cities`, `commanders` and `media` from a matching Windows release into `build\`, then run the built executable. Mobile builds are documented in [mobile/README.md](mobile/README.md). Full steps: [docs/building.md](docs/building.md).

## Contributing

Read [CONTRIBUTING.md](CONTRIBUTING.md) before opening a pull request. Please keep gameplay claims tied to the repository and published releases.

## Credits and Licensing

Risk Urban Assault is published in this repository by [Fict513](https://github.com/Fict513). Commander artwork, city media and the soundtrack ship with the game packages.

This repository does not currently include a license file. Do not assume reuse rights beyond what the repository owner grants.

Historical verification notes remain in [reports/](reports/). The original detailed Windows guide remains at [docs/Quick start.txt](docs/Quick%20start.txt).
