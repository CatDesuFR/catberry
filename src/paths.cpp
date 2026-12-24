#include "paths.h"

Paths findPaths(const fs::path &home) {
    fs::path app = home / ".var/app/org.vinegarhq.Sober";
    fs::path sober = app / "data/sober";
    Paths p;
    p.soberConfig = app / "config/sober/config.json";
    p.overlay = sober / "asset_overlay";
    p.apk = sober / "packages/x86_64/com.roblox.client/base.apk";
    p.basicSettings = sober / "appData/GlobalBasicSettings_13.xml";
    p.data = home / ".local/share/catberry/chablis";
    return p;
}
