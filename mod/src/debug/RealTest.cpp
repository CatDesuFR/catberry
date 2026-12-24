// Developer test on a saved (downloaded) level with one of your macros. Only
// runs if "selftest-real.txt" exists in the mod's save folder (deleted when it
// starts). The file holds three lines: the level's name, the macro's name, and
// a mode:
//   preload  - Replay Bot + Frame Window Counter with the loading screen:
//              how many clicks it measures, how many are "?", whether the
//              macro dies, then plays 20 s and counts the markers
//   live     - Replay Bot with the Frame Window Counter measuring while it
//              plays (no loading screen, your counter range): after 60 s or
//              the end, logs per game mode how many presses were measured,
//              "?", over 10 or dropped
//   end      - plays the macro to the end with noclip: counts camera shakes
//              (No End Shake off, then on) and screenshots the end screen
//              with End Screen Stats
// Writes "REALTEST" lines to the Geode log; your settings are put back.
#include <core/Compat.hpp>
#include <core/Hacks.hpp>
#include <features/FrameWindow.hpp>
#include <features/Replay.hpp>
#include <features/Sim.hpp>
#include <features/ClickBeforeFrames.hpp>
#include <Geode/modify/EndLevelLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <filesystem>
#include <fstream>
#include <iterator>

using namespace geode::prelude;

namespace {
    bool s_active = false;
    std::string s_mode;
    bool s_autoHolding = false;
    unsigned s_autoReleaseAt = 0;
    std::string s_macroName;
    std::vector<std::pair<unsigned, bool>> s_script;
    size_t s_scriptAt = 0;
    bool s_scripted = false;
    GJGameLevel* s_level = nullptr;
    std::vector<std::pair<std::string, bool>> s_saved;
    int s_frames = 0, s_shakes = 0, s_blockedRun = 0, s_run = 0;
    bool s_loggedLoad = false;
    bool s_savedPreload = true;
    bool s_liveDied = false;

    std::filesystem::path saveDir() { return std::filesystem::path(Mod::get()->getSaveDir().native()); }

    void setHack(std::string_view id, bool on) {
        if (auto h = cmm::find(id); h && h->enabled != on) h->enabled = on;
    }

    void restore() {
        if (s_mode == "live") cmm::val<bool>("framecounter.preload", true) = s_savedPreload;
        for (auto& [id, on] : s_saved) setHack(id, on);
        s_saved.clear();
        cmm::replay::clearBot();
        s_active = false;
    }

    void shot(char const* name) {
        auto size = CCDirector::get()->getWinSize();
        auto rt = CCRenderTexture::create(static_cast<int>(size.width), static_cast<int>(size.height));
        rt->begin();
        CCDirector::get()->getRunningScene()->visit();
        rt->end();
        auto img = rt->newCCImage(true);
        if (img) {
            img->saveToFile((saveDir() / name).string().c_str(), false);
            img->release();
        }
    }

    // A downloaded level, or one of your own (created) levels.
    GJGameLevel* findSaved(std::string const& name) {
        if (auto levels = GameLevelManager::get()->getSavedLevels(false, 0)) {
            for (auto l : CCArrayExt<GJGameLevel*>(levels)) {
                if (l && std::string(l->m_levelName) == name) return l;
            }
        }
        if (auto local = LocalLevelManager::get()->m_localLevels) {
            for (auto l : CCArrayExt<GJGameLevel*>(local)) {
                if (l && std::string(l->m_levelName) == name) return l;
            }
        }
        if (auto online = GameLevelManager::get()->m_onlineLevels) {
            for (auto [key, obj] : CCDictionaryExt<std::string, GJGameLevel*>(online)) {
                if (obj && std::string(obj->m_levelName) == name) return obj;
            }
        }
        int n = 0;
        if (auto levels = GameLevelManager::get()->getSavedLevels(false, 0)) {
            for (auto l : CCArrayExt<GJGameLevel*>(levels)) if (l && n++ < 40) log::info("REALTEST saved level: {}", std::string(l->m_levelName));
        }
        return nullptr;
    }
}

