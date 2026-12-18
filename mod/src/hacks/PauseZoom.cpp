// Pause Zoom: while the game is paused, the scroll wheel zooms into the level
// around the mouse pointer, hitboxes included (they're drawn on the level, so
// they zoom with it). While zoomed in, drag to pan around. The pause menu hides
// while zoomed in and comes back when you scroll all the way out; resuming puts
// the view back.
#include <core/Hacks.hpp>
#include <gui/Menu.hpp>
#include <Geode/modify/CCMouseDispatcher.hpp>
#include <Geode/modify/CCTouchDispatcher.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <algorithm>
#include <cmath>

using namespace geode::prelude;

namespace {
    bool s_zoomed = false;
    CCPoint s_oldPos;
    float s_oldScale = 1.f;
    bool s_panning = false;
    CCPoint s_lastTouch;

    PauseLayer* pauseLayer() {
        auto scene = CCDirector::get()->getRunningScene();
        return scene ? scene->getChildByType<PauseLayer>(0) : nullptr;
    }

    bool zoomAllowed(PlayLayer* pl) {
        return cmm::on("pausezoom") && pl && pl->m_isPaused && pauseLayer() && !cmm::gui::isOpen();
    }

    void resetZoom(PlayLayer* pl) {
        s_panning = false;
        if (!s_zoomed || !pl) return;
        pl->setScale(s_oldScale);
        pl->setPosition(s_oldPos);
        if (auto pause = pauseLayer()) pause->setVisible(true);
        s_zoomed = false;
    }

    // Move the layer by a screen-space offset (converted into its parent's space).
    void moveBy(PlayLayer* pl, CCPoint from, CCPoint to) {
        auto parent = pl->getParent();
        auto d = parent ? parent->convertToNodeSpace(to) - parent->convertToNodeSpace(from) : to - from;
        pl->setPosition(pl->getPosition() + d);
    }

    // Keep the screen filled: don't slide past the level's edges.
    void clampToScreen(PlayLayer* pl) {
        auto win = CCDirector::get()->getWinSize();
        auto box = pl->boundingBox();
        auto pos = pl->getPosition();
        if (box.getMinX() > 0.f) pos.x -= box.getMinX();
        if (box.getMaxX() < win.width) pos.x += win.width - box.getMaxX();
        if (box.getMinY() > 0.f) pos.y -= box.getMinY();
        if (box.getMaxY() < win.height) pos.y += win.height - box.getMaxY();
        pl->setPosition(pos);
    }
}

class $modify(CMMPauseZoomMouse, CCMouseDispatcher) {
    bool dispatchScrollMSG(float y, float x) {
        auto pl = PlayLayer::get();
        // With the menu open the wheel scrolls the menu, not the level.
        if (y == 0.f || !zoomAllowed(pl)) return CCMouseDispatcher::dispatchScrollMSG(y, x);
        if (!s_zoomed) {
            s_oldScale = pl->getScale();
            s_oldPos = pl->getPosition();
            s_zoomed = true;
        }
        // Scrolling up (negative y) zooms in.
        float rel = pl->getScale() / s_oldScale;
        float next = std::clamp(rel * (y < 0.f ? 1.15f : 1.f / 1.15f), 1.f, 10.f);

        // Pin the level point under the mouse: find it in the layer's own space
        // (whatever its anchor/pivot is), scale, then shift it back under the mouse.
        auto mouse = geode::cocos::getMousePos();
        auto local = pl->convertToNodeSpace(mouse);
        pl->setScale(s_oldScale * next);
        moveBy(pl, pl->convertToWorldSpace(local), mouse);
        clampToScreen(pl);

        if (next <= 1.001f) {
            resetZoom(pl);
        } else if (auto pause = pauseLayer()) {
            pause->setVisible(false);
        }
        return true;
    }
};

// While zoomed in, dragging pans the view (and doesn't click anything underneath).
class $modify(CMMPauseZoomTouch, CCTouchDispatcher) {
    void touches(CCSet* set, CCEvent* event, unsigned int type) {
        auto pl = PlayLayer::get();
        auto touch = set ? static_cast<CCTouch*>(set->anyObject()) : nullptr;
        if (!s_zoomed || !touch || !zoomAllowed(pl)) {
            if (type >= CCTOUCHENDED) s_panning = false;
            return CCTouchDispatcher::touches(set, event, type);
        }
        auto loc = touch->getLocation();
        switch (type) {
            case CCTOUCHBEGAN:
                s_panning = true;
                s_lastTouch = loc;
                break;
            case CCTOUCHMOVED:
                if (s_panning) {
                    moveBy(pl, s_lastTouch, loc);
                    clampToScreen(pl);
                    s_lastTouch = loc;
                }
                break;
            default:
                s_panning = false;
                break;
        }
    }
};

class $modify(CMMPauseZoomPlay, PlayLayer) {
    // The game runs again: back to the normal view.
    void postUpdate(float dt) {
        if (s_zoomed && !m_isPaused) resetZoom(this);
        PlayLayer::postUpdate(dt);
    }
    void resetLevel() {
        resetZoom(this);
        PlayLayer::resetLevel();
    }
    void onQuit() {
        resetZoom(this);
        PlayLayer::onQuit();
    }
};

namespace cmm {
    void registerPauseZoom() {
        Hack hack{"pausezoom", "Pause Zoom", "While paused, scroll to zoom into the level around the mouse (hitboxes too), and drag to look around. The pause menu hides while zoomed in; scroll back out to see it again.", Tab::Level, PC::Allowed};
        hack.enabled = true;
        add(std::move(hack));
    }
}
