# Mobile preview

[Back to README](../README.md)

Mobile preview 0.3 runs offline on Android 9+ and iOS 16+. The Windows game rules are compiled to WebAssembly. The WebView draws a WebGL 2 city and falls back to the touch map when 3D is unavailable.

## Downloads

- [Signed Android APK](https://github.com/Fict513/RiskConsole/releases/download/mobile-v0.3/RiskConsole-0.3-Android.apk)
- [iPhone and iPad Xcode project](https://github.com/Fict513/RiskConsole/releases/download/mobile-v0.3/RiskConsole-iOS.zip)

The iOS download requires a Mac, Xcode and device signing. There is no App Store, Google Play or TestFlight listing in the current release.

## What the mobile build includes

- Campaign and local matches
- Pass-and-play for two to five local players
- Touch controls, portrait and landscape layouts, and tablet layouts
- 2D and 3D cities
- Animated commanders
- Cinematic battle effects
- Full soundtrack
- Offline play
- Low, Balanced and High graphics presets
- 30, 60 and 120 FPS targets

Actual frame rates depend on device capability, display refresh rate and WebView performance. Physical device performance remains unverified.

![Mobile home](media/mobile-home.jpg)

![Mobile commander](media/mobile-commander.jpg)

![Mobile battle](media/mobile-impact.jpg)

## Saves

Mobile saves are separate from Windows saves. Android uses local Web Storage. iOS stores the journal in app preferences. Uninstalling may remove this data.

## Differences from Windows

The mobile renderer uses simplified buildings and military miniatures. The desktop ray-tracing pipeline, Map Studio and Windows save tools are outside this build.

Build notes remain in [mobile/README.md](../mobile/README.md) and [mobile/ios/Readme.md](../mobile/ios/Readme.md).
