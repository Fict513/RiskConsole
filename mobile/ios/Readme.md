# RiskConsole for iPhone and iPad

Unzip the complete archive on a Mac. Keep the www folder alongside RiskConsole.xcodeproj. All game content is included for offline play.

Open RiskConsole.xcodeproj in Xcode and run the RiskConsole target on an iOS 16 or newer simulator. For a device, select your team under Signing & Capabilities and use a unique bundle identifier if the development team requires it. This is a development project without a signing identity or App Store artwork.

For an unsigned simulator build from this directory run

```sh
xcodebuild -project RiskConsole.xcodeproj -target RiskConsole -configuration Debug -sdk iphonesimulator CODE_SIGNING_ALLOWED=NO build
```

Verify touch selection, safe areas in both orientations, sound, pause, and recovery after closing and reopening the app. Try a local match and a campaign mission to check that each resumes independently. The original Windows saves use a different format.
