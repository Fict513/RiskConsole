# RiskConsole mobile preview 0.3

Player notes for this preview are also in [docs/mobile.md](../docs/mobile.md) and [docs/installation.md](../docs/installation.md). The official website is [https://fict513.github.io/RiskConsole/](https://fict513.github.io/RiskConsole/).

The Android and iOS apps run offline. Emscripten builds the Windows game's C++17 Match, campaign, strategy and order validation code into WebAssembly. The WebView draws a WebGL 2 city from the original meshes and falls back to the touch map when 3D is unavailable. Each package is about 695 MB.

## Get the preview

- **Android 9 or newer** — [Download the release-signed APK](https://github.com/Fict513/RiskConsole/releases/download/mobile-v0.3/RiskConsole-0.3-Android.apk) and open it on your device. Android may ask you to allow installation from your browser or file manager. Tested on an Android 15 emulator. The release package installs alongside the earlier debug preview. Each app has independent saves.
- **iPhone and iPad** — [Download the Xcode project with game data](https://github.com/Fict513/RiskConsole/releases/download/mobile-v0.3/RiskConsole-iOS.zip). Follow the [Mac build instructions](ios/Readme.md) for iOS 16 or newer. Device builds require signing. The GitHub workflow builds for simulator and device without signing. Physical device testing is pending.

The [release page](https://github.com/Fict513/RiskConsole/releases/tag/mobile-v0.3) includes SHA-256 checksums. Both downloads include the game data. The automatic GitHub source archives require additional data to build.

| Choose a commander | Set the dice limit | Watch the result |
| --- | --- | --- |
| ![Mateo Rojas](../docs/screenshots/mobile-commander.png) | ![Touch controls in London](../docs/screenshots/mobile-orders.png) | ![Battle in Knightsbridge](../docs/screenshots/mobile-impact.png) |

## Play

- Choose **Local match** to play against the computer. Under **Match setup**, choose two to five local players for pass-and-play or **Watch AI** to observe. The first player picks a commander. Other seats are filled automatically.
- Pick **Campaign** to play the five missions. Medals unlock more cities. Local matches and each campaign mission have independent autosaves. Starting a replacement match asks first.
- Pinch or use **+** and **−** to zoom, drag to pan, twist two fingers to rotate and tap **Fit** to reset. At close zoom the center of each occupied district shows troops or a facility. The counter gives the exact troop total. Tap **2D** or **3D** to switch views.
- Tap an eligible district, use the − and + controls or choose an exact amount, then confirm. To attack, pick the source, then a highlighted target. The dice control sets a maximum. Tracers and loss indicators use the engine's recorded battle data.
- **Orders** lists every available command, including facilities, powers, offers, military actions and council choices. **Hint** previews a legal suggestion. Tap the commander for the standings. The menu pauses AI turns and offers speed and sound controls.

The mobile journal replays the original options, seed and accepted commands. It is separate from desktop saves because different C++ standard libraries can deal different starting positions. Android uses local Web Storage on a private origin. iOS persists the journal in app preferences. Uninstalling may remove this data.

## Presentation

- All ten commanders have selection and idle animations. Anika Vale uses two recorded clips with a headset cue. The other nine use the ink illustrations on animated WebGL meshes with individual head movements, breathing and blinks. **Replay animation** opens a larger portrait. Reduced motion or missing WebGL keeps the still image.
- During a battle the camera follows the action for 1.9 seconds, then returns to the previous angle. Troops, tracers, impact lights, explosions and smoke use the recorded result. Interacting with the camera interrupts the sequence. Fast forward and reduced motion skip it.
- Under **Settings**, select Low, Balanced or High to adjust scene resolution, shadow detail, particles and water animation. Choose a 30, 60 or 120 FPS target for 3D interactions and combat. Balanced at 60 is the default. Actual frame rates depend on the display, hardware and WebView. The idle map updates more slowly to save power.
- **Settings** on the menu or **Presentation & soundtrack** during a game controls music, movie playback, captions, phase videos and reduced motion. Music starts after the first interaction. **Listen to soundtrack** plays any of the ten recordings. Close to resume dynamic music.
- Movies follow the desktop event sequences for introductions, campaign objectives, borough captures, eliminations, town halls and endings. Use **Pause** or **Skip** during playback. Port Meridian has no city-specific movie set in the original catalog. Fast forward suppresses automatic sequences.
- All 236 indexed film and phase clips retain their original H.264 video. The build mixes timed film effects and briefing dialogue from the PCM bank into AAC. The ten unique music takes retain their full duration and stereo layout at 48 kHz, encoded as 192 kb/s AAC. The Android client streams local files with byte-range support. iOS uses AVAudioPlayer for the music mix.

## Build from the game checkout

Use Python 3.10+, Node.js and an activated Emscripten SDK. The tested compiler was Emscripten 4.0.23. The build also recognizes an unpacked Windows release at `build/mobile/sdk/install/emscripten/em++.py`. Run from the checkout root.

Stage the matching game data under `build/` as described in the desktop README. Supply the complete `boards`, `commanders`, `cities` and `media` folders, including all clips, captions, indexes and PCM banks. Use FFmpeg with AAC support on the path or set `FFMPEG` to its executable. The media test also uses NumPy.

```sh
python -B mobile/build.py --ios --android
node mobile/test-core.cjs
node mobile/test-touch.cjs
python -B mobile/city.py
node mobile/test-city.cjs
node mobile/test-presentation.cjs
node mobile/test-preview.cjs
python -B mobile/test-media.py
python -B mobile/test-packages.py
```

Omit either platform flag to skip that package. With no flags the script only produces `build/mobile/www`. Use `--reuse-engine` only when the C++ sources, boards and rules are unchanged. The UI tests require Playwright. Set `CHROMIUM` to a Chromium browser with AAC and H.264 playback for presentation testing. The isolated city test accepts `CHROMIUM_PATH`.

### Android

Use JDK 17 or later with `JAVA_HOME`, Android platform 35 and build-tools 35.0.0 under `ANDROID_HOME`. Set `ANDROID_BUILD_TOOLS` if the build tools have a different location. The local Windows build also supports the SDK archives unpacked as `build/mobile/sdk/android-35` and `build/mobile/sdk/android-15`, respectively, when `ANDROID_HOME` is unset.

The resulting `build/mobile/RiskConsole-debug.apk` targets Android 15 with a minimum API of 28. Use an up-to-date Android System WebView. The local test key is in `build/mobile/debug.keystore`. Keep it for compatible debug upgrades. The signed release uses the separate application ID `com.fict513.riskconsole.mobile`.

For release builds use `python -B mobile/build.py --android --ios --release` with `RISK_KEYSTORE` set to a PKCS12 file containing the alias `riskconsole` and `RISK_STORE_PASS` supplied by a secret store. Verify both packages with `python -B mobile/test-packages.py --release`.

On Windows with PowerShell 7.2+, `./mobile/android/sign.ps1 -Create` generates a new signing identity once for a new distribution. Run the script without arguments to reuse it. The private key and Windows user-encrypted password stay under `%LOCALAPPDATA%/RiskConsole/Signing`. Keep a secure independent backup of the key and its password. A new identity cannot sign updates to the existing release.

### iPhone and iPad

Transfer `build/mobile/RiskConsole-iOS.zip` to a Mac and extract it. Open RiskConsole.xcodeproj and select the simulator or a development team and device. The archive contains the complete game bundle. Building directly from this checkout instead uses the files in `build/mobile/www`. See [Xcode instructions](ios/Readme.md).

## Scope and verification

The mobile renderer uses simplified buildings and military miniatures, mobile lighting, shadows and animated water. The desktop ray-tracing pipeline, elaborate live combat choreography, general gameplay commentary, Map Studio and Windows save/replay tools are outside this build.

The engine tests exercise all six boards, five missions, nine phases and 18 order types. They verify forecasts, rejected inputs and restoring a journal. Touch tests cover four viewport sizes, map taps, commander selection, a roll, resume, campaign separation and pausing AI. The tablet case simulates the iOS message transport in Chromium. Archive checks compare the embedded files and inspect the Xcode references. See [iOS compilation and optional TestFlight setup](ios/Readme.md). Frame target checks use simulated display timestamps. Physical refresh rates and battery life are unverified.
