# catberry roofce — Roof Carton Engine

A wallpaper manager for **Linux on Wayland** (KDE Plasma on Fedora, CachyOS,
Garuda; also Hyprland and Sway), version **1.2.9**. Your wallpaper is drawn
by roofce itself, as part of the desktop, not in a window: live videos,
GIFs and pictures, with a Mond-style clock and a music player on top.

This branch holds only roofce. The `catberry` command it runs under lives on
the [`main` branch](https://github.com/CatDesuFR/catberry); install that first.

GNOME is not supported: it does not let apps provide the wallpaper.

## Install

Install the [`catberry` launcher](https://github.com/CatDesuFR/catberry#install)
first, then:

```bash
catberry install roofce
```

It picks the right package for your system (Arch-based distros, Fedora,
Debian 13, Ubuntu 26.04 or newer) and installs it. Other versions:
`catberry versions roofce`, then `catberry install roofce <version>`. Remove it with
`catberry uninstall roofce` (it asks whether to keep your settings). Every
download is on the [Releases](https://github.com/CatDesuFR/catberry/releases)
page (tags `roofce-v...`).

Both put **Roof Carton Engine** in your app menu.

### Build it yourself

Install what it needs. Fedora:

```bash
sudo dnf install qt6-qtbase-devel qt6-qtmultimedia-devel layer-shell-qt-devel cmake gcc-c++ ffmpeg-free unzip
```

(`ffmpeg` with full codec support comes from RPM Fusion; it is needed for
most videos (H.264) and for the memory-saving video copies.)

Arch-based:

```bash
sudo pacman -S --needed base-devel git cmake qt6-base qt6-multimedia qt6-multimedia-ffmpeg layer-shell-qt ffmpeg unzip
```

Then build and install it for your user (into `~/.local`):

```bash
git clone -b roof-carton-engine https://github.com/CatDesuFR/catberry.git catberry-roofce
cd catberry-roofce && make install
```

`make uninstall` in the same folder removes that copy (so does
`catberry uninstall roofce`). On Arch-based distros you can build a
package instead: `cd packaging/arch && makepkg -si`.

## Use

```
catberry roofce gui     open the wallpaper manager
catberry roofce start   show the saved wallpaper
catberry roofce stop    stop showing it
catberry roofce -v      print the version
```

`gui` returns the terminal straight away. The wallpaper keeps running after
the window is closed, and (if you leave the option on) starts when you log in.

### Wallpaper

The current wallpaper with a live preview, how it fits the screen
(fill, fit, stretch, center), video sound (with the option to mute it while
another app window is open), and start/stop.

### Library

- **My wallpapers**: your uploads and every online wallpaper you set.
- **Wallpaper Engine**: if you own Wallpaper Engine on Steam, the Workshop
  wallpapers you subscribe to appear here, played straight from Steam's
  folder (no copy). Video wallpapers work; scene and web ones do not yet.
- **ScreenPlay**: the same for ScreenPlay (free on Steam): its Workshop
  wallpapers, from Steam's folder. Video and GIF wallpapers work; QML, web
  and Godot ones do not yet.
- **Online (free)**: live wallpapers from MotionBgs, Sucrose and X Live
  Wallpaper; pictures from Wallhaven, Wikimedia Commons, NASA and Bing (its
  daily pictures of the last two weeks, for your system's country), no
  account needed. Search (it also searches the sites' tags, so "eyes" finds
  wallpapers showing eyes), filter by live or pictures, genre, resolution
  (1080p, 2K, 4K, 8K) and sources (tick any mix; the menu stays open), and
  sort by resolution or size. The sources take turns in the grid, so each
  shows near the top. Hover a tile to play it; nothing is saved until you
  set it. X Live Wallpaper shows only its picture on hover; setting one
  downloads its package and plays the video inside (web-page ones cannot be
  shown). Sucrose and Bing tiles say who made or took them; the rights stay
  with them.
- **Strict filter** and **Hide AI art** are on by default. Strict filter
  also hides what Sucrose marks as adult, and checks every tag a source
  gives (not only the title).
- wallpapers.com does not allow apps to use it; **Browse wallpapers.com**
  opens it in your browser, and what you download there can be uploaded.

### Upload wallpaper

Drop images (PNG, JPG, WebP), GIFs or videos (MP4, WebM, MKV, MOV) on the
window, or choose them. Links work too: paste them (one per line) and press
**Add from links**, or drag a video or picture from your browser onto the
window. A link can go straight to the file (for example
`https://cdn.artstation.com/p/video_sources/.../clove-valorant-l.mp4`) or to
a web page; from a page, roofce takes its video (the biggest size it offers),
or else its picture. Sites that only let browsers in (and ArtStation's
artwork pages, which load their videos with scripts) cannot be read: drag
the video from the browser instead, or copy its address.

### Widgets

- **Clock** in the style of the Mond Rainmeter skin: position, size, colour,
  font, 12/24-hour, seconds.
- **Music player**: what Spotify is playing (or any other player when
  Spotify is not), with previous / play-pause / next and a progress bar you
  can click. No Spotify login needed.
- **Background track**: pick a song (or a video: only its sound plays) and it
  plays with the wallpaper, looping, from when the wallpaper starts. The
  Music player shows it with its cover and controls it (pause, start again,
  seek); switch it off and the player shows Spotify again. roofce keeps its
  own copy of the file.
- Drag both around the desktop (the clock by its text); they stay put.
  **Reset positions** puts them back.

### Font library and Saved fonts

Popular free fonts for the clock, with suggested ones first and **Anurati**
(the Mond font) on top. Click **Download** and a font is installed for you.
Anurati and fonts from other sites: download them in the browser, then
**Saved fonts → Import fonts...** (.ttf, .otf or a .zip).


### App/Taskbar Tweaks (KDE Plasma)

Tick a look for the **Taskbar** and one for **Apps**: **Transparent**
(see-through), **Glassy** (see-through and blurred) or **Plastic** (frosted,
milky). The taskbar look is a small Plasma theme that keeps your own theme
and only changes what is behind the panel (its pop-ups too); the apps look is
a KWin window rule, so text in apps is see-through as well. Blurring behind
apps needs the [Better Blur DX](https://github.com/xarblu/kwin-effects-better-blur-dx)
KWin add-on; roofce offers to install it. Untick to get your own look back.

## Where things are kept

| What | Where |
| --- | --- |
| Settings | `~/.config/catberry/roofce.conf` |
| Uploaded and downloaded wallpapers, the background track | `~/.local/share/catberry/roofce/` |
| Fonts | `~/.local/share/fonts/catberry/` |
| Previews and screen-sized video copies (safe to delete) | `~/.cache/catberry/roofce/` |

## Memory

Videos bigger than the screen are copied once at the screen's size in the
background (with ffmpeg) and played from that copy, roughly halving memory
for 4K videos on a 1080p screen.

Wallpapers and fonts belong to their creators; online sources are used for
personal wallpapers only.
