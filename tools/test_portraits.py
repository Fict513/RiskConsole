"""Exercise portrait staging and portable inventory without touching the real build."""

import os
from pathlib import Path
import subprocess
import tempfile
import unittest

import package_build


STAGE = Path(__file__).resolve().with_name("stage_portraits.ps1")
PAIR = b"selection 128 24 1 -\r\nidle 120 24000 1001 -\r\n"
FULL = b"full 288 24 1 -\r\n"


def write(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)


class PortraitAssets(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.addCleanup(os.chdir, Path.cwd())
        os.chdir(temporary.name)
        self.source = Path("assets/commanders")
        self.build = Path("build")
        self.expected = set()
        for key, catalog in (("vale", PAIR + FULL), ("brin", PAIR)):
            folder = self.source / key
            write(folder / "clips.txt", catalog)
            self.expected.add(f"commanders/{key}/clips.txt")
            for row in catalog.decode().splitlines():
                stem = row.split()[0]
                write(folder / "clips" / f"{stem}.mp4", row.encode())
                self.expected.add(f"commanders/{key}/clips/{stem}.mp4")

    def stage(self, error=None):
        result = subprocess.run(
            ["powershell.exe", "-NoProfile", "-NonInteractive", "-ExecutionPolicy", "RemoteSigned",
             "-File", STAGE], capture_output=True, text=True)
        if error:
            self.assertNotEqual(result.returncode, 0)
            self.assertIn(error, result.stderr)
        else:
            self.assertEqual(result.returncode, 0, result.stderr)
        return result.stdout

    def test_only_declared_roster_files_ship(self):
        write(self.source / "unknown/clips.txt", PAIR)
        write(self.source / "brin/clips/full.mp4", b"undeclared")
        write(self.source / "brin/clips/draft.mp4", b"unused")
        for extra in ("chen/clips.txt", "brin/clips/old.mp4", "unknown/clips.txt"):
            write(self.build / "commanders" / extra, b"local")
        self.assertIn("build/commanders/chen", self.stage())
        for extra in ("chen/clips.txt", "brin/clips/old.mp4", "unknown/clips.txt"):
            self.assertEqual((self.build / "commanders" / extra).read_bytes(), b"local")
        for name in ("full", "draft"):
            self.assertFalse((self.build / f"commanders/brin/clips/{name}.mp4").exists())
        self.assertFalse((self.build / "commanders/unknown/clips").exists())
        files = package_build.portrait_files(self.build)
        self.assertEqual({path.relative_to(self.build).as_posix() for path in files}, self.expected)

        write(self.source / "brin/clips.txt", PAIR + FULL)
        self.stage()
        alternate = self.build.rename("alternate")
        self.expected.add("commanders/brin/clips/full.mp4")
        files = package_build.portrait_files(alternate)
        self.assertEqual({path.relative_to(alternate).as_posix() for path in files}, self.expected)

    def test_invalid_sources_do_not_partially_stage(self):
        catalog = self.source / "brin/clips.txt"
        for data, error in (
            (PAIR + PAIR, "duplicate clip"),
            (PAIR + b"../x 1 1 1 -", "unknown clip"),
            (PAIR + b"full 1 1 1", "expected stem"),
            (PAIR + b"full 10000 24 1 -", "invalid frame count"),
            (PAIR + b"full 1 24 0 -", "frame rate"),
            (PAIR + b"full 1 -24 1 -", "frame rate"),
            (b"\xef\xbb\xbf" + PAIR, "ASCII"),
            (PAIR.splitlines()[0], "missing required clip 'idle'"),
            (PAIR + FULL, "brin/clips/full.mp4"),
        ):
            with self.subTest(data=data):
                write(catalog, data)
                self.stage(error)
        catalog.unlink()
        self.stage("Missing portrait catalog")
        write(catalog, PAIR)
        write(self.source / "vale/clips.txt", PAIR)
        self.stage("missing required clip 'full'")
        self.assertFalse(self.build.exists())
        with self.assertRaisesRegex(ValueError, "missing required clip 'full'"):
            package_build.portrait_files(self.build)

    def test_stale_or_missing_staged_file_blocks_packaging(self):
        self.stage()
        for name in ("clips.txt", "clips/selection.mp4"):
            staged = self.build / "commanders/brin" / name
            original = staged.read_bytes()
            staged.write_bytes(original.replace(b"128", b"129"))
            with self.assertRaisesRegex(ValueError, "differs from source"):
                package_build.portrait_files(self.build)
            staged.write_bytes(original)
        staged.unlink()
        with self.assertRaisesRegex(ValueError, "Missing staged portrait file"):
            package_build.portrait_files(self.build)


if __name__ == "__main__":
    unittest.main()
