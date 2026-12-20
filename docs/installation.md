# Installation

[Back to README](../README.md)

Download packages from [GitHub Releases](https://github.com/Fict513/RiskConsole/releases). The automatic **Source code** archives omit the maps and media required to play.

## Windows x64 stable 1.5

1. Download [RiskConsole-1.5-Windows-x64.zip](https://github.com/Fict513/RiskConsole/releases/download/v1.5/RiskConsole-1.5-Windows-x64.zip).
2. Right-click the ZIP and choose **Extract All**.
3. Open the extracted folder and run `RiskConsole.exe`.
4. Keep `boards`, `cities`, `commanders` and `media` beside the executable.

SHA-256: `97c749f7cfbee6df5b35d1ea8fcdc7b67972d84fe504847f0dff2dc67113d906`

The hash is published in the [1.5 release notes](https://github.com/Fict513/RiskConsole/releases/tag/v1.5).

## Windows x64 preview 1.6-rc1

1. Download [RiskConsole-1.6-rc1-Windows-x64.zip](https://github.com/Fict513/RiskConsole/releases/download/v1.6-rc1/RiskConsole-1.6-rc1-Windows-x64.zip).
2. Extract the entire archive and run `RiskConsole.exe`.
3. Confirm the checksum in [SHA256SUMS.txt](https://github.com/Fict513/RiskConsole/releases/download/v1.6-rc1/SHA256SUMS.txt).

SHA-256: `4fc5030ae22814757bab07771be2a66a8beb233ffff9ec92fb33bc851ea40a5d`

This preview adds Anika Vale's selection and idle animation. It is not the stable release.

## Android mobile 0.3

1. Download [RiskConsole-0.3-Android.apk](https://github.com/Fict513/RiskConsole/releases/download/mobile-v0.3/RiskConsole-0.3-Android.apk).
2. Open the APK on an Android 9 or newer device.
3. If Android asks, allow installation from your browser or file manager.
4. Confirm the checksum in [SHA256SUMS.txt](https://github.com/Fict513/RiskConsole/releases/download/mobile-v0.3/SHA256SUMS.txt).

SHA-256: `29d4fd13a2598cd2fc8de645d604f543ece224d2c97456232240ffff4d71d989`

The signed 0.3 app uses application ID `com.fict513.riskconsole.mobile` and installs alongside the earlier 0.2 preview. Each app keeps separate saves. This is not a Google Play listing.

## iPhone and iPad mobile 0.3

1. Download [RiskConsole-iOS.zip](https://github.com/Fict513/RiskConsole/releases/download/mobile-v0.3/RiskConsole-iOS.zip).
2. Extract the archive on a Mac. Keep the `www` folder beside `RiskConsole.xcodeproj`.
3. Open the project in Xcode.
4. Run it on an iOS 16 or newer simulator, or select a development team and sign it for a device.

SHA-256: `ecaa6da880764830420e1519718cf588607b441dbadc6b6c36f818daf321d1c9`

The current release includes no IPA, TestFlight invitation or App Store listing. Device builds require signing. See [mobile/ios/Readme.md](../mobile/ios/Readme.md).

## After installation

Continue with [getting-started.md](getting-started.md).
