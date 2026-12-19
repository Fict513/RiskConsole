---
name: risk-build-test
description: Build RiskConsole on Windows, diagnose compiler, shader or runtime failures, and select headless or desktop regression checks. Use for bygg spillet, kjør tester or regresjonstesting in RiskConsole.
---

# Build and verify RiskConsole

Run from the checkout containing `build.cmd`. Check the active edition there and in `tools/package_build.py`. The batch file discovers Visual Studio x64 via vswhere, initializes vcvars64, compiles HLSL with fxc and dxc, embeds resources with rc and links the GUI executable. Fix the first failing stage in `build/regression/build.log`. Check SDK availability if a shader compiler or WinRT header is missing.

| Need | PowerShell command |
| --- | --- |
| Compile only | `.\build.cmd` |
| Rebuild, validate version, simulate and test seat and replay behavior | `.\test.cmd` |
| Also validate runtime members, portraits and the interactive release suite | `.\test.cmd --desktop` |

Check `$LASTEXITCODE` immediately after a batch command. Read `build/regression/status.txt` and the relevant report from this run. A prior desktop report can remain after a headless run. For direct native invocations, wait for the GUI process and check its exit code. `--no-dxr` goes before the test flag. Use a new report path per experiment.

A fresh checkout needs `build/boards/boards.json` and `rules.json`. For pinned headless data use `python -B tools/ci_boards.py --archive PATH_TO_ZIP` with the matching 1.6-rc1 package, or run the helper without arguments to download it on cache miss. This helper verifies the data and rejects changed files. For locally edited boards use `.\test.cmd` directly. Desktop checks also need the complete `boards`, `cities`, `commanders` and `media` directories beside the executable. Rebuild after staging these folders so the source portrait assets take precedence.

For a failing test, retain its report and inputs before rerunning. Narrow it to `--simulate`, `--seat-check`, `tools/verify_seat.py`, `--portrait-check` or `--release-check`. Reproduce the original failure before assessing a fix. A successful headless run covers gameplay and protocol behavior. Identify any untested desktop, controller or hardware paths.
