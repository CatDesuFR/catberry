# Chablis

Launch Roblox with your own look and settings. On Linux it runs Roblox through [Sober](https://sober.vinegarhq.org/).

    catberry install chablis
    catberry chablis run

Installation requires a published Chablis package for your Linux distro. Running Roblox requires Sober, installed separately.

After installing the Linux package, search your app menu for **Chablis**, **Roblox**, or **Sober**. Open the **Chablis** entry or pin it using your desktop's usual taskbar or dock controls.

Chablis opens directly to Launcher settings. Use the sidebar to switch pages. The bottom bar shows whether changes are saved and keeps **Save** and **Review and Launch** visible across all pages.

- **Launcher → My Build:** choose one of five local slots, name it, then use **Save current setup** to save the selected sky, supported UI texture replacements, and optional sound and Studio place references. Use **Review saved build** and **Load for editing** to bring it back into My Build, or **Confirm and play** to start Roblox with that look. A saved build restores any allowlisted texture slot it omits to its prior overlay state. The FPS cap, FastFlags and close-on-leave setting come from the main launcher settings.
- **Mods → Sky:** select one of seven built-in skies and expand **Look around the selected sky** to drag the view. Choose **Add selected sky to My Build**, **Use a panorama...**, or **Use six pictures...**. The chosen sky applies in games using Roblox's default sky and is rebuilt when Roblox updates.
- **Mods → Custom textures:** use **Replace...** beside a supported cursor or UI texture to choose your own PNG. The replacement uses Sober's asset overlay and survives Roblox updates. Use **Reset** to restore the original.
- **Sounds:** preview built-in effects or add a sound reference to My Build. Link an optional Studio place by its Place ID. For in-game audio, follow the Studio instructions below. In **My sounds**, import WAV, MP3 or FLAC audio you own, then use **Preview** to listen. Chablis keeps its own copy across restarts. Each file can be up to 20 MiB and two minutes, in mono or stereo at up to 192 kHz. **Remove copy** deletes only the library copy. The library stays on this device and is excluded from share strings.
- **Launcher → Stop and restore:** close Roblox, then review and restore the sky, textures and Sober settings Chablis changed. The saved build slots are available to use again.
- **Restore all assets:** close Roblox, then use **Mods → Restore All Assets** or `chablis restore-assets`. This restores the sky and textures Chablis changed and clears the saved sky choice so Chablis won't reapply it on the next launch.
- **FastFlags:** graphics settings in plain words (texture quality, grass, antialiasing...) grouped like Bloxstrap/Fishstrap, plus presets. Type or paste raw flags, and save and load sets by name. Flags people use to cheat are refused.
- **FPS Unlocker** on the Global page lets you pick a preset or Ctrl-click the slider to type 1–240 FPS. Reset selects 240 FPS. Review and Launch applies the cap through Sober. Chablis supports up to 240 FPS. Actual FPS can be lower.
- **Share → Universal Preset:** export a `.chablis-preset` file with your selected sky and Chablis's supported cursor, gamepad pointer and loading spinner replacements. Open a file to preview it, then close Roblox and click **Apply preset**. Imported pictures are copied into Chablis's library and take effect on the next launch through Chablis. The preset changes the sky choice and only the texture slots it lists. Share only pictures you have permission to share.
- **Share strings:** export your settings as one `chablis:` string. Importing shows every change with a checkbox first.
- **Themes:** Chablis Dark, White Wine, Rosé, Cellar, or your own `.css`.
- **Community packs:** browse Fleasion's gallery and save packs for Fleasion.

Run `./catberry-chablis fps` in the Linux build folder to see the saved cap and presets without opening the window. Use `./catberry-chablis fps 137` for a custom cap or `./catberry-chablis fps reset` to restore 240. The window and share strings use the same saved value. Chablis applies it through `FramerateCap` the next time you launch Roblox through Chablis.

Use `chablis preset-export FILE` to export the saved sky and current supported replacements, and `chablis preset-import FILE` to preview and confirm a file in the terminal. Add `--yes` to apply after validation without the confirmation prompt. Export requires a new filename. Preset files are limited to 96 MiB in total and 64 MiB per picture. Community gallery skies are excluded from export.

Chablis keeps its library in its own data folder. It backs up Sober settings and mods before changing them. `chablis undo` restores the Sober changes. Changing Roblox's settings is at your own risk. Roblox decides what is allowed.

## Hit sounds in Roblox Studio

Use **Sounds → Roblox Studio hit sounds** for Roblox experiences you can edit. Preview your own audio in **My sounds**, then upload your original through Studio or Creator Dashboard. Wait for moderation approval and grant the experience permission to use the audio. [Roblox audio assets guide](https://create.roblox.com/docs/audio/assets)

1. In Chablis, select **New profile**, give the place a name, and enter its **Place ID** and the uploaded audio's **Asset ID**. Use decimal digits for both. In Studio, `print(game.PlaceId)` in the Command Bar shows the open published place's ID. Each place can have one hit sound. Click **Save profile** and repeat for each place. The profile list is stored locally in `~/.local/share/catberry/chablis/place-sounds.json`.
2. Click **Copy ModuleScript**. In each place where you want the sounds, create a **ModuleScript** under **ServerScriptService**, name it `ChablisHitSounds`, and replace its contents with the copied code. Copy and paste again after you change the profiles.
3. In your existing server combat **Script**, require the module once near the top. Add `playConfirmedHit()` inside the existing branch where the server has confirmed the hit and applied damage.

   ```lua
   -- Near the top of the existing server combat Script:
   local ServerScriptService = game:GetService("ServerScriptService")
   local playConfirmedHit = require(ServerScriptService:WaitForChild("ChablisHitSounds"))

   -- Inside the existing confirmed-hit branch, after damage is applied:
   playConfirmedHit()
   ```

The module checks `game.PlaceId` when called and plays the matching sound through `SoundService`. Everyone in that server can hear it. Rapid hits restart the sound. An unlisted place stays silent. Test a hit and a miss in Studio, then use a multi-client test to check who hears it. Chablis copies the script to your clipboard and Studio setup is manual.

## Build

    make          # needs a C++17 compiler, GLFW 3 and OpenGL
    make test

To stage the Linux package files under a scratch directory, run `packaging/stage.sh /absolute/path/to/stage` from the source directory. The binary goes in `usr/bin`, the logo and other app assets in `usr/share/catberry-chablis`, and the desktop entry and icon go in their standard directories under `usr/share`.

Not affiliated with Roblox, Sober or Fleasion. Credits for the built-in files are in [assets/CREDITS.md](assets/CREDITS.md).

### Universal Preset file format

Version 1 starts with the ASCII bytes `CHABLIS-PRESET` and a line feed, followed by a byte containing `1` and a byte for the sky type. A field starts with its length as an unsigned 32-bit big-endian integer, followed by that many bytes.

| Sky type | Fields in order |
| --- | --- |
| 0 | None. Selects the Roblox default sky. |
| 1 | One Chablis built-in sky ID, such as `vineyard-sunset`. |
| 2 | One panorama image. |
| 3 | Six images in the order `ft`, `bk`, `lf`, `rt`, `up`, `dn`. |

After the sky comes a one-byte texture count. Each texture has two fields, a slot ID and a PNG image. The allowed slot IDs are `cursor`, `cursor-far`, `gamepad` and `spinner`. Each can occur once. The file ends after the final field, or after the count when it is zero.
