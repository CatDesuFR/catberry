// Smart StartPos: sets every start position to what the player would really
// have there (gamemode, speed, size, gravity, mirror, dual).
//
// Two sources, best-available wins:
//   1. Portal scan (fallback): walk every state portal before the start's x.
//      Cheap, but can't tell which portal you actually pass in a dual/branch,
//      so it can be wrong on complex levels.
//   2. Learn-from-play (preferred): while you play, follow the portals you
//      REALLY pass through - filtered by your Y so a dual only picks up your
//      own lane - and record that real state at each start position you cross.
//      Correct for any start you've already played through this session.
#include <core/Hacks.hpp>
#include <core/Log.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <algorithm>
#include <cmath>

using namespace geode::prelude;

namespace {
    enum class Kind { Mode, Speed, Mini, Gravity, Mirror, Dual };

    struct Portal {
        float x;
        float y;
        Kind kind;
        int value;
        GameObject* obj;  // lives as long as the level
    };

    // A fly-type corridor (ship/ufo/wave/swing 300 tall, ball/spider 240) is
    // centred near its portal, so a start inside it sits within ~this of it.
    constexpr float kCorridorReach = 170.f;

    struct State {
        int mode = 0;
        int speed = 0;
        bool mini = false;
        bool flipped = false;
        bool mirror = false;
        bool dual = false;
    };

    // Lane-specific portals (per player) are matched to the player's Y; the
    // rest (speed, mirror, dual) are level-wide and apply from any lane.
    bool laneSpecific(Kind k) { return k == Kind::Mode || k == Kind::Mini || k == Kind::Gravity; }
    constexpr float kLaneY = 45.f;  // how close to a portal's Y counts as "passed through it"

    // Object ID -> what it sets.
    bool classify(int id, Kind& kind, int& value) {
        switch (id) {
            // gamemodes (LevelSettingsObject::m_startMode values)
            case 12: kind = Kind::Mode; value = 0; return true;    // cube
            case 13: kind = Kind::Mode; value = 1; return true;    // ship
            case 47: kind = Kind::Mode; value = 2; return true;    // ball
            case 111: kind = Kind::Mode; value = 3; return true;   // ufo
            case 660: kind = Kind::Mode; value = 4; return true;   // wave
            case 745: kind = Kind::Mode; value = 5; return true;   // robot
            case 1331: kind = Kind::Mode; value = 6; return true;  // spider
            case 1933: kind = Kind::Mode; value = 7; return true;  // swing
            // speed (Speed enum values)
            case 200: kind = Kind::Speed; value = static_cast<int>(Speed::Slow); return true;
            case 201: kind = Kind::Speed; value = static_cast<int>(Speed::Normal); return true;
            case 202: kind = Kind::Speed; value = static_cast<int>(Speed::Fast); return true;
            case 203: kind = Kind::Speed; value = static_cast<int>(Speed::Faster); return true;
            case 1334: kind = Kind::Speed; value = static_cast<int>(Speed::Fastest); return true;
            // size
            case 101: kind = Kind::Mini; value = 1; return true;
            case 99: kind = Kind::Mini; value = 0; return true;
            // gravity: normal, flipped, toggle
            case 10: kind = Kind::Gravity; value = 0; return true;
            case 11: kind = Kind::Gravity; value = 1; return true;
            case 2926: kind = Kind::Gravity; value = 2; return true;
            // mirror
            case 45: kind = Kind::Mirror; value = 1; return true;
            case 46: kind = Kind::Mirror; value = 0; return true;
            // dual
            case 286: kind = Kind::Dual; value = 1; return true;
            case 287: kind = Kind::Dual; value = 0; return true;
            default: return false;
        }
    }

    void applyPortal(State& s, Portal const& p) {
        switch (p.kind) {
            case Kind::Mode: s.mode = p.value; break;
            case Kind::Speed: s.speed = p.value; break;
            case Kind::Mini: s.mini = p.value; break;
            case Kind::Gravity: s.flipped = p.value == 2 ? !s.flipped : p.value == 1; break;
            case Kind::Mirror: s.mirror = p.value; break;
            case Kind::Dual: s.dual = p.value; break;
        }
    }

    State readSettings(LevelSettingsObject* ls) {
        State s;
        if (!ls) return s;
        s.mode = ls->m_startMode;
        s.speed = static_cast<int>(ls->m_startSpeed);
        s.mini = ls->m_startMini;
        s.flipped = ls->m_isFlipped;
        s.mirror = ls->m_mirrorMode;
        s.dual = ls->m_startDual;
        return s;
    }

    void writeSettings(LevelSettingsObject* ls, State const& s) {
        if (!ls) return;
        ls->m_startMode = s.mode;
        ls->m_startSpeed = static_cast<Speed>(s.speed);
        ls->m_startMini = s.mini;
        ls->m_isFlipped = s.flipped;
        ls->m_mirrorMode = s.mirror;
        ls->m_startDual = s.dual;
    }
}

