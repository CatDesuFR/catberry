# Creators

The profiles in the **Creators** tab of the catberry Android app and the PC
window (`catberry -gui`). Both read `creators.json` from this folder on `main`,
so a new profile shows without an app update.

Each entry: `name` (required), `handle`, `bio`, `avatar` (image URL),
`wallpaper` (image, or `.mp4` played muted on the profile), `song` (audio URL: it
plays by itself and loops while the Creators tab is open, with a mute button), `songTitle`, and `links` (`label` + `url`).
