# GitHub Pages

[Visit the website](https://fict513.github.io/RiskConsole/) · [Deployment history](https://github.com/Fict513/RiskConsole/actions/workflows/pages.yml) · [Back to README](../README.md)

## Preview locally

Run these commands from the repository root with Python 3.10 or later.

```sh
python3 -B website/tools/build.py
python3 -m http.server 8080 --bind 127.0.0.1 --directory build/pages/public
```

Open [the local site](http://127.0.0.1:8080/RiskConsole/). Use the project prefix so links, images and the custom 404 work the same way as on GitHub. Run the build again after editing the source. Use a fresh output directory after renaming or removing files.

The build validates links, data and assets. It stages the static files in `build/pages/public/RiskConsole/`, including the game's existing mobile portrait renderer and commander sheet. The website uses those two files only after a visitor asks to play an illustrated portrait. The build excludes the site tools, game packages, local settings and signing material.

| Desktop | Phone |
| --- | --- |
| [![Wide homepage with Anika Vale and the download and gameplay links](media/website-desktop.jpg)](media/website-desktop.jpg) | <img src="media/website-mobile.jpg" width="164" alt="Phone homepage with commander selector and platform shortcuts"> |

## Check the site

Run `python3 -B website/tools/validate.py` for a quick check without staging. For browser tests, install Playwright for Node.js and Chromium in your test environment, start the local preview, then run the following in a second terminal.

```sh
node website/tools/smoke.cjs http://127.0.0.1:8080/RiskConsole/
```

The test accepts a `CHROMIUM` environment variable for a local Chromium-compatible browser with H.264 playback. It checks layouts, keyboard navigation, galleries, animations, captions and download selection without downloading the game.

## Publish

[The workflow](../.github/workflows/pages.yml) builds and validates pull requests that touch the presentation. Only pushes and manual runs on `main` can deploy. The deployment job publishes the validated artifact to the `github-pages` environment. In **Settings → Pages**, the source should be **GitHub Actions**. To retry a deployment, run **GitHub Pages** on `main` and inspect the deployment URL.

## Web fonts

The Latin WOFF2 files come from [Google Fonts](https://fonts.googleapis.com/css2?family=Barlow+Condensed:wght@600;700;800&family=Source+Sans+3:wght@400..700&display=swap). Keep the [Barlow Condensed](../website/assets/fonts/barlowcondensed-OFL.txt) and [Source Sans 3](../website/assets/fonts/sourcesans3-OFL.txt) license files alongside them.

## Keep content current

- **Releases** — The download page queries public GitHub Releases on each visit. It chooses Windows stable, Windows preview, Android and iOS separately. Keep the fallback URLs, sizes, dates and SHA-256 hashes in [releases.json](../website/data/releases.json) aligned with [the installation guide](installation.md), the README and the links shown without JavaScript. A release tag does not rebuild the website from older code.
- **Gameplay** — Check the [cities](../website/data/cities.json), [commanders](../website/data/commanders.json) and [gallery](../website/data/gallery.json) against the game and the relevant release before changing captions. The London video combines a mobile 0.3 match with two London cinematics and the attack score. Keep its [English captions](../website/assets/videos/london.vtt) in sync with the edit.
- **Roadmap** — Update [ROADMAP.md](../ROADMAP.md) and [the website data](../website/data/roadmap.json) together. Keep tentative ideas separate from confirmed plans.
