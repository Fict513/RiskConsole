# RiskConsole for iPhone and iPad

Player installation notes are in [docs/installation.md](../../docs/installation.md). The current release is an Xcode project. It is not an App Store or TestFlight listing.

Unzip the complete archive on a Mac. Keep the www folder alongside RiskConsole.xcodeproj. All game content is included for offline play.

Open RiskConsole.xcodeproj in Xcode and run the RiskConsole target on an iOS 16 or newer simulator. For a device, select your team under Signing & Capabilities and use a unique bundle identifier if the development team requires it. An app icon and privacy manifest are included. Signing credentials are separate.

For an unsigned simulator build from this directory run

```sh
xcodebuild -project RiskConsole.xcodeproj -target RiskConsole -configuration Debug -sdk iphonesimulator CODE_SIGNING_ALLOWED=NO build
```

Verify touch selection, safe areas in both orientations, sound, pause, and recovery after closing and reopening the app. Try a local match and a campaign mission to check that each resumes independently. The original Windows saves use a different format.

## GitHub Actions and TestFlight

**Mobile iOS** verifies the Windows data archive, rebuilds the shared engine and media, checks the simulation and compiles the packaged project for both simulator and device without signing. Download the Xcode project from the run's artifacts. No ordinary push or pull request can trigger the upload job.

For an optional TestFlight upload, register `com.fict513.riskconsole` for the team and create its App Store Connect app record. Configure the GitHub environment `testflight` with required reviewers, restrict deployment to main and add four environment secrets. Use a team API key with permission to manage signing and upload builds.

| Environment secret | Value |
| --- | --- |
| APPLE_TEAM_ID | Developer team ID |
| ASC_ISSUER_ID | App Store Connect issuer ID |
| ASC_KEY_ID | API key ID |
| ASC_KEY_P8 | Complete private key contents with line breaks |

Run **Mobile iOS** manually on main with **testflight** checked to request upload. The upload job uses automatic signing and deletes the temporary API key on exit. Review processing, compliance and tester access in App Store Connect before distributing. No keys are bundled.
