# Building from source

[Back to README](../README.md)

## Windows

Use Visual Studio x64 C++ build tools, a Windows SDK with C++/WinRT, and the `fxc` and `dxc` shader compilers. Packaging scripts need Python 3.9 or newer.

From the repository root:

```powershell
.\build.cmd
```

This produces `build\RiskConsole-1.6-rc1.exe`. Copy `boards`, `cities`, `commanders` and `media` from a matching Windows release into `build\`, then run the executable.

To package:

```powershell
python -B tools\package_build.py --focus
```

The source includes Vale clips. Keep `build\commanders\vale` when assembling a portable game.

## Mobile

Mobile builds need Python 3.10+, Node.js and an activated Emscripten SDK. Stage the matching game data under `build\` first. See [mobile/README.md](../mobile/README.md).

```sh
python -B mobile/build.py --ios --android
```

iOS project notes are in [mobile/ios/Readme.md](../mobile/ios/Readme.md). The TestFlight upload workflow remains manually controlled.

## Website

The website is static. From the repository root:

```sh
python3 -m http.server 8080 --directory website
```

GitHub Pages publishes the `website` folder. See [pages.md](pages.md).
