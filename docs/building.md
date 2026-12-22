# Building from source

[Back to README](../README.md) · [Architecture](architecture.md) · [Contributing](../CONTRIBUTING.md)

Run commands from the checkout root. If you only want to play, [install a release](installation.md).

## Stage the game data

Both clients need files from the [Windows 1.6-rc1 ZIP](https://github.com/Fict513/RiskConsole/releases/download/v1.6-rc1/RiskConsole-1.6-rc1-Windows-x64.zip). [Check the RC1 archive](https://github.com/Fict513/RiskConsole/releases/download/v1.6-rc1/SHA256SUMS.txt), extract it separately and copy these four complete directories into `build/`. Preserve any local game data you have already staged.

```text
build/
  boards/       boards.json, rules.json, art/
  cities/       London.bin, facilities.bin, …
  commanders/   vale.png, vale/, …
  media/        clips/, clips.txt, sound.pcm, score.pcm, …
```

The game reads `build/boards/boards.json` directly. Avoid an extra directory level between `build/` and the data folders. [The iOS workflow](../.github/workflows/mobile-ios.yml) shows the equivalent extraction using `unzip`.

## Windows

Install Python 3.9+ as `python` on PATH. Both clients run `tools/expansion.py` to build the Oslo, Tokyo and Dubai districts and stage the new commander art and audio. Use Visual Studio x64 C++ build tools and a Windows SDK with C++/WinRT, `fxc` and `dxc`. The [build script](../build.cmd) finds Visual Studio with `vswhere`, compiles the shaders, resources and C++17 code, then produces `build\RiskConsole-1.7.exe`. It also stages the London example and [Vale clips](../assets/commanders/vale/README.md).

```powershell
.\build.cmd
.\build\RiskConsole-1.7.exe
```

### Check the local build

The [launcher](../native/viewer.cpp) expects the test flag first, followed by a report path. Close the game before running the checks. In PowerShell, pipe the GUI executable to `Out-Null` to wait for each run.

```powershell
$exe = '.\build\RiskConsole-1.7.exe'
& $exe --simulate build\simulation.txt | Out-Null
& $exe --seat-check build\seat-check.txt | Out-Null
```

Check each report and the process exit status. For changes to rendering, input or presentation, also run the desktop check with the complete runtime data on an interactive Windows desktop.

```powershell
& $exe --verify build\verification.txt build\preview.bmp | Out-Null
```

### Create a local portable ZIP

With Python 3.9 or newer, run the [packager](../tools/package_build.py) after building and staging the data.

```powershell
python -B tools\package_build.py --focus
```

The script checks the version and required files, packages the executable as `RiskConsole.exe` and writes `build\RiskConsole-1.7-Windows-x64.zip`. It replaces any existing archive of that name in `build/`. Publishing is a separate step.

## Mobile

After staging the same data, install Python 3.10+, Node.js, FFmpeg with libx264 and AAC support and an activated Emscripten SDK. See [mobile build and test instructions](../mobile/README.md#build-from-the-game-checkout) for Android SDK and JDK requirements.

```sh
python -B mobile/build.py
node mobile/test-core.cjs
```

This produces the offline client in `build/mobile/www/`. Add `--android` to the Python command for a debug APK or `--ios` for an Xcode project with data. You can combine both flags. [Compiling the iOS app](../mobile/ios/Readme.md) requires Xcode on a Mac.

## Website

The [GitHub Pages guide](pages.md) describes local preview and deployment. The static site can be checked without building the game.

```sh
python -B website/tools/validate.py
```
