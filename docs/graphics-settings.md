# Graphics, sound and accessibility

[Back to README](../README.md) · [Controls](controls.md) · [Troubleshooting](troubleshooting.md)

## Windows

Open the **F2** menu. Choose the setting that fits the change you want.

| Goal | What to change |
| --- | --- |
| Reduce the graphics workload | Under **Lighting → Graphics presets**, select **Performance**. Lower MSAA under **Anti-aliasing** if needed. |
| Add lighting effects | Try **Quality** for explosion lighting and soft shadows on supported hardware. **Cinematic** adds wet streets and higher lighting detail. |
| Limit frame rate | **Options** offers 30 fps, 60 fps or no frame limit, plus V-Sync. |
| Read the map more easily | **Options** includes **High contrast**, **Player numbers** and 100%, 115% or 130% interface scaling. Scaling adapts to window size. |
| Reduce camera movement | Press **F3** to toggle automatic battle tracking. **Presentation → Reduced motion** also limits automatic effects and keeps portraits still in 1.6. For a longer camera move, turn on **Presentation → Slow motion in battles**. |
| Read dialogue without voices | Under **Presentation**, turn on **English captions** and set **Voice language** to **Off**. Music, effects and voice each have a separate volume control. |

Ray tracing is optional. To start without it, open PowerShell in the extracted game folder and run `.\RiskConsole.exe --no-dxr`.

## Mobile 0.4

Open **Settings** from the home screen or **Menu → Presentation & soundtrack** during a match.

- **3D graphics** controls resolution, shadows, particles and water animation. Choose Low, Balanced or High.
- **Adaptive resolution** changes the 3D buffer during sustained motion. The labels stay sharp. **Battery saver** sets Low and 30 FPS, slows idle updates and stops phase feeds. System power and thermal warnings can activate these limits temporarily.
- **Slow motion battles** extends tracking from 3.42 to 4.75 seconds. Touch the map to interrupt. **Haptics** toggles tactile feedback.
- **Frame target** sets 30, 60 or 120 FPS for interactions and combat. Balanced at 60 is the default. The idle map updates more slowly. Try Low at 30 for a lighter workload.
- **Reduced motion** disables automatic films and portrait playback. You can also turn **Cinematics** and **Phase videos** off independently.
- **Music**, **Effects** and **Dialogue** have independent sliders. **Mute effects and dialogue** controls both together. **Film captions** can stay on. **Listen to soundtrack** lets you pick a recording.

<img src="media/mobile-settings.jpg" width="310" alt="Mobile presentation settings with graphics, frame target, music, captions and reduced motion controls">

The display, hardware and system WebView can limit actual frame rates. Physical device performance and battery life remain unverified.
