# Windows 1.7 and mobile 0.5

[Build from source](building.md) · [Android and iOS](../mobile/README.md) · [Windows controls](controls.md)

These versions add nine playable cities in total. Start a custom match in Oslo, Tokyo or Dubai, or follow the campaign through twelve missions and sixty medals. The last five missions open at 18, 21, 24, 27 and 30 medals. Each has its own checkpoint. Missions retain their original faction leaders.

![The five new commanders, from Liv Solberg to Elin Voss](../assets/expedition/atlas.png)

| Commander | Power on the next led attack |
| --- | --- |
| Liv Solberg | Polar shield adds a troop and protects the starting district against two rolls. |
| Ren Mori | First light adds two to the highest attacking die. |
| Imani Noor | Supply cache earns two stars if a defender falls. |
| Tariq Hale | Breakwater strips shields and limits the defense to one die. |
| Elin Voss | Airlift reserve lands three troops before the roll. |

Each of the fifteen commanders has four original English radio lines performed by synthetic voices. The five new portraits use animated artwork. Win 1, 5 or 15 games with a commander to earn bronze, silver or gold recognition on that device.

## A different opening

Open **Expedition** on Windows or **Match setup** on mobile. Set a home district, an extra garrison per commander and starting stars. Manual placement replaces the preset home and garrison. Fog of war hides forces beyond your districts and immediate neighbors. Ownership and town halls remain public. Fog is a visual aid for local play. The host sends the entire position in a network match, so LAN games use clear visibility.

The AI remembers recent attacks and truce violations. Opponents with a shared rival are more likely to cooperate. Opportunists may break an agreement for a valuable hall. A broken agreement still pays the wronged side.

**Weekly operation** uses the same offline deal on both platforms. It refreshes each Monday at 00:00 UTC and rotates between majority control, two halls with five stars and two halls with eight districts. At the end of round 15, districts and then troop count settle a game that is still open.

## Move a match between devices

1. Start a game in Windows 1.7 or mobile 0.5. Older saves still load on their original platform.
2. On Windows use **Expedition → Copy mobile transfer code**. On mobile use **Pause → Transfer a save**.
3. Transfer the entire line starting with `RC17` using a method you trust. It includes the complete order history.
4. On the destination device, return to the city screen. Choose **Expedition → Resume from clipboard** on Windows or **Play more → Transfer a save** on mobile. Mobile imports use the restored slot.

The receiving client checks every order and verifies the replay before replacing the match. The check catches damage during copying. Keep your original checkpoint until the destination has resumed. Local settings and cosmetic progress stay on the original device.

## Two players on a private LAN

On Windows, select a city and use **Expedition → Host LAN table**. Connect both devices to the same trusted network. Open **Play more → Join LAN table** on mobile and enter the Windows IPv4 address and six-digit code. Windows plays first. Mobile plays second. Only Windows rolls the dice and accepts orders. Reopen the LAN menu to see the code again. Leaving the Windows match closes the table.

The host listens on TCP 39175 only during a hosted game. This is a plaintext private-network feature. Keep the code private and do not forward the port to the internet. A guest can rejoin an active match with the same code. A saved game resumes as local play.

## Windows camera and replays

- Open **Presentation → Camera speed**. Try **Slow** for a roughly 2.15-second district move. **Cinematic** defaults to 1.48 seconds. **Brisk** takes about 1.04 seconds. Reduced motion disables automatic shots.
- Under **Lighting**, choose a thunderstorm with lightning, rolling fog, or a three-minute day and night cycle. The renderer adds reflected light, atmospheric scattering and contact shading. Field battles animate infantry, vehicles, aircraft and projectiles. Craters and wrecks are rebuilt from the order history on reload.
- Open match history with **J**. In a replay, set the start and end with **[** and **]**, preview the selection, then press **E** for a silent H.264 MP4 at 1280 × 720 and 24 fps. **Esc** cancels export. On a controller use X and Y to mark, left stick click to preview and right stick click to export.

## Mobile camera and controls

- Open **Settings → Camera, performance & gamepad** to choose the Galaxy S25 preset, frame rate and thermal overlay, weather, gesture sensitivity and drag momentum. The preset requests 120 FPS with adaptive resolution. The display, WebView and thermal limits determine the actual rate. The map intentionally updates more slowly at rest.
- Battles take 4.94 seconds, or 6.65 seconds in slow motion. A touch interrupts the camera. Use the 2D toggle for the flat tactical map. Weather and damage effects appear in 3D.
- Pair a Bluetooth controller with the phone. Press a button to activate it. Move with the D-pad or stick, press A to select and B to return. X opens Orders and the bumpers zoom. The layout follows device rotation.
- Choose all squads, your commander or off under **Offline radio**. The base app contains the full soundtrack and original movie catalog. The three new cities and Port Meridian have no city-specific opening films.
- Select the optional `RiskConsole-0.5-HD.rchd` file in mobile settings to add rooftop masts and solar arrays across all nine cities. The build writes this file beside the APK and iOS ZIP. It stays outside the app so you can install or remove the extra geometry independently. Reopen the city to apply the change.
