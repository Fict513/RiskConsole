# Troubleshooting

[Back to README](../README.md) · [Installation](installation.md) · [System requirements](system-requirements.md)

## The Windows game cannot find maps or media

Check that `RiskConsole.exe`, `boards`, `cities`, `commanders` and `media` are in the same extracted folder. Launching inside a ZIP or moving only the executable leaves required files behind. GitHub's automatic source archives omit those files. [Install the release ZIP](installation.md#windows-x64) or [stage the data for a local build](building.md#stage-the-game-data).

## Windows graphics fail at startup

Open PowerShell in the extracted game folder and try `.\RiskConsole.exe --no-dxr`. If the game opens, try **F2 → Lighting → Graphics presets → Performance**. Note whether starting without DXR changed the result when reporting the issue.

## I cannot advance to the next phase

Use all your Draft troops and place any required town hall. In Attack, you may stop before capturing a district. Choose **Finish attacks** on Windows. On mobile, tap **Clear** if an order is selected, then **Fortify**. A transfer is optional before **End turn**.

## A commander power is unavailable

You need the Attack phase, a commander on the board and a charge left. Vale also needs a star. If your commander was captured, rehire them for two stars during Draft. [Check the power and its conditions](commanders.md).

## Android will not install the APK

Confirm Android 9 or newer, check the [download and checksum](installation.md#check-your-download) and open the signed APK from your browser or file manager. If Android asks, grant installation permission to that app. The signed preview updates the previous signed app and installs alongside 0.2. Removing an earlier app can erase its saves.

## iOS will not install from the ZIP

The ZIP contains a project for Xcode. Open it on a Mac and keep the `www` folder beside the project. [Choose a simulator or sign for your device](../mobile/ios/Readme.md).

## I cannot find my save

On Windows, open **F2 → Match → Resume latest autosave** for a local game, or press **P**, select a campaign city and press **R** for its checkpoint. Default saves are in `%LOCALAPPDATA%\RiskConsole`. On mobile, [choose the corresponding local or campaign slot](mobile.md#resume-a-match). Saves do not transfer between Windows and mobile.

## A cinematic or portrait does not play

Check [presentation settings](graphics-settings.md) for **Reduced motion** and the cinematic switches. Fast playback can skip scenes. Windows 1.6 and mobile 0.4 animate all ten commanders. Port Meridian has no city-specific films. Check that the release data is intact if a clip is missing.

## The mobile frame rate is below the selected target

The map slows down while idle. During play, the display, hardware and WebView can limit frame rate. Try **Settings → 3D graphics → Low** or switch to **2D**.

## Reporting a bug

[Open a GitHub issue](https://github.com/Fict513/RiskConsole/issues) with the build, platform, city, settings, what you did, what you expected and what happened. Include any error message. Remove private details from screenshots and logs.
