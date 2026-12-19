---
name: risk-release
description: Prepare or verify RiskConsole Windows release candidates, version stamps, runtime assets, portable ZIPs and checksums. Use for pakk spillet, utgivelseskandidat or versjonskontroll of a game release.
---

# RiskConsole Windows release

Record the checkout, commit and dirty files. Confirm the intended version against `build.cmd`, the active `RISK_FOCUS` section in `native/version.h`, `native/version.rc` and the `--focus` edition in `tools/package_build.py`. For a version change review the window title, prerelease flag, numeric resources, archive name, Python seat defaults, docs, protocol examples and the executable names in project skills. Change fixture hashes only when deliberately adopting a new verified dataset.

1. Stage the matching runtime assets. Run `.\test.cmd --desktop` and inspect `build/regression/status.txt` and the release and portrait reports. Distinguish synthetic controller coverage from physical testing.
2. Use `python -B tools/package_build.py --focus` from the repo root with Python 3.9+. The packager validates Windows metadata, the London journal, media inventory and ZIP integrity. It replaces the same-named ZIP under `build/` on success. Preserve any candidate that still needs comparison before rebuilding.
3. Check that the archive root contains `RiskConsole.exe`, the four runtime folders, `London-layout.json`, `London-example.jsonl` and `Quick start.txt`. Verify the embedded guide version. Extract the new archive into an empty directory and test that exact launcher from there. Use `--simulate REPORT`, `--no-dxr --portrait-check REPORT` and `--release-check REPORT` with separate reports. Wait for each process and check both exit code and fresh output. Use `tools/verify_seat.py --game PATH --report REPORT` from the repo root for portable seat coverage.
4. Compute `Get-FileHash -Algorithm SHA256` on the final archive. Report filename, bytes, hash, commit, tests, outstanding limitations and whether any external publication occurred. A local package request ends with a local package. For an authorized release, verify the target repository, tag, commit and prerelease status before publishing and compare the uploaded digest.
