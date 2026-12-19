#include <core/Compat.hpp>
#include "Touch.hpp"
#include "Menu.hpp"
#include <core/Hacks.hpp>
#include <features/StartPos.hpp>
#include <Geode/modify/CCTouchDispatcher.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <imgui.h>
#include <imgui-cocos.hpp>

using namespace geode::prelude;

namespace cmm::more { void requestFrameStep(); }

namespace cmm::touch {
    namespace {
        CCPoint s_last{};
    }

    CCPoint lastTouchPos() {
#if CMM_ANDROID
        return s_last;
#else
        return geode::cocos::getMousePos();
#endif
    }
}

#if !CMM_ANDROID
namespace cmm::touch {
    bool menuButton(CCPoint&, float&) { return false; }
}
#endif

#if CMM_ANDROID
namespace cmm::touch {
    namespace {
        constexpr float kRadius = 22.f;   // menu button
        constexpr float kLevelR = 20.f;   // level buttons
        constexpr float kSlop = 10.f;
        constexpr int kPriority = -10000; // before GD's menus and popups

        Vec v(CCPoint p) { return {p.x, p.y}; }

        CCDrawNode* circle(float r, ccColor4F fill) {
            auto n = CCDrawNode::create();
            n->drawDot({0, 0}, r, fill);
            return n;
        }

        // A triangle pointing left (dir -1) or right (dir 1), with a bar for "step".
        void arrow(CCDrawNode* n, int dir, bool bar) {
            float s = 8.f;
            CCPoint tri[3] = {{dir * s, 0}, {-dir * s * 0.7f, s}, {-dir * s * 0.7f, -s}};
            n->drawPolygon(tri, 3, {1, 1, 1, 0.95f}, 0, {0, 0, 0, 0});
            if (bar) {
                CCPoint r[4] = {{s + 1, -s}, {s + 4, -s}, {s + 4, s}, {s + 1, s}};
                n->drawPolygon(r, 4, {1, 1, 1, 0.95f}, 0, {0, 0, 0, 0});
            }
        }
    }

    // Kept across scenes: the menu button everywhere, and the StartPos and
    // frame step buttons while a level is open and those hacks are on.
    class Overlay;
    namespace { Overlay* s_overlay = nullptr; }

    class Overlay : public CCLayer {
        CCNode* m_menuBtn = nullptr;
        CCNode* m_prev = nullptr;
        CCNode* m_next = nullptr;
        CCNode* m_step = nullptr;
        enum class Held { None, Menu, Prev, Next, Step } m_held = Held::None;
        CCPoint m_down{}, m_grab{};
        bool m_dragging = false;

        bool init() override {
            if (!CCLayer::init()) return false;
            this->setID("cbmm-touch-overlay"_spr);
            this->setZOrder(10000);
            auto win = CCDirector::sharedDirector()->getWinSize();

            m_menuBtn = circle(kRadius, {0.12f, 0.1f, 0.18f, 0.85f});
            auto ring = CCDrawNode::create();
            ring->drawCircle({0, 0}, kRadius, {0, 0, 0, 0}, 2.f, {0.75f, 0.55f, 1.f, 1.f}, 32);
            m_menuBtn->addChild(ring);
            auto label = CCLabelBMFont::create("cbmm", "bigFont.fnt");
            label->setScale(0.32f);
            m_menuBtn->addChild(label);
            auto saved = Vec{val<float>("touch.btn.x", win.width - 40.f), val<float>("touch.btn.y", win.height - 70.f)};
            auto p = clampButton(saved, {win.width, win.height}, kRadius);
            m_menuBtn->setPosition({p.x, p.y});
            this->addChild(m_menuBtn);

            auto make = [&](int dir, bool bar, CCPoint pos) {
                auto n = circle(kLevelR, {0.f, 0.f, 0.f, 0.45f});
                auto a = CCDrawNode::create();
                arrow(a, dir, bar);
                n->addChild(a);
                n->setPosition(pos);
                n->setVisible(false);
                this->addChild(n);
                return n;
            };
            m_prev = make(-1, false, {win.width / 2 - 55.f, 34.f});
            m_next = make(1, false, {win.width / 2 + 55.f, 34.f});
            m_step = make(1, true, {win.width - 40.f, 34.f});

            this->setTouchEnabled(true);
            this->scheduleUpdate();
            return true;
        }

        void registerWithTouchDispatcher() override {
            CCDirector::sharedDirector()->getTouchDispatcher()->addTargetedDelegate(this, kPriority, true);
        }

        static float btnScale() { return std::clamp(val<float>("touch.btn.scale", 1.f), 0.6f, 2.5f); }
        static float btnRadius() { return kRadius * btnScale(); }

        void update(float) override {
            auto pl = PlayLayer::get();
            // Hidden while a level is being played (shown when paused), if asked.
            bool hide = pl && !pl->m_isPaused && val<bool>("touch.btn.hideingame", false);
            m_menuBtn->setVisible(!hide);
            if (m_menuBtn->getScale() != btnScale()) {
                m_menuBtn->setScale(btnScale());
                auto win = CCDirector::sharedDirector()->getWinSize();
                auto c = clampButton(v(m_menuBtn->getPosition()), {win.width, win.height}, btnRadius());
                m_menuBtn->setPosition({c.x, c.y});
            }
            bool sp = pl && on("startposswitcher");
            m_prev->setVisible(sp);
            m_next->setVisible(sp);
            m_step->setVisible(pl && on("framestepper"));
        }