// Counts camera shakes that get through (after No End Shake's own hook).
namespace {
    // Survives `horizon` ticks on a hidden copy when pressing now and holding `hold` ticks (0: no press)?
    bool autoSurvives(PlayLayer* pl, int hold, int horizon, bool second = false);
    bool autoSurvivesBoth(PlayLayer* pl, int hold, int horizon) {
        if (!autoSurvives(pl, hold, horizon)) return false;
        // Dual: one click moves both players, and both have to live.
        if (pl->m_gameState.m_isDualMode && pl->m_player2) return autoSurvives(pl, hold, horizon, true);
        return true;
    }
    bool autoSurvives(PlayLayer* pl, int hold, int horizon, bool second) {
        auto p = cmm::sim::scratch(pl, second ? 189 : 190);
        if (!p) return true;
        cmm::sim::copyState(p, second ? pl->m_player2 : pl->m_player1);
        cmm::sim::clearStopped();
        bool alive = true;
        for (int k = 0; k < horizon; k++) {
            if (hold > 0 && k == 0) p->pushButton(PlayerButton::Jump);
            if (hold > 0 && k == hold) p->releaseButton(PlayerButton::Jump);
            if (!cmm::sim::step(pl, p)) { alive = cmm::sim::stopped(); break; }
            if (cmm::sim::stopped()) break;
        }
        cmm::sim::restoreTouched();
        return alive;
    }

    // At the start of a tick (where a click acts on that same tick): press when
    // doing nothing would die, with the first hold that survives.
    void autoPlay(PlayLayer* pl) {
        if (s_scripted) {
            unsigned now = pl->m_gameState.m_currentProgress;
            while (s_scriptAt < s_script.size() && s_script[s_scriptAt].first <= now) {
                if (s_scriptAt < 4) log::info("REALTEST rerecord: click {} at {} (due {})", s_script[s_scriptAt].second, now, s_script[s_scriptAt].first);
                pl->handleButton(s_script[s_scriptAt].second, 1, true);
                s_scriptAt++;
            }
            return;
        }
        unsigned now = pl->m_gameState.m_currentProgress, ppt = std::max(1u, cmm::cbf::progressPerTick());
        if (s_autoHolding) {
            if (now >= s_autoReleaseAt) { pl->handleButton(false, 1, true); s_autoHolding = false; }
            return;
        }
        if (autoSurvivesBoth(pl, 0, 90)) return;
        static unsigned s_lastNone = 0;
        if (now - s_lastNone > 40) log::info("REALTEST autorecord: no hold survives at {} (x {:.1f} y {:.1f})", now, pl->m_player1->m_position.x, pl->m_player1->m_position.y);
        for (int hold : {1, 4, 8, 14, 22, 34, 50, 75, 110}) {
            if (!autoSurvivesBoth(pl, hold, std::max(120, hold + 60))) continue;
            log::info("REALTEST autorecord: press at {} hold {} (x {:.1f} y {:.1f} yVel {:.2f})", now, hold, pl->m_player1->m_position.x, pl->m_player1->m_position.y, pl->m_player1->m_yVelocity);
            pl->handleButton(true, 1, true);
            s_autoHolding = true;
            s_autoReleaseAt = now + static_cast<unsigned>(hold) * ppt;
            return;
        }
        s_lastNone = now;
    }
}

class $modify(RealTestShake, GJBaseGameLayer) {
    static void onModify(auto& self) { (void)self.setHookPriority("GJBaseGameLayer::shakeCamera", Priority::Last); }
    void processCommands(CMM_PROCESS_COMMANDS_PARAMS) {
        auto pl = PlayLayer::get();
        if (s_active && pl && static_cast<GJBaseGameLayer*>(pl) == this && pl->m_gameState.m_currentProgress < 120) {
#if CMM_GD_2091
            log::info("REALTEST step: progress {} half {} last {} dt {:.5f} x {:.3f}", pl->m_gameState.m_currentProgress, isHalfTick, isLastTick, dt, pl->m_player1->m_position.x);
#endif
        }
        if (s_active && s_mode == "autorecord" && pl && static_cast<GJBaseGameLayer*>(pl) == this && pl->m_player1 &&
            !pl->m_playerDied && !pl->m_levelEndAnimationStarted)
            autoPlay(pl);
        GJBaseGameLayer::processCommands(CMM_PROCESS_COMMANDS_ARGS);
    }

