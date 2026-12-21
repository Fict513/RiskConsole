# Commander animations

The Windows picker animates all ten commanders. Vale has dedicated video.
The other nine have drawn eyelids, a gesture on selection, a six-second idle
cycle and individual highlights in native/ink_motion.inl. Match reactions
use the same ink poses for all ten. Reduced Motion leaves the artwork still.

The picker reads one optional video catalog per commander at startup. It plays `selection` once,
holds the last frame until `idle` is ready and loops `idle`. Changing rows starts
the next commander's selection. The menu pauses playback. Reduced Motion,
invalid clips and decode failures use the embedded portrait. The match HUD
and list thumbnails always use stills.

| Faction | Leader folder | Field team folder |
| --- | --- | --- |
| Future Corp | `brin` | [`vale`](vale/README.md) |
| Cressian Cartel | `chen` | `rojas` |
| Arkadia | `ross` | `venn` |
| Confederation of Gaia | `brook` | `okoro` |
| Obsidian Order | `weller` | `kade` |

## Add a set

1. Under `assets/commanders/<folder>/clips/`, add silent H.264 files named
   `selection.mp4` and `idle.mp4`. Match the selection end pose to the idle start
   and review the idle wrap. Use square pixels and 2:3 framing for a full
   dossier. Other aspect ratios fit inside the column without cropping.
   The decoder accepts up to 1920 pixels wide and 1080 high. Vale uses 448 × 672.
2. Create `assets/commanders/<folder>/clips.txt` in ASCII without a BOM.
   Use one row per clip with the stem, decoded frame count (1–9999), positive
   integer frame rate numerator and denominator, then an event token (`-`).
   For example, Vale's two playback rows are

   ```text
   selection 128 24 1 -
   idle 120 24 1 -
   ```

   Use the actual counts and rates for your clips. An optional `full` row
   bundles `clips/full.mp4` for archival use. Vale keeps her original third clip.
3. Run `.\test.cmd --desktop` from the checkout root with the complete runtime
   data. Review `build/regression/portrait.txt` and the selection captures.
   Check text, ability art, the transition and the loop in the picker.

## Staging and packaging

`build.cmd` validates all source sets before copying any portrait files.
Leave out both the catalog and clips directory for a still-only commander.
Rebuild after changing source media and restart the game. A catalog found
only in `build/commanders/` stays available for local experiments and triggers
a build warning. Move that local set out of the runtime folder to restore the
still. The packager includes only declared source files and checks that their
staged bytes match.
