# Anika Vale portrait animation

The commander picker plays `selection` once, then `idle` indefinitely. The
original 2:3 framing fits the existing Vale dossier without cropping or stretching.
Other commanders use the same [catalog format](../README.md). The match HUD keeps its still artwork.

| Clip | Frames | Duration | Original filename |
| --- | ---: | ---: | --- |
| selection | 128 | 5.33 s | AnikaVale-Selection.mp4 |
| idle | 120 | 5 s | AnikaVale-Idle-Loop.mp4 |
| full | 288 | 12 s | AnikaVale-Full-Loop.mp4 |

All three supplied clips are copied unchanged: silent H.264 MP4, 448 × 672,
24 FPS, SDR. `full` is bundled as an alternative asset; the picker does not
repeat the full gesture. No further generation or upscaling is applied.

`build.cmd` copies this catalog and the clips into `build/commanders/vale`.
The portable packager requires all four runtime files. Keep the other runtime
data from the Windows release, as described in the main README.

Reduced Motion uses the embedded still portrait. Loading or decoding failure
also falls back to that portrait. Opening the F2 menu or minimizing pauses
playback. Leaving the dossier clears queued frames and releases bitmap resources.
