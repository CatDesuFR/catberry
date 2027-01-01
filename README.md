# Chablis

Launch Roblox with your own look and settings. On Linux it runs Roblox through [Sober](https://sober.vinegarhq.org/).

    catberry install chablis
    catberry chablis run

Installation requires a published Chablis package for your Linux distro. Running Roblox requires Sober, installed separately.

After installing the Linux package, search your app menu for **Chablis**, **Roblox**, or **Sober**. Open the **Chablis** entry or pin it using your desktop's usual taskbar or dock controls.

Chablis opens directly to Launcher settings. Use the sidebar to switch pages. The bottom bar shows whether changes are saved and keeps **Save** and **Review and Launch** visible across all pages.

- **Launcher → Builds:** save up to 100 named builds and optionally classify them by game. Each build stores its sky, supported UI texture replacements, and optional sound and Studio place references. Use **Open** to review a build, then **Load for editing** or **Confirm and play**. A saved build restores any allowlisted texture slot it omits to its prior overlay state. The FPS cap, FastFlags and close-on-leave setting come from the main launcher settings.
- **Mods → Sky:** select a sky and expand **Look around the selected sky** to drag the view. Click **Add selected sky to My Build** and **Save** to keep your choice. Choose **Use a panorama...** for a single panorama, or register six-face skies in the local library below. The chosen sky applies in games using Roblox's default sky and is rebuilt when Roblox updates.
- **Textures → Local texture library:** choose a PNG or JPEG, or put images directly in the `local-textures` folder next to the executable and click **Refresh folder**. Chosen paths stay in the list for the current session. **Softer preview** shows a downsampled view in Chablis. **Copy original image path** gives you the source file to import into Studio.
- **Textures → Sober overlay: Custom textures:** use **Replace...** beside a supported cursor or UI texture to choose your own PNG. The replacement uses Sober's asset overlay and survives Roblox updates. Use **Reset** to restore the original.
- **Sounds:** preview built-in effects or add a sound reference to My Build. Link an optional Studio place by its Place ID. For in-game audio, follow the Studio instructions below. In **My sounds**, import WAV, MP3 or FLAC audio you own, then use **Preview** to listen. Chablis keeps its own copy across restarts. Each file can be up to 20 MiB and two minutes, in mono or stereo at up to 192 kHz. **Remove copy** deletes only the library copy. The library stays on this device and is excluded from share strings.
- **Textures (both editions):** preview the bundled CC0 wall and floor textures and copy their JPG paths for Studio. The **Roblox Avatar Editor** card opens Roblox in your browser to change your avatar's skin tone and clothing. Roblox handles sign-in and saves avatar changes.
- **Skins (both editions):** orbit a generic weapon or a local UV-mapped OBJ, save named mesh and texture pairs, and browse local preview bundles.
- **Launcher → Stop and restore:** close Roblox, then review and restore the sky, textures and Sober settings Chablis changed. The saved build slots are available to use again.
- **Restore sky (Private edition):** close Roblox, then use **Mods → Sky → Restore Sky** to restore the original sky and clear the saved sky choice while keeping your texture replacements.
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

## Local sky library

In **Mods → Sky**, click **Register sky folder...** to choose a folder containing six images named for the faces: `ft`, `bk`, `lf`, `rt`, `up` and `dn`. For example, use `ft.png` through `dn.png`. To register several at once, click **Register a group of skies...** and choose their parent folder. Each immediate sky folder must have all six images.

The library uses the folder names as labels and saves the folder locations across restarts. Both editions share the same library for the same Linux user. Keep the image folders where you registered them. **Remove selected library entry** removes the reference. The images and any existing build choices are kept.

## Sounds in Roblox Studio

Use **Sounds → Roblox Studio sound profiles** for experiences you can edit. In either Chablis edition, open **Weapon action cues** and choose **Fire**, **Hit**, **Reload**, **Equip**, or **Kill** to preview the bundled Kenney effects. The built-in **Kill** cue is Kenney's CC0 `bong_001`. Use **Copy WAV path** to locate a file for upload. Fire cues use the **Shoot** field in a Studio profile. You can also upload your own audio. Upload through Studio or Creator Dashboard, wait for moderation approval and grant the experience permission to use each audio asset. [Roblox audio assets guide](https://create.roblox.com/docs/audio/assets) · [Kenney Interface Sounds](https://kenney.nl/assets/interface-sounds)

1. In Chablis, select **New profile**, give the place a name, and enter its **Place ID** and the uploaded hit sound's **Asset ID**. Add the optional **Shoot**, **Reload**, **Equip**, and **Kill** Asset IDs for any cues you want to use. Use decimal digits for every ID. In Studio, `print(game.PlaceId)` in the Command Bar shows the open published place's ID. Click **Save profile** and repeat for each place. Older profiles still work, and you can add a Kill Asset ID to an existing profile. Profiles are stored locally in `~/.local/share/catberry/chablis/place-sounds.json`.
2. Click **Copy ModuleScript**. In each place where you want the sounds, create a **ModuleScript** under **ServerScriptService**, name it `ChablisHitSounds`, and replace its contents with the copied code. Copy and paste again after you change the profiles.
3. In your existing server combat **Script**, require the module once near the top. Call the returned function from each existing handler after the server validates and performs that action.

   ```lua
   -- Near the top of the existing server combat Script:
   local ServerScriptService = game:GetService("ServerScriptService")
   local playSound = require(ServerScriptService:WaitForChild("ChablisHitSounds"))

   -- Inside the existing confirmed-hit branch, after damage is applied:
   playSound()

   -- In the respective server handlers, after each action succeeds:
   playSound("shoot")
   playSound("reload")
   playSound("equip")

   -- Inside the server handler, once it confirms an elimination:
   playSound("kill")
   ```

The module checks `game.PlaceId` and plays the matching cue through `SoundService` for everyone on that server. Repeating an action restarts its own cue. Unlisted places and actions without an Asset ID stay silent. Existing calls such as `playConfirmedHit()` still work. Use a multi-client test in Studio to check which actions play and who can hear them.

## Textures in Roblox Studio

In **Textures → Studio textures**, preview the concrete floor and wall and use **Copy JPG path** to find each image for upload. Use the resulting image asset on a part face with a **Texture**, and adjust its tiling to fit the floor or wall.

In **Skins → Quick preview**, use **Open UV-mapped OBJ...** to choose a model and **Import skin image...** to add up to 12 local PNG or JPEG images for the session. Pick the matching image in **Skin**, then choose **Save named preview...**. Choose **Use neutral material** for a plain preview with no texture. Find saved entries in **Preview** after restarting either edition.

Chablis saves up to 32 names and source paths in `~/.local/share/catberry/chablis/skin-library.json`. Both editions share that list on the same machine. Keep the source files in place. If one moves or becomes unreadable, the entry reports which source failed. Restore it and click **Retry loading**, or save a new entry using the new path. **Remove saved preview** keeps the source files. Images can be up to 60 MiB and 4096 pixels per side. Chablis resizes them to a maximum side of 1536 pixels for preview and displays opaque RGB.

Drag the model to orbit, scroll or use the zoom buttons, and choose **Reset view** to return to the original angle and zoom. Switch off **Lighting** to inspect the texture colors, or use **Flat image** to see the image on its own. The Arc caster and Circuit enamel sample are original generic assets. For an accurate RIVALS preview, open a matching UV-mapped OBJ and explicitly select its texture. Use assets you own or have a license to use. OBJ imports support one active local mesh, up to 8 MiB and 40,000 triangles after triangulation. Chablis uses the OBJ's face UVs, tiles UVs outside the unit square, and ignores material libraries and referenced files.

Use **Copy file path** when importing your selected image into an experience you can edit in Studio. Set the weapon MeshPart's `TextureID` or its `SurfaceAppearance.ColorMap`, as appropriate. Equipping skins in RIVALS happens in RIVALS. [Roblox Studio asset import guide](https://create.roblox.com/docs/projects/assets/asset-manager)

### Local preview bundles

Both editions can preload a folder named `local-skins` next to the executable. To use a different local folder, set `CHABLIS_SKIN_BUNDLE` to its path before starting Chablis. Restart to pick up folder or filename changes. Use each immediate subfolder name as the display name and put these files inside.

- `model.obj`, a UV-mapped mesh.
- Optionally one of `texture.png`, `texture.jpg`, or `texture.jpeg`. Omit the texture for a neutral material.

The bundle lists up to 32 previews as **Local bundle** entries. Use regular files and directories for entries. Chablis reads a pair when you select it and uses the same limits as Quick preview. Bundle previews are local visual references. The public distribution includes Arc caster and Circuit enamel as the Skins examples.

### What to request from community creators

Ask for a UV-mapped OBJ, its matching PNG or JPEG color texture, the preview name, and the credit the creator wants shown. Ask whether the model and texture are both theirs to share and get written permission for the intended use. For public inclusion in Chablis, request terms that explicitly allow redistribution of both files with the app and clarify any attribution or modification requirements. Request the source files and permission directly. Keep private posts private.

## Build

    make          # needs a C++17 compiler, GLFW 3 and OpenGL
    make test
    make PRIVATE=1          # builds catberry-chablis-private
    make PRIVATE=1 test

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
