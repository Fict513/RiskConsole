# Installation

[Back to README](../README.md) · [System requirements](system-requirements.md) · [Troubleshooting](troubleshooting.md)

Choose a **release package** below. GitHub’s automatic **Source code** archives omit the maps and media needed to play. To verify your download, [check the SHA-256 checksum](#check-your-download) before opening the file.

## Windows x64

| Edition | Download | Choose this if… |
| --- | --- | --- |
| Stable 1.5 | [RiskConsole-1.5-Windows-x64.zip](https://github.com/Fict513/RiskConsole/releases/download/v1.5/RiskConsole-1.5-Windows-x64.zip) | You want the stable Windows game. |
| Preview 1.6 | [RiskConsole-1.6-Windows-x64.zip](https://github.com/Fict513/RiskConsole/releases/download/v1.6/RiskConsole-1.6-Windows-x64.zip) | You want the expanded campaign, photo mode and all ten animated commanders. |

1. Right-click the ZIP and choose **Extract All**. Use a separate folder for each version.
2. If you are switching builds, save a named copy of an in-progress custom match with **Ctrl+Shift+S** in the old build before continuing. Both builds use `%LOCALAPPDATA%\RiskConsole`.
3. Open the extracted folder and run `RiskConsole.exe`. Keep `boards`, `cities`, `commanders` and `media` beside it.

## Android mobile 0.4

1. Download the signed [RiskConsole-0.4-Android.apk](https://github.com/Fict513/RiskConsole/releases/download/mobile-v0.4/RiskConsole-0.4-Android.apk) on a device running Android 9 or newer.
2. Open the file. If Android prompts you to allow installs from your browser or file manager, check the file and source before granting access.
3. Choose **Install**, then **Open**. You can turn off that installation permission again afterwards.

This APK upgrades the earlier signed preview in place. The signed app uses `com.fict513.riskconsole.mobile` and installs alongside preview 0.2. Keep the old app installed if you want to keep its saves.

## iPhone and iPad mobile 0.4

The download is an **Xcode project** for iOS 16 or newer. There is no installable IPA or TestFlight invitation in this release.

1. On a Mac, download and extract [RiskConsole-iOS.zip](https://github.com/Fict513/RiskConsole/releases/download/mobile-v0.4/RiskConsole-iOS.zip).
2. Keep the `www` folder beside `RiskConsole.xcodeproj` and open the project in Xcode.
3. Select the RiskConsole target and an iOS 16 or newer simulator. To use a device, select a development team under **Signing & Capabilities** and sign the build.
4. Run the app. See the [Xcode guide](../mobile/ios/Readme.md) for additional build instructions.

## Check your download

Compare the file's SHA-256 value with the published value for that exact release. On Windows, open PowerShell in your download folder and substitute the file name as needed.

```powershell
Get-FileHash -Algorithm SHA256 -LiteralPath .\RiskConsole-1.5-Windows-x64.zip
```

On macOS, run `shasum -a 256 RiskConsole-iOS.zip` in the folder containing the ZIP.

| Published checksums | SHA-256 |
| --- | --- |
| [Windows 1.5 release notes](https://github.com/Fict513/RiskConsole/releases/tag/v1.5) | `97c749f7cfbee6df5b35d1ea8fcdc7b67972d84fe504847f0dff2dc67113d906` |
| [Windows 1.6](https://github.com/Fict513/RiskConsole/releases/download/v1.6/SHA256SUMS.txt) | `64d6da5f6636e769e062df52bdbdb8a91c12f88b864dc7288f9ae79f270a1070` |
| [Android 0.4](https://github.com/Fict513/RiskConsole/releases/download/mobile-v0.4/SHA256SUMS.txt) | `d13f72188ccbf3b2cf6f1f8474319a9633245674b4937b993853dcb2a1996ea0` |
| [iOS 0.4](https://github.com/Fict513/RiskConsole/releases/download/mobile-v0.4/SHA256SUMS.txt) | `88bf3cb8d25b0872f36d2c219a30ae9f05457acf3cc4fec6813d7e1f8f27ad0c` |

Letter case does not matter. If the values differ, download the matching package again from [GitHub Releases](https://github.com/Fict513/RiskConsole/releases) before installing.

[Play your first battle in London →](getting-started.md)
