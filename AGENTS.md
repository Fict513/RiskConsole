# RiskConsole development

Use the current worktree root for commands. Check `git status -sb` and `git worktree list` before changing branches or touching generated data. The game is a native Windows x64 C++17 application. `build.cmd` chooses the active edition and builds HLSL, resources and C++ together. The launcher's flags and argument order live in `native/viewer.cpp`.

## Choose a workflow

For a matching task, read `.agents/skills/<name>/SKILL.md`. Use the smallest relevant set. If Codex has not listed a skill yet, read it by path.

| Work | Skill |
| --- | --- |
| Compile, diagnose a build, reproduce a regression or run tests | `risk-build-test` |
| Commander artwork, selection and idle animations | `risk-commander-pipeline` |
| AI policy, stalls, win rates and difficulty comparisons | `risk-ai-balance` |
| Rendering artifacts, DXR, shaders and frame pacing | `risk-graphics-audit` |
| Boards, adjacency, city geometry and Map Studio layouts | `risk-map-pipeline` |
| Version metadata, portable ZIPs and release verification | `risk-release` |

## Maintain game behavior

- Keep legal orders, simulation state and randomness independent of camera, animation, previews and playback speed. Reproduce gameplay bugs with a map, seed, rules and seats. Preserve journal compatibility and check `SEAT_PROTOCOL.md` when changing the wire format.
- Treat `build/` as generated output plus locally staged game data. Edit `native/`, source assets or the maintained conversion inputs. Rebuilding regenerates shader headers and copies the Vale clips. Preserve runtime data that the source checkout cannot regenerate.
- Keep user saves and settings separate from test fixtures. Use native test flags, which create isolated state. Write captures and reports under `build/`. The checked-in `reports/` contain historical results.
- Update the matching test alongside a behavior fix. Use `.\test.cmd` for gameplay and protocol checks. For UI, map, media and release changes, use `.\test.cmd --desktop` on a Windows desktop with complete assets. See the README for clean-checkout setup.
- Keep package creation, pushing branches and publishing releases distinct. Report the checks actually run, what failed or was skipped, and any hardware or input limitations.
