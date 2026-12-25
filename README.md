# Chablis

Launch Roblox with your own look and settings. On Linux it runs Roblox through [Sober](https://sober.vinegarhq.org/).

    catberry chablis run

- **Skies:** five original ones, or your own panorama or six pictures. They show in games that use Roblox's default sky; games with their own sky keep it. Rebuilt when Roblox updates.
- **Custom textures:** swap Roblox's own cursors and UI textures for your own PNG, through Sober's asset overlay. Survives Roblox updates like the sky does; reset any one with a click.
- **FastFlags:** graphics settings in plain words (texture quality, grass, antialiasing...) grouped like Bloxstrap/Fishstrap, plus presets. Type or paste raw flags, and save and load sets by name. Flags people use to cheat are refused.
- **Frame rate cap:** set to the highest value Roblox is known to accept.
- **Share strings:** export your settings as one `chablis:` string. Importing shows every change with a checkbox first.
- **Themes:** Chablis Dark, White Wine, Rosé, Cellar, or your own `.css`.
- **Community packs:** browse Fleasion's gallery and save packs for Fleasion. Sounds and per-game textures need Fleasion.

Chablis only changes Sober's own settings files and mod folder, and backs them up first. It never touches Roblox's memory or network traffic. `chablis undo` puts everything back. Changing Roblox's settings is at your own risk; Roblox decides what is allowed.

## Build

    make          # needs a C++17 compiler, GLFW 3 and OpenGL
    make test

Not affiliated with Roblox, Sober or Fleasion. Credits for the built-in files are in [assets/CREDITS.md](assets/CREDITS.md).
