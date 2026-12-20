# Troubleshooting

[Back to README](../README.md)

## The Windows game opens without maps or media

You probably launched a source checkout or a Source code archive. Those archives omit `boards`, `cities`, `commanders` and `media`. Use a release ZIP, or copy those folders from a matching Windows package.

## Windows starts, then graphics fail

Try `RiskConsole.exe --no-dxr`. Ray tracing is optional and needs compatible hardware. You can also switch to the Performance preset.

## Android will not install the APK

Allow installation from the browser or file manager if Android asks. Confirm the file is `RiskConsole-0.3-Android.apk` from the mobile-v0.3 release. This preview is not on Google Play.

## iOS will not install from the ZIP

The ZIP is an Xcode project, not an IPA. Extract it on a Mac, open it in Xcode, and sign a device build. Simulator builds do not produce an App Store install.

## Saves are missing after switching platforms

Windows and mobile saves use different storage. Mobile 0.3 also keeps saves separate from mobile 0.2.

## A cinematic or portrait does not play

Enable cinematics if they were turned off. Reduced motion replaces automatic animation with still presentation. Missing or damaged media also falls back to a still portrait.

## Mobile frame rate is below the selected target

The 30, 60 and 120 FPS values are targets. Display refresh rate, device capability and WebView performance can limit the actual rate.

## Reporting a bug

Open a [GitHub issue](https://github.com/Fict513/RiskConsole/issues) with the platform, version, and what happened.
