#pragma once
#include "test.h"
#include "../src/fetch.h"
#include "../src/files.h"
#include "../src/paths.h"
#include <string>

void testSober();
void testSettings();
void testSky();
void testSkinPreview();
void testSkinLibrary();
void testTextureLibrary();
void testPacks();
void testLaunch();
void testTheme();
void testFlagSets();
void testFlagSettings();
void testAssets();
void testPreset();
void testBuildSlots();
void testSoundLibrary();
void testPlaceSounds();
void testPrivateGate();
void testCrypto();
void testAccounts();
void testRobloxSession();
void testFetchAuthed();
void testRobloxApi();

inline std::string slurp(const fs::path &p) { std::string s; readFile(p, s); return s; }
