#!/usr/bin/env python3
"""Validate the static website and documentation links."""

from __future__ import annotations

import json
import re
import sys
from html.parser import HTMLParser
from pathlib import Path
from urllib.parse import unquote, urlparse

ROOT = Path(__file__).resolve().parents[2]
WEBSITE = ROOT / "website"
DOCS = ROOT / "docs"

REQUIRED_PAGES = [
    "index.html",
    "features.html",
    "commanders.html",
    "cities.html",
    "gallery.html",
    "downloads.html",
    "roadmap.html",
    "docs.html",
    "404.html",
    "robots.txt",
    "sitemap.xml",
]

REQUIRED_DATA = [
    "data/commanders.json",
    "data/cities.json",
    "data/roadmap.json",
    "data/releases.json",
    "data/gallery.json",
]


class RefParser(HTMLParser):
    def __init__(self) -> None:
        super().__init__()
        self.refs: list[tuple[str, str]] = []

    def handle_starttag(self, tag: str, attrs: list[tuple[str, str | None]]) -> None:
        values = dict(attrs)
        for key in ("href", "src", "poster"):
            if values.get(key):
                self.refs.append((tag, values[key]))
        srcset = values.get("srcset")
        if srcset:
            for part in srcset.split(","):
                url = part.strip().split(" ")[0]
                if url:
                    self.refs.append((tag, url))


def fail(errors: list[str], message: str) -> None:
    errors.append(message)


def is_external(url: str) -> bool:
    parsed = urlparse(url)
    return parsed.scheme in {"http", "https", "mailto"} or url.startswith("//")


def local_target(base: Path, url: str) -> Path | None:
    if not url or url.startswith("#") or url.startswith("data:") or is_external(url):
        return None
    clean = unquote(url.split("#", 1)[0].split("?", 1)[0])
    if not clean:
        return None
    if clean.startswith("/"):
        return None
    return (base / clean).resolve()


def check_case(path: Path, errors: list[str]) -> None:
    if not path.exists():
        return
    try:
        relative = path.relative_to(ROOT)
    except ValueError:
        return
    cursor = ROOT
    for part in relative.parts:
        matches = [child.name for child in cursor.iterdir()] if cursor.is_dir() else []
        if part not in matches:
            fail(errors, f"Case-sensitive path mismatch: {path}")
            return
        cursor = cursor / part


def validate_html(errors: list[str]) -> None:
    for page in REQUIRED_PAGES:
        path = WEBSITE / page
        if not path.exists():
            fail(errors, f"Missing website file: {page}")
    for html in sorted(WEBSITE.glob("*.html")):
        text = html.read_text(encoding="utf-8")
        if "<html" not in text.lower() or 'lang="en"' not in text:
            fail(errors, f"{html.name} is missing a language declaration")
        if html.name != "404.html" and 'name="viewport"' not in text:
            fail(errors, f"{html.name} is missing a viewport meta tag")
        parser = RefParser()
        parser.feed(text)
        for _tag, url in parser.refs:
            prefix = "https://github.com/Fict513/RiskConsole/blob/main/"
            if url.startswith(prefix):
                target = local_target(ROOT, url[len(prefix):])
                if target is None or not target.is_file() or not target.is_relative_to(ROOT):
                    fail(errors, f"{html.name} missing repository target: {url}")
                else:
                    check_case(target, errors)
                continue
            target = local_target(html.parent, url)
            if target is None:
                continue
            if not target.is_relative_to(WEBSITE):
                fail(errors, f"{html.name} references a path outside website/: {url}")
                continue
            if not target.exists():
                fail(errors, f"{html.name} missing asset: {url}")
            else:
                check_case(target, errors)


def validate_json(errors: list[str]) -> None:
    for rel in REQUIRED_DATA:
        path = WEBSITE / rel
        if not path.exists():
            fail(errors, f"Missing data file: {rel}")
            continue
        try:
            data = json.loads(path.read_text(encoding="utf-8"))
        except json.JSONDecodeError as exc:
            fail(errors, f"Invalid JSON in {rel}: {exc}")
            continue
        if isinstance(data, list):
            for item in data:
                for key in ("src", "full", "portrait", "selection", "idle", "overview", "close"):
                    if item.get(key):
                        check_case(WEBSITE / item[key], errors)
        if rel.endswith("gallery.json"):
            for item in data:
                for key in ("src", "full"):
                    target = WEBSITE / item[key]
                    if not target.exists():
                        fail(errors, f"Gallery asset missing: {item[key]}")
        if rel.endswith("commanders.json"):
            if sorted(c["card"] for c in data) != list(range(10)):
                fail(errors, "The commander cards must match the ten mobile portrait slots")
            if len(data) != 10:
                fail(errors, "commanders.json must list ten commanders")
            for item in data:
                portrait = WEBSITE / item["portrait"]
                if not portrait.exists():
                    fail(errors, f"Commander portrait missing: {item['portrait']}")
                for key in ("selection", "idle"):
                    if item.get(key) and not (WEBSITE / item[key]).exists():
                        fail(errors, f"Commander media missing: {item[key]}")
        if rel.endswith("cities.json"):
            if len(data) != 6:
                fail(errors, "cities.json must list six cities")
            for item in data:
                for key in ("overview", "close"):
                    if not (WEBSITE / item[key]).exists():
                        fail(errors, f"City image missing: {item[key]}")
        if rel.endswith("releases.json"):
            fallback = data.get("fallback", {})
            for key in ("windowsStable", "windowsPreview", "android", "ios"):
                item = fallback.get(key) or {}
                expected = f"https://github.com/Fict513/RiskConsole/releases/download/{item.get('tag')}/{item.get('asset')}"
                if item.get("url") != expected or not re.fullmatch(r"[a-f0-9]{64}", item.get("sha256", "")):
                    fail(errors, f"Fallback release incomplete: {key}")


def markdown_links(path: Path) -> list[str]:
    text = path.read_text(encoding="utf-8")
    links = re.findall(r"!\[[^\]]*\]\(([^)]+)\)", text)
    links += re.findall(r"(?<!!)\[[^\]]*\]\(([^)]+)\)", text)
    links += re.findall(r'(?:src|href)="([^"]+)"', text)
    return links


def validate_markdown(errors: list[str]) -> None:
    files = [ROOT / "README.md", ROOT / "CHANGELOG.md", ROOT / "ROADMAP.md", ROOT / "CONTRIBUTING.md"]
    files += sorted(DOCS.glob("*.md"))
    files += [ROOT / "mobile/README.md", ROOT / "mobile/ios/Readme.md"]
    for path in files:
        if not path.exists():
            fail(errors, f"Missing documentation file: {path.relative_to(ROOT)}")
            continue
        for url in markdown_links(path):
            if url.startswith("#") or is_external(url):
                continue
            target = local_target(path.parent, url)
            if target is None:
                continue
            if not target.exists():
                fail(errors, f"{path.relative_to(ROOT)} missing link: {url}")
            else:
                check_case(target, errors)


def main() -> int:
    errors: list[str] = []
    validate_html(errors)
    validate_json(errors)
    for css in (WEBSITE / "css").glob("*.css"):
        for ref in re.findall(r"""url\(["']?([^"')]+)""", css.read_text(encoding="utf-8")):
            target = local_target(css.parent, ref)
            if target:
                if not target.is_file() or not target.is_relative_to(WEBSITE):
                    fail(errors, f"{css.name} missing local asset: {ref}")
                else:
                    check_case(target, errors)
    validate_markdown(errors)
    if errors:
        print("Validation failed:")
        for error in errors:
            print(f"- {error}")
        return 1
    print("Website and documentation validation passed.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
