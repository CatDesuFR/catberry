# v1.2.9

- New page, App/Taskbar Tweaks (KDE Plasma): a Transparent, Glassy or Plastic (frosted, milky) look for the taskbar and for app windows, ticked separately. The taskbar look keeps your own Plasma theme and only changes the blur and tint behind the panel; the apps look makes normal windows see-through. Blurring behind apps needs the Better Blur DX KWin add-on, and roofce offers to install it. Unticking brings your own look back.
- New Library source, ScreenPlay: if you have ScreenPlay (free on Steam), the Workshop wallpapers you subscribe to appear here, played straight from Steam's folder. Video and GIF wallpapers work; QML, web and Godot ones do not yet.

# v1.2.8

- New sound option, "Mute while another app is open": the wallpaper's video sound and the background track go silent whenever a window is open on the desktop, and come back when you minimize everything or show the desktop. Off by default; turn it on under the sound volume. It asks the compositor which windows are open (KDE's KWin and the wlroots compositors, Sway and Hyprland, are supported); on a compositor that doesn't tell, the sound just plays as before.

# v1.2.7

- After an update, the running wallpaper is restarted as the new version (the background track didn't play until logging out).
