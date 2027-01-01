// Runs every test; exit code 1 if any check failed.
#include "tests.h"

int g_checks = 0, g_failures = 0;

int main() {
    testSober();
    testSettings();
    testSky();
    testSkinPreview();
    testSkinLibrary();
    testTextureLibrary();
    testPacks();
    testLaunch();
    testTheme();
    testFlagSets();
    testFlagSettings();
    testAssets();
    testPreset();
    testBuildSlots();
    testSoundLibrary();
    testPlaceSounds();
    testPrivateGate();
    testCrypto();
    testAccounts();
    testRobloxSession();
    testFetchAuthed();
    testRobloxApi();
    std::printf("%d/%d checks passed\n", g_checks - g_failures, g_checks);
    return g_failures ? 1 : 0;
}
