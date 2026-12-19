---
name: risk-ai-balance
description: Diagnose RiskConsole AI decisions, stalls and win rates or tune bot personalities and difficulty with seeded native matches. Use for KI-balanse, vanskelighetsgrad or dataspillere som står fast.
---

# RiskConsole AI balance

Trace the disputed phase from `Match::decideFor` in `native/strategy.cpp`. Difficulty selects the tier (0 Easy through 3 Expert). Personality indexes the profiles loaded from `boards/rules.json` beside the executable. Keep legal orders in `native/orders.cpp` and dice/state transitions in `native/match.cpp`. A tactics change should preserve these rules and the RNG stream for identical orders.

Collect a baseline before tuning. From the repository root with a current build and matching boards, select one experiment. This PowerShell example tests personalities on Normal.

```powershell
$report = "build\league-$(New-Guid).txt"
$run = Start-Process .\build\RiskConsole-1.6-rc1.exe -WorkingDirectory $PWD.Path -WindowStyle Hidden -Wait -PassThru -ArgumentList "--league $report 3 0 1"
Get-Content -LiteralPath $report -ErrorAction Stop
if ($run.ExitCode -ne 0) { throw "League failed. See $report" }
```

| Native arguments | What the comparison controls |
| --- | --- |
| `--league REPORT COUNT START TIER` | Six seat permutations of Defensive, Balanced and Aggressive per city opening. Compare recaptures, exposed halls and seat wins. |
| `--ladder REPORT COUNT START` | All 24 difficulty permutations with one shared personality per opening. Compare tiers by city and style. |
| `--campaign-trials REPORT COUNT SEED TIER` | AI in every seat across five missions. Check unresolved games and medal counts. |
| `--soak REPORT BATCHES BASE_SEED` | Varied rule combinations with legality and stall checks. One batch covers 72 matches on six boards. |

League and ladder use opening indices, with seeds derived in `native/match_check.cpp`. Rebuild and repeat the same range and board order. Compare wins with denominators, mean and maximum rounds, and failures. Check promising changes on fresh openings before generalizing. History signatures should repeat on the same build and inputs. A policy change can alter the signature.

For regressions, preserve the city, seed, seats, tier, style and rules in a focused test. Run `--simulate REPORT` for paired playback and save checks. Keep any lasting fix in source or maintained data, since `build/` is ignored.