    void shakeCamera(float duration, float strength, float interval) {
        if (s_active && s_mode == "end") s_shakes++;
        GJBaseGameLayer::shakeCamera(duration, strength, interval);
    }
};

class $modify(RealTestLayer, PlayLayer) {
    // The macro is from the start of the level: GD would start a level with
    // start positions from the last one.
    void startGame() {
        PlayLayer::startGame();
        if (s_active && m_startPosObject && s_mode != "shots") {
            log::info("REALTEST: the level has start positions; playing from the start");
            this->setActiveStartPosObject(nullptr);
            this->resetLevel();
        }
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        bool was = m_playerDied;
        PlayLayer::destroyPlayer(player, object);
        if (s_active && s_mode == "live" && !was && m_playerDied && object != m_anticheatSpike) {
            s_liveDied = true;
            log::info("REALTEST live: the bot died at {:.1f}% as {}", this->getCurrentPercent(),
                m_player1->m_isBall ? "ball" : m_player1->m_isShip ? "ship" : m_player1->m_isDart ? "wave" : "other");
        }
        if (s_active && s_mode == "autorecord" && !was && m_playerDied && object != m_anticheatSpike) {
            log::info("REALTEST autorecord: died at {:.1f}% (object {}) at progress {}, x {:.1f} y {:.1f}", this->getCurrentPercent(), object ? object->m_objectID : -1,
                m_gameState.m_currentProgress, m_player1->m_position.x, m_player1->m_position.y);
            s_autoHolding = false;
            restore();
            log::info("REALTEST DONE");
            return;
        }
        if (!s_active || s_mode != "play" || was || !m_playerDied || object == m_anticheatSpike) return;
        log::info("REALTEST play: the bot died at {:.1f}% (x {:.0f}, progress {}), object {}", this->getCurrentPercent(),
            m_player1->getPositionX(), m_gameState.m_currentProgress, object ? object->m_objectID : -1);
        auto mode = [](PlayerObject* p) {
            if (!p) return std::string("none");
            return std::string(p->m_isShip ? "ship" : p->m_isDart ? "wave" : p->m_isBall ? "ball" : p->m_isBird ? "ufo" : p->m_isRobot ? "robot"
                : p->m_isSpider ? "spider" : p->m_isSwing ? "swing" : "cube");
        };
        log::info("REALTEST play: dead player {}, dual {}, p1 {} at ({:.1f},{:.1f}) yVel {:.3f}, p2 {} at ({:.1f},{:.1f}) yVel {:.3f}",
            player == m_player2 ? 2 : 1, m_gameState.m_isDualMode, mode(m_player1), m_player1->getPositionX(), m_player1->getPositionY(), m_player1->m_yVelocity,
            mode(m_player2), m_player2 ? m_player2->getPositionX() : 0.f, m_player2 ? m_player2->getPositionY() : 0.f, m_player2 ? m_player2->m_yVelocity : 0.0);
        // What is around the death: objects near the player, and whether they moved from where the level placed them.
        if (object) log::info("REALTEST play: killer id {} at ({:.1f},{:.1f}) start ({:.1f},{:.1f}) type {}", object->m_objectID,
            object->getPositionX(), object->getPositionY(), object->m_startPosition.x, object->m_startPosition.y, int(object->m_objectType));
        {
            int n = 0;
            float px = m_player1->getPositionX(), py = m_player1->getPositionY();
            for (auto obj : CCArrayExt<GameObject*>(m_objects)) {
                if (!obj || std::abs(obj->getPositionX() - px) > 90.f || std::abs(obj->getPositionY() - py) > 90.f) continue;
                if (obj->m_objectType == GameObjectType::Decoration && obj != object) continue;
                if (n++ >= 40) break;
                log::info("REALTEST near: id {} type {} at ({:.1f},{:.1f}) start ({:.1f},{:.1f}) visible {} opacity {}", obj->m_objectID, int(obj->m_objectType),
                    obj->getPositionX(), obj->getPositionY(), obj->m_startPosition.x, obj->m_startPosition.y, obj->isVisible(), int(obj->getOpacity()));
            }
        }
        restore();
        log::info("REALTEST DONE");
        this->onQuit();
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        if (!s_active || PlayLayer::get() != this) return;
        if (!m_level || std::string(m_level->m_levelName) != std::string(s_level->m_levelName)) { restore(); log::info("REALTEST stopped (left the level)"); return; }
        if (s_mode == "end" && !m_playerDied && !m_levelEndAnimationStarted) {
            // A few clicks, so the end screen has some to count.
            if (++s_frames % 150 == 60) this->handleButton(true, 1, true);
            if (s_frames % 150 == 70) this->handleButton(false, 1, true);
        }
        if (s_mode == "batch7") {
            static float t = 0.f, deadAt = -1.f, deadX = 0.f;
            static int deaths = 0;
            if (s_frames++ == 0) { t = 0.f; deadAt = -1.f; deaths = 0; this->togglePracticeMode(true); }
            t += dt;
            auto c = m_player1->getColor();
            if (s_frames % 60 == 1) log::info("REALTEST b7 t {:.2f} color {},{},{} checkpoints {} x {:.0f} dead {}", t, c.r, c.g, c.b,
                m_checkpointArray ? m_checkpointArray->count() : 0, m_player1->getPositionX(), m_playerDied);
            if (m_playerDied && deadAt < 0) { deadAt = t; deadX = m_objectLayer->getPositionX(); deaths++; }
            if (m_playerDied && deadAt >= 0 && t - deadAt > 0.4f && t - deadAt < 0.45f)
                log::info("REALTEST b7 0.4 s after death: level moved {:.1f} px", m_objectLayer->getPositionX() - deadX);
            if (!m_playerDied && deadAt >= 0) { log::info("REALTEST b7 respawned {:.2f} s after death at x {:.0f}", t - deadAt, m_player1->getPositionX()); deadAt = -1.f; }
            if (t > 12.f || deaths > 2) { log::info("REALTEST b7 deaths {}", deaths); restore(); log::info("REALTEST DONE"); this->onQuit(); }
            return;
        }
        if (s_mode == "shots") {
            ++s_frames;
            for (int sec : {1, 3, 20, 40, 60})
                if (s_frames == 240 * sec) shot(fmt::format("selftest-shot-{}.png", sec).c_str());
            if (s_frames == 240 * 3) {
                int copies = 0, clouds = 0;
                log::info("REALTEST shots: {} objects, player at ({:.0f},{:.0f})", m_objects->count(), m_player1->getPositionX(), m_player1->getPositionY());
                for (auto obj : CCArrayExt<GameObject*>(m_objects)) {
                    float px = m_player1->getPositionX();
                    bool copy = obj->m_isNoTouch && std::abs(obj->getPositionX() - px) < 300.f;
                    bool cloud = obj->m_objectID == 129 || obj->m_objectID == 222 || obj->m_objectID == 936;
                    if ((copy && copies++ < 6) || (cloud && clouds++ < 1)) {
                        std::string groups;
                        if (obj->m_groups) for (int i = 0; i < obj->m_groupCount; i++) groups += fmt::format("{} ", (*obj->m_groups)[i]);
                        log::info("REALTEST shots: {} id {} at ({:.0f},{:.0f}) opacity {} visible {} parent {} groups {}", copy ? "copy" : "cloud", obj->m_objectID,
                            obj->getPositionX(), obj->getPositionY(), (int)obj->getOpacity(), obj->isVisible(), obj->getParent() != nullptr, groups);
                    }
                }
            }
            if (s_frames >= 240 * 61) { restore(); log::info("REALTEST DONE"); this->onQuit(); }
            return;
        }
        if (s_mode == "live") {
            bool done = s_liveDied || s_frames >= 240 * 200;
            if (s_frames == 240 * 9) shot("selftest-live.png");
            if (s_frames % (240 * 10) == 0 || done)
                log::info("REALTEST live at {:.1f}%: {}", this->getCurrentPercent(), cmm::fw::debugStats());
            if (done) {
                log::info("REALTEST live: {} after {:.1f} s", s_liveDied ? "died" : "played", s_frames / 240.f);
                restore();
                log::info("REALTEST DONE");
                this->onQuit();
            }
            return;
        }
        if (s_mode == "preload") {
            if (cmm::fw::loading()) return;
            if (!s_loggedLoad) {
                s_loggedLoad = true;
                s_frames = 0;
                log::info("REALTEST loading screen finished");
            }
            if (++s_frames < 240 * 20) return;
            log::info("REALTEST played 20 s, at {:.1f}%, dead {}", this->getCurrentPercent(), m_playerDied);
            restore();
            log::info("REALTEST DONE");
            this->onQuit();
        }
    }

