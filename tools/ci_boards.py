"""Stage only verified headless data in a clean checkout. Never replace local game data."""

import argparse
import hashlib
from pathlib import Path
import shutil
import subprocess
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]
URL = ("https://github.com/Fict513/RiskConsole/releases/download/v1.6-rc1/"
       "RiskConsole-1.6-rc1-Windows-x64.zip")
ARCHIVE_SHA = "4fc5030ae22814757bab07771be2a66a8beb233ffff9ec92fb33bc851ea40a5d"
FILES = {
    "boards.json": "5a1b63f5deff71322eee59bac0d94d61bf7439d77191b6be0f8b047cb498ecea",
    "rules.json": "489354797e950ecebed828d55171c5073f2cf0ac6584c13b110837fb5b74a62f",
}


def verify(path, expected):
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    if digest.hexdigest() != expected:
        raise ValueError(f"Unexpected SHA-256 for {path}. Check the release or cached data.")


def stage(destination, archive=None):
    missing = []
    for name, expected in FILES.items():
        path = destination / name
        if path.exists():
            verify(path, expected)
        else:
            missing.append(name)
    if not missing:
        print("Verified existing board data.")
        return
    with tempfile.TemporaryDirectory() as tmp:
        if archive is None:
            archive = Path(tmp) / "release.zip"
            subprocess.run(["curl.exe", "--fail", "--location", "--silent", "--show-error",
                            "--retry", "2", "--max-time", "480", "--output", archive, URL], check=True)
        verify(archive, ARCHIVE_SHA)
        with zipfile.ZipFile(archive) as package:
            for name in missing:
                path = Path(tmp) / name
                with package.open("boards/" + name) as source, path.open("xb") as target:
                    shutil.copyfileobj(source, target)
                verify(path, FILES[name])
        destination.mkdir(parents=True, exist_ok=True)
        for name in missing:
            with (Path(tmp) / name).open("rb") as source, (destination / name).open("xb") as target:
                shutil.copyfileobj(source, target)
    print("Staged verified board data.")


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--archive", type=Path, help="Use an existing 1.6-rc1 Windows ZIP")
    stage(ROOT / "build" / "boards", cli.parse_args().archive)
