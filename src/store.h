#pragma once
#include "paths.h"

#include <json.hpp>

#include <cstdint>
#include <map>
#include <string>

// A song's local overrides; an empty field means "not changed".
struct Edit {
    std::string title, artist, cover;
};

uint64_t fnv1a64File(const std::string &path);

// spotifyao's files: json state in the data folder, imported songs in the music folder.
class Store {
  public:
    explicit Store(Paths p);
    // Missing or corrupt files read as {}.
    nlohmann::json readJson(const std::string &name) const;
    // Written to name.tmp, then renamed over name.
    void writeJson(const std::string &name, const nlohmann::json &j);
    std::map<std::string, Edit> edits() const;
    void setEdit(const std::string &uri, const Edit &e);
    void resetEdit(const std::string &uri);
    // Copies src into the music folder and returns where it is. The same content
    // is reused; a different file with a taken name gets "name (2).ext".
    std::string importFile(const std::string &src);
    // Copies src into covers/ and returns "covers/<16 hex><ext>".
    std::string saveCover(const std::string &src);
    const Paths &paths() const { return paths_; }

  private:
    Paths paths_;
};