    void levelComplete() {
        if (s_active && s_mode == "autorecord") {
            if (s_autoHolding) { this->handleButton(false, 1, true); s_autoHolding = false; }
            bool saved = cmm::replay::saveCurrent(s_macroName);
            log::info("REALTEST autorecord: finished the level, {} clicks, saved as {}: {}", cmm::replay::botInputs(), s_macroName, saved);
            restore();
            log::info("REALTEST DONE");
        }
        PlayLayer::levelComplete();
        if (s_active && s_mode == "live") {
            log::info("REALTEST live at the end: {}", cmm::fw::debugStats());
            restore();
            log::info("REALTEST DONE");
            return;
        }
        if (s_active && s_mode == "play") {
            log::info("REALTEST play: the bot finished the level");
            restore();
            log::info("REALTEST DONE");
            return;
        }
        if (!s_active || s_mode != "end") return;
        log::info("REALTEST run {} (No End Shake {}): level complete, {} camera shakes so far", s_run, s_run == 0 ? "off" : "on", s_shakes);
    }
};

class $modify(RealTestEnd, EndLevelLayer) {
    void showLayer(bool instant) {
        EndLevelLayer::showLayer(instant);
        if (!s_active || s_mode != "end") return;
        Ref<EndLevelLayer> self = this;
        // What moves while the end screen comes in: track positions for 2 s.
        struct Track : CCNode {
            Ref<EndLevelLayer> end;
            int frames = 0;
            float pl = 0, layer = 0, main = 0, scene = 0;
            CCPoint pl0, layer0, main0, scene0;
            void tick(float) {
                auto pl = PlayLayer::get();
                auto sc = CCDirector::get()->getRunningScene();
                auto dev = [](CCPoint a, CCPoint b) { return std::max(std::abs(a.x - b.x), std::abs(a.y - b.y)); };
                if (frames == 0) { pl0 = pl ? pl->getPosition() : CCPoint{}; layer0 = end->getPosition(); main0 = end->m_mainLayer->getPosition(); scene0 = sc->getPosition(); }
                if (pl) this->pl = std::max(this->pl, dev(pl->getPosition(), pl0));
                layer = std::max(layer, dev(end->getPosition(), layer0));
                scene = std::max(scene, dev(sc->getPosition(), scene0));
                if (++frames >= 480) {
                    log::info("REALTEST run {}: moved while the end screen came in: level layer {:.1f}, end layer {:.1f}, scene {:.1f}", s_run, this->pl, layer, scene);
                    this->unscheduleAllSelectors();
                    this->removeFromParent();
                }
            }
        };
        auto track = new Track();
        track->autorelease();
        track->end = this;
        CCDirector::get()->getRunningScene()->addChild(track);
        track->schedule(schedule_selector(Track::tick));
        // Let the shake and drop-in finish, then look.
        self->runAction(CCSequence::create(CCDelayTime::create(2.6f), CallFuncExt::create([self] {
            log::info("REALTEST run {} (No End Shake {}): {} camera shakes in total", s_run, s_run == 0 ? "off" : "on", s_shakes);
            shot(s_run == 0 ? "selftest-end-off.png" : "selftest-end-on.png");
            if (s_run == 0) {
                s_run = 1;
                s_shakes = 0;
                setHack("noendshake", true);
                if (auto pl = PlayLayer::get()) {
                    self->removeFromParent();
                    pl->resetLevel();
                }
                return;
            }
            restore();
            log::info("REALTEST DONE");
            if (auto pl = PlayLayer::get()) pl->onQuit();
        }), nullptr));
    }
};