        static bool hit(CCNode* n, CCPoint p, float r) {
            return n->isVisible() && insideCircle(v(p), v(n->getPosition()), r + 6.f);
        }

        bool ccTouchBegan(CCTouch* touch, CCEvent*) override {
            auto p = touch->getLocation();
            m_down = p;
            m_dragging = false;
            if (hit(m_menuBtn, p, btnRadius())) {
                m_held = Held::Menu;
                m_grab = m_menuBtn->getPosition() - p;
            } else if (hit(m_prev, p, kLevelR)) m_held = Held::Prev;
            else if (hit(m_next, p, kLevelR)) m_held = Held::Next;
            else if (hit(m_step, p, kLevelR)) m_held = Held::Step;
            else return false;  // not ours: the game gets it
            return true;
        }

        void ccTouchMoved(CCTouch* touch, CCEvent*) override {
            if (m_held != Held::Menu) return;
            auto p = touch->getLocation();
            if (!m_dragging && !isTap(v(m_down), v(p), kSlop)) m_dragging = true;
            if (!m_dragging) return;
            auto win = CCDirector::sharedDirector()->getWinSize();
            auto c = clampButton(v(p + m_grab), {win.width, win.height}, btnRadius());
            m_menuBtn->setPosition({c.x, c.y});
        }

        void ccTouchEnded(CCTouch* touch, CCEvent*) override {
            auto held = std::exchange(m_held, Held::None);
            if (held == Held::Menu && m_dragging) {
                save<float>("touch.btn.x", m_menuBtn->getPositionX());
                save<float>("touch.btn.y", m_menuBtn->getPositionY());
                return;
            }
            if (!isTap(v(m_down), v(touch->getLocation()), kSlop * 3.f)) return;
            auto pl = PlayLayer::get();
            switch (held) {
                case Held::Menu: gui::toggle(); break;
                case Held::Prev: if (pl) startpos::step(pl, -1); break;
                case Held::Next: if (pl) startpos::step(pl, 1); break;
                case Held::Step: if (pl) more::requestFrameStep(); break;
                case Held::None: break;
            }
        }

        void ccTouchCancelled(CCTouch*, CCEvent*) override { m_held = Held::None; }

    public:
        bool button(CCPoint& c, float& r) const {
            if (!m_menuBtn->isVisible()) return false;
            c = m_menuBtn->getPosition();
            r = btnRadius();
            return true;
        }

        static Overlay* create() {
            auto ret = new Overlay();
            if (ret->init()) { ret->autorelease(); s_overlay = ret; return ret; }
            delete ret;
            return nullptr;
        }
    };
}

namespace cmm::touch {
    bool menuButton(CCPoint& c, float& r) { return s_overlay && s_overlay->button(c, r); }
}

// Added once the game has loaded, then kept on every scene.
class $modify(CMMTouchMenuLayer, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;
        static bool added = false;
        if (!added) {
            if (auto o = cmm::touch::Overlay::create()) {
                added = true;
                this->addChild(o);
                SceneManager::get()->keepAcrossScenes(o);
            }
        }
        return true;
    }
};

// gd-imgui-cocos decides whether a touch is the menu's from where the finger
// was last frame, so the first tap on the open menu would go to the game (and
// the menu would miss it). Decide here, from where this touch actually is.
class $modify(CMMTouchDispatcher, CCTouchDispatcher) {
    static void onModify(auto& self) {
        (void)self.setHookPriority("cocos2d::CCTouchDispatcher::touches", Priority::First);
    }

    void touches(CCSet* touches, CCEvent* event, unsigned int type) {
        auto touch = touches ? static_cast<CCTouch*>(touches->anyObject()) : nullptr;
        if (touch) cmm::touch::s_last = touch->getLocation();
        if (touch && type == CCTOUCHBEGAN && cmm::gui::isOpen() && ImGuiCocos::get().isInitialized()) {
            auto f = ImGuiCocos::cocosToFrame(touch->getLocation());
            // The cbmm button is drawn above the menu: it gets the tap (to close it).
            CCPoint bc;
            float br;
            auto loc = touch->getLocation();
            if (cmm::touch::menuButton(bc, br) && cmm::touch::insideCircle({loc.x, loc.y}, {bc.x, bc.y}, br + 6.f)) {
                CCTouchDispatcher::touches(touches, event, type);
                return;
            }
            if (cmm::gui::menuContains(f.x, f.y)) {
                auto& io = ImGui::GetIO();
                io.AddMouseSourceEvent(ImGuiMouseSource_TouchScreen);
                io.AddMousePosEvent(f.x, f.y);
                io.AddMouseButtonEvent(0, true);
                return;  // the menu's, not the game's
            }
            // A tap outside the panel closes the menu (QOLMod style) and stays out of the game.
            if (cmm::gui::mobileLayout()) {
                cmm::gui::toggle();
                return;
            }
        }
        CCTouchDispatcher::touches(touches, event, type);
    }
};
#endif
