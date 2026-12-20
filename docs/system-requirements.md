# System requirements

[Back to README](../README.md) · [Installation](installation.md) · [Graphics settings](graphics-settings.md)

| Platform | What you need | Approximate download |
| --- | --- | ---: |
| Windows 1.5 | Windows x64 and the complete release ZIP | 1.29 GB |
| Windows 1.6-rc1 | Windows x64 and the complete preview ZIP | 1.30 GB |
| Android 0.3 | Android 9 or newer, signed APK | 695 MB |
| iPhone and iPad 0.3 | iOS 16 or newer, a Mac with Xcode and signing for a device | 694 MB |

Allow additional space for extracted game files, installation and saves. A source build also needs [development tools and runtime data](building.md).

## Windows

The [renderer](../native/graphics.cpp) uses Direct3D 12. Optional [ray tracing](../native/lighting.cpp) checks for DXR tier 1.1 and Shader Model 6.5. You can disable it with `RiskConsole.exe --no-dxr`.

The project has no published minimum CPU, RAM or GPU model. The 1.6-rc1 [release checks](https://github.com/Fict513/RiskConsole/releases/tag/v1.6-rc1) covered all six maps at resolutions up to 3840 × 2160 with 200% scaling. Physical XInput controller testing remains outstanding.

## Android

The [app manifest](../mobile/android/AndroidManifest.xml) specifies API 28 as the minimum. Use an up-to-date Android System WebView. The preview was tested on an Android 15 emulator.

## iPhone and iPad

The [Xcode target](../mobile/ios/RiskConsole.xcodeproj/project.pbxproj) uses iOS 16.0. The download includes the game files. A simulator can run without device signing. See [iOS build instructions](../mobile/ios/Readme.md).

## Mobile graphics

The 3D city uses WebGL 2 and falls back to a touch map if unavailable. Frame rates depend on the display, device and WebView. Physical device performance and battery life remain unverified.
