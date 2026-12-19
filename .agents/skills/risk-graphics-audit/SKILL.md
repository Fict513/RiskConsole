---
name: risk-graphics-audit
description: Investigate RiskConsole rendering defects, DXR fallback, lighting, MSAA, battle frame pacing and visual regressions using the native renderer and profiles. Use for grafikkfeil, skygger, hakking or bildefrekvens in RiskConsole.
---

# RiskConsole graphics audit

Reproduce the affected scene with a current build and matching runtime data. Record adapter, resolution, display scale, preset, weather, MSAA, frame cap and V-Sync. Trace preset selection in `native/viewer.cpp`, presentation in `native/graphics.cpp`, city geometry in `native/city_scene.cpp` and lighting in `native/lighting.cpp` and `native/sun.inl`. Edit shader sources in `native/` and rebuild with `.\build.cmd` to regenerate embedded shader headers.

Choose a check from the repository root. This PowerShell example captures a repeatable London encounter.

```powershell
$out = "build\graphics-$(New-Guid)"
New-Item -ItemType Directory -Path $out | Out-Null
$run = Start-Process .\build\RiskConsole-1.6-rc1.exe -WorkingDirectory $PWD.Path -WindowStyle Hidden -Wait -PassThru -ArgumentList "--battle-profile $out\battle.txt $out\shots"
Get-Content -LiteralPath "$out\battle.txt" -ErrorAction Stop
if ($run.ExitCode -ne 0) { throw "Battle profile failed in $out" }
```

- `--verify REPORT [PREVIEW.bmp]` exercises lighting switches, fallback, camera, picking and release checks. The optional preview writes additional captures beside it.
- `--profile REPORT [DIRECTORY]` compares city loads and London camera updates at 1080p, 1440p and 2160p across three presets. See `native/profile.inl`.
- `--battle-profile REPORT [DIRECTORY]` compares 1440p presets, heavy rain and overview with the same accepted order. `--pace-profile REPORT` takes only the report and runs 30 live Cinematic battles. See `native/light_checks.inl`.

For DXR issues, repeat with `--no-dxr` as the **first** argument and fresh output paths. Check actual GI and shadow activation separately in the default run. An unsupported adapter can fall back on both runs.

Compare matched captures for artifacts and HUD legibility. Report p50/p95/p99 milliseconds and late frames by scene. Separate capped, uncapped, V-Sync and offscreen measurements. CPU submission and GPU queue times overlap. Hidden-window timings cannot establish display latency. Flag any match fingerprint or static light cache regression.
