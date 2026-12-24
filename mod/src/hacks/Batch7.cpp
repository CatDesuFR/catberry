// Seventh batch of QOLMod / Eclipse / Mega Hack style modules, written from
// scratch: Rainbow Icons, Auto Checkpoints and Stop Triggers on Death.
#include <core/Compat.hpp>
#include <core/Hacks.hpp>
#include <core/Log.hpp>
#include <features/Sim.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <algorithm>
#include <cmath>

using namespace geode::prelude;

namespace {
    // Hue 0-1 -> a bright colour.
    ccColor3B hue(float h) {
        h = h - std::floor(h);
        float r = std::clamp(std::fabs(h * 6.f - 3.f) - 1.f, 0.f, 1.f);
        float g = std::clamp(2.f - std::fabs(h * 6.f - 2.f), 0.f, 1.f);
        float b = std::clamp(2.f - std::fabs(h * 6.f - 4.f), 0.f, 1.f);
        return {static_cast<GLubyte>(r * 255), static_cast<GLubyte>(g * 255), static_cast<GLubyte>(b * 255)};
    }
}

class $modify(B7PlayLayer, PlayLayer) {
    struct Fields {
        float hueTime = 0.f;
        bool rainbowApplied = false;
        float sinceCheckpoint = 0.f;
    };

    // Back to the colours from the icon kit (player 2 has them swapped, like GD).
    void restoreColors() {
        auto gm = GameManager::get();
        auto c1 = gm->colorForIdx(gm->getPlayerColor()), c2 = gm->colorForIdx(gm->getPlayerColor2());
        if (m_player1) { m_player1->setColor(c1); m_player1->setSecondColor(c2); m_player1->updateGlowColor(); }
        if (m_player2) { m_player2->setColor(c2); m_player2->setSecondColor(c1); m_player2->updateGlowColor(); }
        if (m_player1 && m_player1->m_waveTrail) m_player1->m_waveTrail->setColor(c2);
        if (m_player2 && m_player2->m_waveTrail) m_player2->m_waveTrail->setColor(c1);
    }

    // Rainbow Icons: the players' colours (and wave trail) cycle through the rainbow.
    void rainbow(float dt) {
        auto f = m_fields.self();
        if (!cmm::on("rainbowicons")) {
            if (f->rainbowApplied) { restoreColors(); f->rainbowApplied = false; }
            return;
        }
        f->rainbowApplied = true;
        f->hueTime += dt * std::clamp(cmm::val<float>("rainbowicons.speed", 0.5f), 0.05f, 5.f);
        bool trail = cmm::val<bool>("rainbowicons.trail", true);
        int i = 0;
        for (auto p : {m_player1, m_player2}) {
            if (!p) continue;
            float h = f->hueTime + i++ * 0.25f;  // player 2 a bit further round the wheel
            auto c1 = hue(h), c2 = hue(h + 0.5f);
            p->setColor(c1);
            p->setSecondColor(c2);
            if (trail && p->m_waveTrail) p->m_waveTrail->setColor(c1);
            if (trail && p->m_regularTrail) p->m_regularTrail->setColor(c1);
        }
    }

    // Auto Checkpoints: in practice mode, a checkpoint every few seconds.
    void autoCheckpoint(float dt) {
        auto f = m_fields.self();
        if (!cmm::on("autocheckpoints") || !m_isPracticeMode || m_playerDied || m_levelEndAnimationStarted || m_isPaused) {
            f->sinceCheckpoint = 0.f;
            return;
        }
        f->sinceCheckpoint += dt;
        float every = std::clamp(cmm::val<float>("autocheckpoints.every", 2.f), 0.25f, 30.f);
        if (f->sinceCheckpoint < every) return;
        f->sinceCheckpoint = 0.f;
        this->markCheckpoint();
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        if (cmm::sim::simulating() || cmm::sim::engineRunning()) return;
        rainbow(dt);
        autoCheckpoint(dt);
    }

    void resetLevel() {
        PlayLayer::resetLevel();
        m_fields->sinceCheckpoint = 0.f;
    }

    // Stop Triggers on Death: once you die the level stands still (moving
    // objects, triggers, the camera) until the respawn, instead of playing on.
    void update(float dt) {
        if (cmm::on("stoptriggersondeath") && m_playerDied && !m_levelEndAnimationStarted && !cmm::sim::engineRunning()) {
            // The respawn is a delayed action, not part of update: it still comes.
            return;
        }
        PlayLayer::update(dt);
    }
};

namespace cmm {
    void registerBatch7() {
        using enum Tab;
        constexpr auto OK = PC::Allowed;

        add({"rainbowicons", "Rainbow Icons", "Your icon's colours cycle through the rainbow (both players in dual).", Player, OK,
            false, [] {
                optFloat("Speed", "rainbowicons.speed", 0.5f, 0.05f, 5.f, "%.2f");
                optBool("Wave trail and trail too", "rainbowicons.trail", true);
            }});
        add({"autocheckpoints", "Auto Checkpoints", "In practice mode, places a checkpoint every few seconds.", Level, OK,
            false, [] {
                optFloat("Every (seconds)", "autocheckpoints.every", 2.f, 0.25f, 30.f, "%.2f s");
            }});
        add({"stoptriggersondeath", "Stop Triggers on Death", "When you die, the level freezes (moving objects, triggers, camera) until you respawn.", Level, OK});
    }
}
