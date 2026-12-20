# Architecture

[Back to README](../README.md)

## Native Windows game

`native/` contains the C++ game, campaign data, match rules, rendering, audio and presentation. `build.cmd` compiles shaders and the Windows executable. `tools/package_build.py` creates the portable ZIP.

The game loads city boards, 3D city data, commander art and media from folders beside the executable. Those large runtime folders are distributed in the Windows release packages, not in the source archives.

## Rules and commanders

Faction names, commander names and ability text live in `native/match.cpp`. Campaign missions and medal unlocks live in `native/campaign_data.h`. City districts and borough bonuses live in the board data shipped with the game.

## Mobile client

`mobile/` builds the shared C++ rules to WebAssembly and packages an offline WebView app for Android and iOS. `mobile/web/` contains the touch interface, city renderer and media playback. Saves stay on the device and are separate from Windows saves.

## Presentation assets

Commander ink art is in `assets/commanders-ink.png` and related portrait files. Vale's recorded clips are documented in `assets/commanders/vale/README.md`. Existing Windows screenshots are in `docs/screenshots/`. Optimised presentation images are in `docs/media/`.

## Website

`website/` is a static HTML, CSS and JavaScript site for GitHub Pages. Release metadata is loaded from the public GitHub Releases API, with verified fallback links in `website/data/releases.json`.

## Offline tools

[SEAT_PROTOCOL.md](../SEAT_PROTOCOL.md) documents the local seat protocol for offline bot matches. No model, API key or server is required.
