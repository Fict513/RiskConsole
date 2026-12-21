"""Build and run the Windows regression suites, returning nonzero on any failure."""

import argparse
import os
from pathlib import Path
import subprocess
import sys
import time

import package_build

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "build"
REPORTS = BUILD / "regression"


def run(name, command, *, report=None, timeout=600):
    """Wait for the GUI-subsystem executable and keep diagnostics even on failure."""
    print(f"Running {name} ...", flush=True)
    start = time.monotonic()
    log = REPORTS / (name + ".log")
    if report:
        report.unlink(missing_ok=True)
    with log.open("wb") as stream:
        try:
            result = subprocess.run(command, cwd=ROOT, stdout=stream,
                                    stderr=subprocess.STDOUT, timeout=timeout)
        except subprocess.TimeoutExpired as exc:
            raise RuntimeError(f"{name} exceeded {timeout}s. See {log}") from exc
    if result.returncode or (report and (not report.is_file() or not report.stat().st_size)):
        for path in (log, report):
            if path and path.is_file():
                print(path.read_text(encoding="utf-8", errors="replace")[-4000:], file=sys.stderr)
        raise RuntimeError(f"{name} returned {result.returncode} or produced no report. See {log}")
    print(f"PASS {name} ({time.monotonic() - start:.1f}s)", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--desktop", action="store_true",
                        help="Also check the full runtime, portrait playback and UI on a Windows desktop")
    args = parser.parse_args()
    os.chdir(ROOT)
    REPORTS.mkdir(parents=True, exist_ok=True)
    # A failed run must never leave a green status from a previous invocation.
    summary = REPORTS / "status.txt"
    summary.write_text("INCOMPLETE\n", encoding="utf-8")
    try:
        missing = [p for p in ("boards/boards.json", "boards/rules.json") if not (BUILD / p).is_file()]
        if missing:
            raise RuntimeError(f"Missing in build/: {', '.join(missing)}. See README.md, Verification.")
        edition = package_build.edition(argparse.Namespace(focus=True))
        exe = BUILD / edition.exe
        run("build", ["cmd.exe", "/d", "/c", "build.cmd"], timeout=900)
        package_build.check_stamp(exe, edition.label)
        run("portrait-assets", [sys.executable, "-B", "tools/test_portraits.py"])
        if not args.desktop:
            package_build.portrait_files(BUILD)
        if (BUILD / "London-example.jsonl").read_bytes() != (ROOT / "assets/London-example.jsonl").read_bytes():
            raise RuntimeError("Bundled London example differs from the source journal")

        def native(name, *options, preview=None):
            report = REPORTS / (name + ".txt")
            command = [exe, *options, report]
            if preview:
                command.append(REPORTS / preview)
            run(name, command, report=report)

        native("simulate", "--simulate")
        native("seat", "--seat-check")
        wire = REPORTS / "seat-wire.txt"
        run("seat-wire", [sys.executable, "-B", "tools/verify_seat.py", "--game", exe,
                          "--report", wire], report=wire)
        if args.desktop:
            package_build.runtime_files(BUILD, edition)
            native("portrait", "--no-dxr", "--portrait-check", preview="vale-selection.bmp")
            native("release", "--release-check")
        outcome = "PASS headless + desktop" if args.desktop else "PASS headless"
    except (OSError, RuntimeError, ValueError, KeyError) as exc:
        outcome = f"FAIL {exc}"
        summary.write_text(outcome + "\n", encoding="utf-8")
        print(outcome, file=sys.stderr)
        return 1
    summary.write_text(outcome + "\n", encoding="utf-8")
    print(f"{outcome}. Reports in {REPORTS}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
