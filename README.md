# catberry spotifyao

Add-ons for the Spotify desktop app. There are no commands: install it, then
open Spotify the way you always do.

```bash
catberry install spotifyao
```

## What it adds

- **Import**, a button between **Add** and **Mix** on your own playlists:
  - **From files…** puts songs from your PC (MP3, M4A, FLAC, WAV, OGG, Opus,
    AAC) into the playlist.
  - **From SoundCloud link…** downloads a SoundCloud track as an MP3 (with its
    title, artist and artwork) and puts it into the playlist. Paste a link to
    one track; playlists and sets aren't supported.
- **Public or Local**, chosen each time you import (it remembers your last choice):
  - **Public** adds the song to the playlist itself, as a Spotify local file.
    Anyone who can see the playlist sees it, but it only plays where the file
    is (elsewhere it's greyed out).
  - **Local** keeps the song in Spotify on this PC only. Nobody else sees it.
    It sits in the playlist where you put it, marked with a **LOCAL** tag, and
    plays in order with the rest. Right-click it to **Move…**, **Make public**
    or remove it. Right-click a public local file to **Make local only**.
- **Edit locally…** (right-click any song): change its title, artist and cover.
  The cover can be an image or an MP4 as long as the song or shorter. A video
  cover plays muted, loops, and follows the song (it pauses when the song
  does). Videos Spotify can't play are converted once, when you save. Edits
  only show in Spotify on this PC. **Reset local edits** brings the original back.

- **Ctrl+R** reloads Spotify's whole window, like refreshing a web page.
  spotifyao comes back with it.

## Themes

Open the profile menu (your picture, top right) and choose **Themes**, just
above **Log out**. A theme is a `.css` file in your themes folder:

- **Open Themes Folder** opens it; drop `.css` files in.
- **Load missing Themes** picks up files you added.
- **Edit QuickCSS** is a box for your own CSS, applied on top of every theme.
- Each theme has a switch. **Credits** and **Dev Note** show what the theme's
  author wrote about it.

Name and describe a theme with a comment at the very top:

```css
/**
 * @name Glass
 * @author you
 * @description Frosted glass everywhere
 * @version 1.0
 * @credits Blur idea from …
 * @devnote Looks best with the right sidebar closed.
 */
```

## Where things are kept

| What | Linux | Windows |
|---|---|---|
| Imported and downloaded songs | `~/Music/spotifyao` | `%USERPROFILE%\Music\spotifyao` |
| Local songs, edits, covers, settings | `~/.local/share/catberry/spotifyao` | `%LOCALAPPDATA%\catberry\spotifyao` |
| Themes | `~/.local/share/catberry/spotifyao/themes` | `%LOCALAPPDATA%\catberry\spotifyao\themes` |

spotifyao turns on **Local Files** in Spotify and adds the songs folder to it,
so Spotify can play the songs.

## How it works

`catberry install spotifyao` points Spotify's app-menu entry (on Windows: its
Start-menu and desktop shortcuts and its "open at login" entry) at spotifyao.
When you open Spotify, spotifyao starts it with its debugging port on and adds
the features to the running app. The port only listens on this PC, but while
Spotify runs any program on this PC can use it to control Spotify. spotifyao
itself only copies files you picked in its own file picker. Spotify's
own files are never changed. If Spotify was opened some other way, close it
and open it again from its shortcut.

## Good to know

- spotifyao plays a playlist that has local songs by giving Spotify the whole
  list in order, so the "Playing from" label can read differently, and
  autoplay after the end and Smart Shuffle may not apply to it.
- The song count and total length at the top of a playlist don't include
  Local songs.
- If a Spotify update changes what spotifyao relies on, local songs just don't
  show and those playlists play their Spotify songs as normal. Public songs
  and Spotify itself keep working.
- SoundCloud needs `yt-dlp` and `ffmpeg`. The Linux packages install them; on
  Windows spotifyao offers to download them (about 100 MB) the first time.
- Windows: use Spotify from [spotify.com](https://www.spotify.com/download/);
  spotifyao says so if the Microsoft Store version won't let it in. The
  Windows build hasn't been tried on a real Windows PC yet.

## Uninstall

```bash
catberry uninstall spotifyao
```

This gives Spotify its own shortcuts back and asks whether to delete your
local songs list, edits, covers and themes. Songs in the Music folder are never deleted.

## Building

```bash
make            # Linux: g++ and make (node runs the add-on tests)
make test
make windows    # cross-compiles with mingw-w64
```
