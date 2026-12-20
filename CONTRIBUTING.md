# Contributing

[Back to README](README.md) · [Architecture](docs/architecture.md) · [Build instructions](docs/building.md)

## Reporting a problem

Check the [troubleshooting guide](docs/troubleshooting.md), then [open an issue](https://github.com/Fict513/RiskConsole/issues). Include the platform, game version, city, rules, player setup and the steps that reproduce the problem. For a simulation issue, include the seed if known. Review any attached journals for private notes.

## Guides and website

Keep player instructions in [docs](docs/) and the static site in [website](website/). Check control names against the corresponding client. When changing a city, commander or download, update the relevant guide and [site data](website/data/) together. Use captures from the game and distinguish test observations from hardware requirements.

From the checkout root, build the site and start a local preview. The build validates the guides and includes the mobile portrait renderer and artwork.

```sh
python3 -B website/tools/build.py
python3 -m http.server 8080 --bind 127.0.0.1 --directory build/pages/public
```

On Windows, use `python` if that is the installed command. Open [the local preview](http://127.0.0.1:8080/RiskConsole/) at phone and desktop widths. Check links and images, including filename case. See [GitHub Pages](docs/pages.md) for deployment.

## Game changes

- Keep simulation decisions independent of rendering, camera position and playback speed. Update the relevant regression test with a fix.
- Check [Windows builds and tests](docs/building.md), [mobile tests](mobile/README.md) and [iOS compilation](mobile/ios/Readme.md) as applicable.
- Preserve saves and replay compatibility. For changes to bot messages, review the [seat protocol](SEAT_PROTOCOL.md).
- Keep packages, signing keys, keystores and credentials out of commits. Leave published releases unchanged.

## Pull requests

Explain what changed and how to reproduce it. List checks you ran, any skipped checks and which devices or input methods you actually tested. Include a screenshot for visible changes when useful.
