#!/usr/bin/env python3
"""Validate the project and stage just the public files under the Pages prefix."""

import shutil
from pathlib import Path

from validate import ROOT, WEBSITE, main as validate

DEST = ROOT / "build" / "pages" / "public" / "RiskConsole"


def main():
    if validate():
        return 1
    # Only publish the static site and the two shared mobile portrait resources.
    # CI starts with an empty build directory. Do not publish tools or game builds.
    for name in ("assets", "css", "data", "js"):
        shutil.copytree(WEBSITE / name, DEST / name, dirs_exist_ok=True)
    for page in (*WEBSITE.glob("*.html"), WEBSITE / "robots.txt", WEBSITE / "sitemap.xml"):
        shutil.copy2(page, DEST / page.name)
    shutil.copy2(ROOT / "mobile/web/portraits.js", DEST / "js")
    shutil.copy2(ROOT / "assets/commanders-ink.png", DEST / "assets/images")
    print(f"Staged site at {DEST}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
