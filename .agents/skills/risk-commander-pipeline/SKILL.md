---
name: risk-commander-pipeline
description: Integrate and verify RiskConsole commander artwork, picker animations, still fallbacks and roster behavior. Use for Anika Vale, kommandørvalg, portrettanimasjon or hvileløkke in the game.
---

# RiskConsole commander portraits

Identify the affected surface before editing. The roster uses five factions from `native/match.cpp`, with alternate commanders offset by five. Vale is picker slot 5.

- **Stills.** `native/version.rc` embeds `assets/commanders-ink.png` (101, five columns by two rows) and `assets/commanders/vale-ink.png` (103, tall portrait). `Play::portrait` and `Play::valePortrait` in `native/play.cpp` decode them. Replacing a runtime PNG alone leaves embedded art unchanged.
- **Motion.** `native/roster.inl` draws Vale in a 2:3 dossier. Keep playback isolated from cinematic media through `native/portrait_motion.h` and `native/film.cpp`. Play selection once, hold its last frame until idle is ready, then loop idle. Preserve the still HUD, Reduced Motion and decode-failure fallback. Pause while hidden and release playback on exit.
- **Clips.** Check `assets/commanders/vale/README.md` and `clips.txt`. The supplied silent H.264 MP4s are 448×672 at 24 fps. Selection, idle and full contain 128, 120 and 288 frames respectively. Verify actual decoded frame counts and inspect both transitions visually. Catalog rows are `stem frames fpsNumerator fpsDenominator event`. Timing changes also affect hard-coded checks in `native/portrait_checks.inl`.

The decoder rejects width above 1920 or height above 1080. A 2× 896×1344 export exceeds that limit. Keep the original or downsample to 672×1008 for a 2:3 enhanced portrait. Compare framing, ink lines and motion at picker size before replacing a clip.

Use `.\test.cmd --desktop` for the full suite. For a targeted check, run `.\build.cmd` from the repository root to re-embed artwork and stage the Vale catalog and clips. `tools/package_build.py` requires all three clips, including the unused full gesture. With the remaining runtime data in place, run this PowerShell check on Windows.

```powershell
$out = "build\portrait-$(New-Guid)"
New-Item -ItemType Directory -Path $out | Out-Null
$run = Start-Process .\build\RiskConsole-1.6-rc1.exe -WorkingDirectory $PWD.Path -WindowStyle Hidden -Wait -PassThru -ArgumentList "--no-dxr --portrait-check $out\check.txt $out\selection.bmp"
Get-Content -LiteralPath "$out\check.txt" -ErrorAction Stop
if ($run.ExitCode -ne 0) { throw "Portrait check failed in $out" }
```

Review the selection, idle, paused menu and compact/desktop still captures for framing and overlap. Check the log for pause/resume, cancel, confirm, re-entry and broken media. Controller input is synthetic. Test other commanders separately when their artwork or behavior changes.