class $modify(RealTestMenu, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;
        std::error_code ec;
        // selftest-copy.txt: open a saved online level that isn't copyable and press Copy.
        if (auto ct = saveDir() / "selftest-copy.txt"; std::filesystem::exists(ct, ec)) {
            std::filesystem::remove(ct, ec);
            GJGameLevel* pick = nullptr;
            if (auto saved = GameLevelManager::get()->getSavedLevels(false, 0)) {
                for (auto lvl : CCArrayExt<GJGameLevel*>(saved)) {
                    if (lvl->m_levelID.value() > 0 && lvl->m_password.value() == 0) { pick = lvl; break; }
                }
            }
            if (!pick) { log::info("COPYTEST no saved online level without copy"); return true; }
            int before = LocalLevelManager::get()->m_localLevels ? LocalLevelManager::get()->m_localLevels->count() : -1;
            log::info("COPYTEST level {} ({}), password {}, local levels {}", pick->m_levelName, pick->m_levelID.value(), pick->m_password.value(), before);
            bool wasOn = cmm::on("copybypass");
            setHack("copybypass", true);
            auto info = LevelInfoLayer::create(pick, false);
            auto scene = CCScene::create();
            scene->addChild(info);
            CCDirector::get()->replaceScene(scene);
            Loader::get()->queueInMainThread([info, before, wasOn] {
                info->tryCloneLevel(nullptr);
                Loader::get()->queueInMainThread([before, wasOn] {
                    setHack("copybypass", wasOn);
                    std::string texts;
                    std::function<void(CCNode*)> walk = [&](CCNode* n) {
                        if (auto l = typeinfo_cast<CCLabelBMFont*>(n)) texts += std::string(l->getString()) + " | ";
                        for (auto c : CCArrayExt<CCNode*>(n->getChildren())) walk(c);
                    };
                    if (auto sc = CCDirector::get()->getRunningScene()) {
                        for (auto c : CCArrayExt<CCNode*>(sc->getChildren())) if (typeinfo_cast<FLAlertLayer*>(c)) walk(c);
                    }
                    int after = LocalLevelManager::get()->m_localLevels ? LocalLevelManager::get()->m_localLevels->count() : -1;
                    log::info("COPYTEST alert: {} local levels now {} (before {})", texts.empty() ? std::string("(none)") : texts, after, before);
                });
            });
            return true;
        }
        auto trigger = saveDir() / "selftest-real.txt";
        if (s_active || !std::filesystem::exists(trigger, ec)) return true;
        std::string levelName, macro;
        {
            std::ifstream in(trigger);
            std::getline(in, levelName);
            std::getline(in, macro);
            std::getline(in, s_mode);
        }
        std::filesystem::remove(trigger, ec);
        GJGameLevel* level = nullptr;
        if (levelName.rfind("@file:", 0) == 0) {
            // A level's object string from a file in testlevels/ (downloaded for tests).
            std::ifstream in(saveDir() / "testlevels" / levelName.substr(6));
            std::string raw((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            if (!raw.empty()) {
                level = GJGameLevel::create();
                level->m_levelName = levelName.substr(6);
                level->m_levelString = ZipUtils::compressString(raw, false, 0, 0);
                level->m_levelType = GJLevelType::Editor;
            }
        } else if (levelName.rfind("@main", 0) == 0) {
            level = GameLevelManager::get()->getMainLevel(std::atoi(levelName.c_str() + 5), false);
        } else if (levelName == "@short") {
            // A short level: flat ground, the end a few seconds in.
            level = GJGameLevel::create();
            level->m_levelName = "CMM Short Test";
            level->m_levelString = ZipUtils::compressString("kA2,0,kA4,0;1,1,2,900,3,15;", false, 0, 0);
            level->m_levelType = GJLevelType::Editor;
        } else {
            level = findSaved(levelName);
        }
        if (!level) { log::error("REALTEST: no saved level called {}", levelName); return true; }
        level->retain();
        s_level = level;
        for (auto& h : cmm::all()) s_saved.push_back({h.id, h.enabled});
        s_macroName = macro;
        s_scripted = false;
        bool loaded = s_mode == "autorecord" ? true : cmm::replay::loadIntoBot(macro);
        if (s_mode == "playnofix") {
            auto& m = const_cast<std::vector<cmm::replay::Input>&>(cmm::replay::botMacro());
            for (auto& in : m) in.fix.ok = in.fix.ok2 = false;
            s_mode = "play";
        }
        setHack("bot.record", false);
        setHack("bot.play", true);
        setHack("cbf", false);
        if (s_mode == "batch7") {
            // Rainbow Icons, Auto Checkpoints, Stop Triggers on Death: no clicks, practice mode.
            setHack("bot.play", false);
            setHack("framecounter", false);
            setHack("noclip", false);
            setHack("rainbowicons", true);
            setHack("autocheckpoints", true);
            setHack("stoptriggersondeath", true);
        } else if (s_mode == "rerecord") {
            // Records again with the clicks of an existing macro, pressed at
            // their ticks with nothing else running (checks the recorder).
            s_script.clear();
            for (auto const& in : cmm::replay::botMacro()) if (in.button == 1) s_script.push_back({in.tick + cmm::cbf::progressPerTick(), in.down});
            s_scriptAt = 0;
            s_macroName = macro + "-rr";
            log::info("REALTEST rerecord: {} clicks, first at {}", s_script.size(), s_script.empty() ? 0u : s_script[0].first);
            setHack("bot.play", false);
            setHack("bot.record", true);
            setHack("framecounter", false);
            setHack("noclip", false);
            cmm::replay::clearBot();
            s_mode = "autorecord";
            s_scripted = true;
        } else if (s_mode == "autorecord") {
            // cbmm plays the level by itself (hidden-player lookahead) while the
            // Replay Bot records; the macro is saved under the given name.
            setHack("bot.play", false);
            setHack("bot.record", true);
            setHack("framecounter", false);
            setHack("noclip", false);
            cmm::replay::clearBot();
        } else if (s_mode == "play") {
            setHack("framecounter", false);
            setHack("noclip", false);
        } else if (s_mode == "shots") {
            // Screenshots while playing (noclip, no bot): for checking deco
            // (and Show Trajectory: "shotstraj").
            setHack("trajectory", macro == "traj");
            setHack("bot.play", false);
            setHack("framecounter", false);
            setHack("noclip", true);
        } else if (s_mode == "live") {
            setHack("framecounter", true);
            setHack("noclip", false);
            s_savedPreload = cmm::val<bool>("framecounter.preload", true);
            cmm::val<bool>("framecounter.preload", true) = false;
            cmm::fw::resetDebugStats();
            s_liveDied = false;
        } else if (s_mode == "preload") {
            setHack("framecounter", true);
            setHack("noclip", false);
            setHack("cbf", false);
        } else {
            setHack("framecounter", false);
            setHack("noclip", true);
            setHack("noendshake", false);
            setHack("endscreenstats", true);
            setHack("hidecompletevfx", false);  // GD's own end effects, to see its shake
        }
        s_active = true;
        s_frames = s_shakes = s_run = 0;
        s_loggedLoad = false;
        log::info("REALTEST start: level {} (id {}), macro {} ({}, {} clicks), mode {}", levelName, level->m_levelID.value(), macro,
            loaded ? "loaded" : "NOT loaded", cmm::replay::botInputs(), s_mode);
        Loader::get()->queueInMainThread([] { CCDirector::get()->replaceScene(PlayLayer::scene(s_level, false)); });
        return true;
    }
};
