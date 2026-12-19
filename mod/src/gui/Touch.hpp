#pragma once
// Touch controls for the Android build: the floating menu button, the level
// buttons (StartPos ◀ ▶, frame step ⏭), and taps on the open menu.
// The helpers below are plain maths so they can be tested on the host.
#include <algorithm>

namespace cmm::touch {
    struct Vec { float x = 0.f, y = 0.f; };
    struct Box { float x = 0.f, y = 0.f, w = 0.f, h = 0.f; };

    // Keeps a round button of radius r fully on a screen of size win.
    inline Vec clampButton(Vec p, Vec win, float r) {
        return {std::clamp(p.x, r, std::max(r, win.x - r)), std::clamp(p.y, r, std::max(r, win.y - r))};
    }
    inline bool insideBox(Vec p, Box b) {
        return p.x >= b.x && p.x <= b.x + b.w && p.y >= b.y && p.y <= b.y + b.h;
    }
    inline bool insideCircle(Vec p, Vec c, float r) {
        float dx = p.x - c.x, dy = p.y - c.y;
        return dx * dx + dy * dy <= r * r;
    }
    // A press that moved at most `slop` is a tap; more is a drag.
    inline bool isTap(Vec down, Vec up, float slop) { return insideCircle(up, down, slop); }
}

#ifndef CMM_TOUCH_HOST_ONLY
#if __has_include(<Geode/Geode.hpp>)
#include <Geode/Geode.hpp>
namespace cmm::touch {
    // Where the last touch was (the mouse position on Windows).
    cocos2d::CCPoint lastTouchPos();
    // The phone's round cbmm button, in cocos coordinates (Android; false elsewhere).
    bool menuButton(cocos2d::CCPoint& center, float& radius);
}
#endif
#endif
