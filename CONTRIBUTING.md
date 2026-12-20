# Contributing

[Back to README](README.md)

Thank you for helping with Risk Urban Assault.

## Before you start

- Keep gameplay, platform and release claims tied to the repository or a published GitHub release.
- Do not invent screenshots, supported features, store availability, performance results or release dates.
- Do not commit game packages, signing keys, keystores or private credentials.
- Leave published releases unchanged.

## Documentation and website

Player guides live in `docs/`. The static website lives in `website/`. If you change a commander ability, city bonus or download link, update the matching Markdown page and the website data files.

Serve the website locally from the `website` folder:

```sh
python3 -m http.server 8080 --directory website
```

Then open `http://127.0.0.1:8080/`.

## Game changes

Windows and mobile build steps are in [docs/building.md](docs/building.md), [mobile/README.md](mobile/README.md) and [mobile/ios/Readme.md](mobile/ios/Readme.md).

## Pull requests

Describe what changed, how you checked it, and any remaining limitation. Documentation and website pull requests should keep existing player links working.
