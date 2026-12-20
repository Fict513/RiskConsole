# Architecture

[Back to README](../README.md) · [Build and test](building.md) · [Seat protocol](../SEAT_PROTOCOL.md)

## From player input to a battle result

Both clients use the same C++17 simulation. Follow an attack through these files to see where a change belongs.

1. [Windows play controls](../native/play.cpp) or the [mobile touch panel](../mobile/web/game.js) select an origin, target and dice limit. Mobile sends the order through the [WebAssembly bridge](../mobile/core/bridge.cpp).
2. [Order validation](../native/orders.cpp) checks the active player, phase, ownership, route and amount. The same rules govern available actions.
3. [Match](../native/match.cpp) resolves dice, powers, occupation and victory. [Strategy](../native/strategy.cpp) provides computer decisions and suggestions. [Campaign code](../native/campaign.cpp) tracks the objectives defined in [campaign data](../native/campaign_data.h).
4. [Windows presentation](../native/presentation.cpp) and the [mobile renderer](../mobile/web/city.js) display the recorded outcome. Camera movement, animation settings and playback speed must leave orders and random draws unchanged.

## Data and saves

Windows loads boards, 3D geometry, commanders and media beside the executable. [Runtime setup](building.md#stage-the-game-data) covers the files omitted from source archives. The [mobile generator](../mobile/core/generate.py) embeds board topology and rules in the WebAssembly build. District and link order affect simulation behaviour.

[Windows saves](../native/save.cpp) and [mobile journals](../mobile/web/game.js) are separate. Mobile reconstructs a match from options, seed and accepted orders, then checks its history. Different C++ standard libraries can produce different deals for the same seed. For offline bots, use the [seat protocol](../SEAT_PROTOCOL.md).

## Presentation and distribution

- [Windows build](../build.cmd) compiles shaders, version resources and native code. The [packager](../tools/package_build.py) checks the staged runtime files and version.
- [Mobile build](../mobile/build.py) compiles the shared engine with Emscripten, prepares the offline WebView bundle and optionally packages Android or Xcode projects.
- [Vale portrait sources](../assets/commanders/vale/README.md), [screenshots](screenshots/) and [documentation media](media/) serve different purposes. Keep source assets separate from optimised website images.
- [GitHub Pages](pages.md) publishes the static [website](../website/). Its [release data](../website/data/releases.json) supplies fallback download links when the release API is unavailable.
