#include "tests.h"
#include "../src/place_sounds.h"

void testPlaceSounds() {
    TempDir tmp;
    CHECK(!tmp.path().empty());
    if (tmp.path().empty()) return;
    const auto paths = findPaths(tmp.path());
    const auto file = paths.data / "place-sounds.json";
    PlaceSounds empty;
    std::string error;
    CHECK(loadPlaceSounds(paths, empty, error) && empty.empty());
    CHECK(!fs::exists(paths.data));

    PlaceSoundProfile profile;
    CHECK(makePlaceSoundProfile({"Harbor \" ); error('injected') --", "00042", "0009007199254740993"},
                                profile, error));
    CHECK(profile.placeId == "42" && profile.assetId == "9007199254740993");
    for (const std::string badId : {"", "0", "-1", "+1", "1.0", " 1", "1e3", "1\n2", "1] = 'bad'"}) {
        PlaceSoundProfile draft;
        CHECK(!makePlaceSoundProfile({"Harbor", badId, "12"}, draft, error));
        CHECK(!makePlaceSoundProfile({"Harbor", "42", badId}, draft, error));
    }
    PlaceSoundProfile boundary;
    CHECK(makePlaceSoundProfile({"Mountain", "9007199254740991", "9223372036854775807"}, boundary, error));
    CHECK(!makePlaceSoundProfile({"Mountain", "9007199254740992", "12"}, boundary, error));
    CHECK(!makePlaceSoundProfile({"Mountain", "12", "9223372036854775808"}, boundary, error));
    CHECK(!makePlaceSoundProfile({"bad\nname", "42", "12"}, boundary, error));

    PlaceSoundProfile actions;
    CHECK(makePlaceSoundProfile({"Arena", "21", "42", "00064", "9223372036854775807", "0008", "0009"},
                                actions, error));
    CHECK(actions.shootAssetId == "64" && actions.reloadAssetId == "9223372036854775807" &&
          actions.equipAssetId == "8" && actions.killAssetId == "9");
    CHECK(!makePlaceSoundProfile({"Arena", "21", "42", "0"}, actions, error));
    CHECK(!makePlaceSoundProfile({"Arena", "21", "42", "", "1e2"}, actions, error));
    CHECK(!makePlaceSoundProfile({"Arena", "21", "42", "", "", "9223372036854775808"}, actions, error));
    for (const std::string badId : {"0", "1e2", "9223372036854775808"}) {
        CHECK(!makePlaceSoundProfile({"Arena", "21", "42", "", "", "", badId}, actions, error));
        CHECK(error.find("kill") != std::string::npos && actions.killAssetId == "9");
    }

    const PlaceSounds saved{profile, boundary};
    CHECK(savePlaceSounds(paths, empty, saved, error));
    const auto bytes = slurp(file);
    PlaceSounds loaded;
    CHECK(loadPlaceSounds(findPaths(tmp.path()), loaded, error) && loaded == saved);
    CHECK(!savePlaceSounds(paths, empty, {boundary}, error) && slurp(file) == bytes);
    CHECK(!savePlaceSounds(paths, saved, {profile, profile}, error) && slurp(file) == bytes);
    const auto temp = paths.data / "place-sounds.json.chablis-tmp";
    CHECK(fs::create_directory(temp));
    CHECK(!savePlaceSounds(paths, saved, {boundary}, error) && slurp(file) == bytes);
    CHECK(fs::remove(temp));
    CHECK(savePlaceSounds(paths, saved, {boundary}, error));
    CHECK(loadPlaceSounds(paths, loaded, error) && loaded == PlaceSounds{boundary});
    CHECK(writeFile(file, "bad JSON"));
    CHECK(!loadPlaceSounds(paths, loaded, error) && loaded == PlaceSounds{boundary});
    CHECK(!savePlaceSounds(paths, loaded, saved, error) && slurp(file) == "bad JSON");

    const PlaceSounds legacy{{"Arena", "21", "42"}};
    const PlaceSounds withActions{actions};
    CHECK(writeFile(file, R"([{"name":"Arena","placeId":"21","assetId":"42"}])"));
    CHECK(loadPlaceSounds(paths, loaded, error) && loaded == legacy);
    CHECK(savePlaceSounds(paths, loaded, legacy, error));
    CHECK(slurp(file).find("killAssetId") == std::string::npos);
    CHECK(savePlaceSounds(paths, loaded, withActions, error));
    CHECK(!savePlaceSounds(paths, loaded, saved, error));  // Only the stored action IDs may differ.
    CHECK(loadPlaceSounds(paths, loaded, error) && loaded == withActions);
    CHECK(writeFile(file, R"([{"name":"Arena","placeId":"21","assetId":"42","shootAssetId":64}])"));
    CHECK(!loadPlaceSounds(paths, loaded, error) && loaded == withActions);
    CHECK(writeFile(file, R"([{"name":"Arena","placeId":"21","assetId":"42","killAssetId":9}])"));
    CHECK(!loadPlaceSounds(paths, loaded, error) && loaded == withActions);
    CHECK(writeFile(file, R"([{"name":"Arena","placeId":"21","assetId":"42","shootAssetId":"64","reloadAssetId":"9223372036854775807","equipAssetId":"8"}])"));
    auto oldActions = actions;
    oldActions.killAssetId.clear();
    CHECK(loadPlaceSounds(paths, loaded, error) && loaded == PlaceSounds{oldActions});
    CHECK(!savePlaceSounds(paths, withActions, saved, error));  // Only the stored Kill ID differs.

    std::string script = "unchanged";
    CHECK(!makePlaceSoundModule({}, script, error) && script == "unchanged");
    CHECK(!makePlaceSoundModule({profile, profile}, script, error) && script == "unchanged");
    const PlaceSounds unsafe{{"Harbor", "42", "1\"; error('injected')"}};
    CHECK(!makePlaceSoundModule(unsafe, script, error) && script == "unchanged");
    CHECK(makePlaceSoundModule({profile, boundary, actions}, script, error));
    CHECK(script.find("[42] = {hit = \"rbxassetid://9007199254740993\"}") != std::string::npos);
    CHECK(script.find("[9007199254740991] = {hit = \"rbxassetid://9223372036854775807\"}") != std::string::npos);
    CHECK(script.find("shoot = \"rbxassetid://64\", reload = \"rbxassetid://9223372036854775807\", "
                      "equip = \"rbxassetid://8\", kill = \"rbxassetid://9\"") != std::string::npos);
    CHECK(script.find("kill = \"ChablisKill\"") != std::string::npos);
    CHECK(script.find("injected") == std::string::npos);
    CHECK(script.find("action = \"hit\"") != std::string::npos);
    CHECK(script.find("soundIds[game.PlaceId]") != std::string::npos);
}
