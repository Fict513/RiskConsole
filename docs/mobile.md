# Mobile preview 0.4

[Back to README](../README.md) · [Installation and checksums](installation.md) · [Your first battle](getting-started.md)

Play offline on a phone or tablet. The mobile client uses the same match rules as Windows, with touch controls and a separate save on the device.

| Android 9 or newer | iPhone and iPad on iOS 16 or newer |
| --- | --- |
| [Signed APK](https://github.com/Fict513/RiskConsole/releases/download/mobile-v0.4/RiskConsole-0.4-Android.apk) · Open it on Android. | [Xcode project](https://github.com/Fict513/RiskConsole/releases/download/mobile-v0.4/RiskConsole-iOS.zip) · Build on a Mac. Signing is required for a device. |

These preview packages include game data. The release has no Google Play, App Store or TestFlight listing.

## Pick a game

| Home | Choose a commander | Battle |
| --- | --- | --- |
| [![London local match with Anika Vale](media/mobile-home.jpg)](media/mobile-home.jpg) | [![Mobile commander selection](media/mobile-commander.jpg)](media/mobile-commander.jpg) | [![Battle effects in Knightsbridge](media/mobile-impact.jpg)](media/mobile-impact.jpg) |

- **Play more** — Start a guided match with IRIS, pick a [preset or daily challenge](gameplay.md#presets-and-daily-challenge), or check achievements.
- **Local match** — Select a city, tap the commander card and choose **Start match** to play against the computer.
- **Pass-and-play** — Under **Match setup**, choose the total number of factions first, then two to five local players. The first player chooses a commander. The game fills the other seats. Pass the device when prompted and tap **Ready**.
- **Watch AI** — Select this under **Match setup → Local players**, tap **Done**, then **Watch match**.
- **Campaign** — Start in London. Open **Missions** to see which cities your medals have unlocked. Tap **Goals** for the selected mission's objectives.

## Read the map

Hold a district to inspect its troops, borough and connections. Pinch to zoom, drag to pan and twist two fingers to rotate in 3D. Tap **Fit** to see the whole city. Tap **2D** for a flat map. If WebGL 2 is unavailable, the game falls back to the touch map.

Numbers show troop totals. A star on the map marks a commander, a flag marks a hall and a diamond marks a shield. Tap the active commander to see the match report. **Orders** lists legal actions. **Hint** previews a suggestion. See [touch controls](controls.md#mobile).

[![London in landscape on a tablet](media/tablet-landscape-london.jpg)](media/tablet-landscape-london.jpg)

<img src="media/mobile-inspect-04.png" width="310" alt="Mayfair inspection showing its three troops and the five connected London districts">

## Resume a match

The app saves after each order. Choose **Local match** or the relevant campaign mission, then **Resume**. Local matches, training, daily play and each mission have separate checkpoints. Open **Save & restore** from the pause menu to name up to three snapshots. Loading one uses a separate autosave. A previous checkpoint is kept in case replay verification fails. Starting a replacement game asks for confirmation. If **Autosave unavailable** appears, leaving the game can lose progress.

Android keeps saves in local Web Storage. iOS uses app preferences. Uninstalling can remove progress. Windows saves stay separate, and the signed Android 0.4 app uses a different save area from 0.2.

## Differences from Windows

Mobile uses simpler buildings and units, its own battle effects and [graphics and sound settings](graphics-settings.md#mobile-04). It omits desktop ray tracing, Map Studio layouts and Windows save tools. The 30, 60 and 120 FPS options are targets. Physical device performance remains unverified.

[Mobile builds and test coverage](../mobile/README.md) · [Xcode instructions](../mobile/ios/Readme.md)
