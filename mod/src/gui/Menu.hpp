#pragma once

namespace cmm::gui {
    void setup();
    void draw();
    void applyTheme();

    bool isOpen();
    // Whether a point (ImGui frame coordinates) is on one of the menu's windows.
    bool menuContains(float x, float y);
    void toggle();
    // One centred panel (categories left, hacks right) instead of floating windows.
    // Default on Android; a setting on PC.
    bool mobileLayout();

    // Keybinds: right-click a hack in the menu, then press a key.
    // Returns true if the key was used to set a bind (so the game shouldn't see it).
    bool captureBindKey(int key);

    // Jump Keys options: the extra keys (add, remove) and the default ones.
    void jumpKeyOptions();
}
