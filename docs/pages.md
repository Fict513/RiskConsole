# GitHub Pages

[Back to README](../README.md)

The official site is intended for:

https://fict513.github.io/RiskConsole/

## What the workflow does

`.github/workflows/pages.yml` validates the website on pull requests and on changes that reach `main`. After validation, pushes to `main`, manual runs, and published releases can deploy the `website` folder through GitHub Pages.

Pull requests are validated and are not deployed.

## Remaining repository setting

GitHub Pages is currently disabled for this repository. After this work reaches `main`, a repository administrator should:

1. Open **Settings → Pages**.
2. Set **Source** to **GitHub Actions**.
3. Re-run the **GitHub Pages** workflow if the first deploy happened before Pages was enabled.

The site uses relative paths so it works under the `/RiskConsole/` project subdirectory.

## Local preview

```sh
python3 -m http.server 8080 --directory website
```

To check the project subdirectory locally, serve the repository root and open `/website/`, or copy `website` to a folder named `RiskConsole`.