class $modify(SmartStartPosLayer, PlayLayer) {
    struct Fields {
        std::vector<Portal> portals;
        std::vector<Ref<StartPosObject>> starts;
        // learn-from-play
        State live;             // the real state built up as you play
        float lastX = 0.f;      // player x last frame, to detect crossings
        bool tracking = false;  // live/lastX are valid (set on first play frame)
        // The gamemode portal the player really came through before each start.
        // GD centres the floor/ceiling (and fly camera) on the last portal; from
        // a start it uses the start itself instead, so we put the portal back.
        std::unordered_map<StartPosObject*, GameObject*> modePortal;
        GameObject* liveModePortal = nullptr;
    };

    void addObject(GameObject* object) {
        PlayLayer::addObject(object);
        if (!object) return;
        Kind kind;
        int value;
        if (object->m_objectID == 31) {
            m_fields->starts.push_back(static_cast<StartPosObject*>(object));
        } else if (classify(object->m_objectID, kind, value)) {
            m_fields->portals.push_back({object->getPositionX(), object->getPositionY(), kind, value, object});
        }
    }

    // Portal scan: a first guess for every start, from the level's own start
    // settings walked forward through the portals before each start's x.
    void applySmartStartPos() {
        auto f = m_fields.self();
        if (f->starts.empty() || !m_levelSettings) return;
        std::sort(f->portals.begin(), f->portals.end(), [](auto const& a, auto const& b) { return a.x < b.x; });

        for (auto& start : f->starts) {
            if (!start->m_startSettings) continue;
            State s = readSettings(m_levelSettings);
            float sx = start->getPositionX();
            float sy = start->getPositionY();
            GameObject* lastMode = nullptr;  // last mode portal at the start's height
            GameObject* anyMode = nullptr;   // last mode portal at all
            for (auto const& p : f->portals) {
                if (p.x >= sx) break;
                applyPortal(s, p);
                if (p.kind == Kind::Mode) {
                    anyMode = p.obj;
                    if (std::fabs(p.y - sy) <= kCorridorReach) lastMode = p.obj;
                }
            }
            writeSettings(start->m_startSettings, s);
            f->modePortal[start] = lastMode ? lastMode : anyMode;
        }
    }

    // Learn-from-play: follow the portals you actually pass (Y-filtered) and
    // stamp the real state onto each start position as you cross it.
    void trackRealState() {
        auto f = m_fields.self();
        if (!m_player1) return;
        float x = m_player1->getPositionX();
        float y = m_player1->getPositionY();

        if (!f->tracking) {
            // Seed from where this run actually began (the start we spawned on,
            // else the level start), so the state continues correctly.
            f->live = readSettings(m_startPosObject && m_startPosObject->m_startSettings
                                       ? m_startPosObject->m_startSettings
                                       : m_levelSettings);
            f->liveModePortal = nullptr;
            if (m_startPosObject) {
                auto it = f->modePortal.find(m_startPosObject);
                if (it != f->modePortal.end()) f->liveModePortal = it->second;
            }
            f->lastX = x;
            f->tracking = true;
            return;
        }
        if (x <= f->lastX) { f->lastX = x; return; }  // a rewind/no progress: don't cross anything

        // Apply every portal we moved past this frame that's on our lane.
        for (auto const& p : f->portals) {
            if (p.x <= f->lastX || p.x > x) continue;
            if (laneSpecific(p.kind) && std::fabs(p.y - y) > kLaneY) continue;
            applyPortal(f->live, p);
            if (p.kind == Kind::Mode) f->liveModePortal = p.obj;
        }
        // Record the real state onto any start position we just crossed.
        for (auto& start : f->starts) {
            float sx = start->getPositionX();
            if (sx <= f->lastX || sx > x) continue;
            if (start->m_startSettings) writeSettings(start->m_startSettings, f->live);
            if (f->liveModePortal) f->modePortal[start.data()] = f->liveModePortal;
        }
        f->lastX = x;
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        if (cmm::on("smartstartpos") && !m_isPaused && m_player1 && !m_player1->m_isDead) trackRealState();
    }

    // Spawned on a start: rebuild the floor/ceiling (and fly camera) around the
    // portal you really came through, the way GD does when you enter it.
    void fixCorridor() {
        auto start = m_startPosObject;
        if (!start || !m_player1) return;
        // Only on an actual start spawn (a practice checkpoint keeps its own).
        if (std::fabs(m_player1->getPositionX() - start->getPositionX()) > 5.f) return;
        auto it = m_fields->modePortal.find(start);
        if (it == m_fields->modePortal.end() || !it->second) return;
        auto portal = it->second;
        m_player1->m_lastPortalPos = portal->getPosition();
        m_player1->m_lastActivatedPortal = portal;
        m_gameState.m_lastActivatedPortal1 = portal;
        this->updateDualGround(m_player1, static_cast<int>(m_gameState.m_dualRelated), true, 0.f);
    }

    void resetLevel() {
        PlayLayer::resetLevel();
        m_fields->tracking = false;  // re-seed on the next play frame
        if (cmm::on("smartstartpos")) fixCorridor();
    }

    void setupHasCompleted() {
        if (cmm::on("smartstartpos")) applySmartStartPos();
        PlayLayer::setupHasCompleted();
    }
};
