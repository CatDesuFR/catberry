#pragma once
// Differences between the GD versions the mod builds for: 2.2091 (Geode 6),
// 2.2081 (Geode 5) and 2.2074 (Geode 4, Android). GEODE_COMP_GD_VERSION is
// 22091, 22081 or 22074.
#include <Geode/Geode.hpp>

#if GEODE_COMP_GD_VERSION >= 22091
#define CMM_GD_2091 1
// PlayLayer::init(level, dontCreateObjects)
#define CMM_PL_INIT_PARAMS GJGameLevel* level, bool dontCreateObjects
#define CMM_PL_INIT_ARGS level, dontCreateObjects
#define CMM_SET_START_POS(layer, obj) (layer)->setActiveStartPosObject(obj)
#else
#define CMM_GD_2091 0
// PlayLayer::init(level, useReplay, dontCreateObjects)
#define CMM_PL_INIT_PARAMS GJGameLevel* level, bool useReplay, bool dontCreateObjects
#define CMM_PL_INIT_ARGS level, useReplay, dontCreateObjects
#define CMM_SET_START_POS(layer, obj) (layer)->setStartPosObject(obj)
#endif

// Geode 4 / GD 2.2074 (the Android build).
#define CMM_GEODE4 (GEODE_COMP_GD_VERSION == 22074)
// GD 2.2074 takes gd::vector (not std::vector) and one argument in processCommands.
#if CMM_GEODE4
#define CMM_GDVEC(T) gd::vector<T>
#define CMM_PROCESS_COMMANDS_PARAMS float dt
#define CMM_PROCESS_COMMANDS_ARGS dt
// CCKeyboardDispatcher::dispatchKeyboardMSG has no timestamp in Geode 4.
#define CMM_KEYMSG_PARAMS enumKeyCodes key, bool isKeyDown, bool isKeyRepeat
#define CMM_KEYMSG_ARGS key, isKeyDown, isKeyRepeat
#else
#define CMM_GDVEC(T) std::vector<T>
#define CMM_PROCESS_COMMANDS_PARAMS float dt, bool isHalfTick, bool isLastTick
#define CMM_PROCESS_COMMANDS_ARGS dt, isHalfTick, isLastTick
#define CMM_KEYMSG_PARAMS enumKeyCodes key, bool isKeyDown, bool isKeyRepeat, double timestamp
#define CMM_KEYMSG_ARGS key, isKeyDown, isKeyRepeat, timestamp
#endif
#ifdef GEODE_IS_ANDROID
#define CMM_ANDROID 1
#else
#define CMM_ANDROID 0
#endif
