---
name: risk-map-pipeline
description: Integrate or diagnose RiskConsole city boards, district links, 2D and 3D alignment, Map Studio placements and map exports. Use for bykart, distriktsgrenser, naboforbindelser or bygningsplassering.
---

# RiskConsole maps and layouts

Distinguish playable board data from presentation-only placements. The separate Map Kit owns editor and GLB export workflows. Locate the maintained inputs before changing a board. `build/boards` and `build/cities` are ignored runtime copies supplied by the matching Windows package.

## Playable city

- Follow `native/boards.cpp` for format 1 in `boards/boards.json`. Validate finite centers, contours with at least three points, region indices, unique district IDs and link/route indices. Preserve district order across indexed links, saves, replays and geometry. Test connectivity using non-ghost links as in `native/match.cpp`.
- Match the alphabetic `art` key and `textureArea` (x, y, width, height) to the PNG and DDS layers in `boards/art`. Check `tools/package_build.py` for required filenames. The experimental city uses `PortMeridian` without an art key.
- `native/city_scene.cpp` reads `cities/<key>.bin` with CTY1 magic and 1–64 sites in district order. Check anchor alignment as well as counts. Review fixed city assumptions in campaign data and tests when changing the roster.

## Map Studio placement

Use `assets/London-layout.json` and `CityView::load` in `native/city_view.cpp`. Match the city key and place at most one structure per district ID. Valid names are `MilitaryBase`, `BroadcastTower`, `MissileBase` and `TownHall`. Yaw is in degrees. Keep scale positive and the scaled radius within 95% of anchor clearance remaining after the dx/dz offset. Layouts affect only matching built structures during play.

## Verification

With the built game and data in place, run from the repository root in PowerShell.

```powershell
$out = "build\maps-$(New-Guid)"
New-Item -ItemType Directory -Path $out | Out-Null
$run = Start-Process .\build\RiskConsole-1.6-rc1.exe -WorkingDirectory $PWD.Path -WindowStyle Hidden -Wait -PassThru -ArgumentList "--no-dxr --verify $out\check.txt $out\preview.bmp"
Get-Content -LiteralPath "$out\check.txt" -ErrorAction Stop
if ($run.ExitCode -ne 0) { throw "Map verification failed in $out" }
```

Check region fills, district picking and layout rejection. The suite creates its own London fixture. Test an edited layout by opening the actual file in the matching city before a match, cycling sites with Tab and clearing the layout. For topology changes run `--simulate REPORT`. For alignment use `--export-maps REPORT DIRECTORY` to render 3072×3072 BMPs spanning XZ −120 to 120.
