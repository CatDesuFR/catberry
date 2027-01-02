#include "engine.h"

#include "engine_file.h"
#include "json.hpp"
#include "sha256.h"
#include "version.h"
#include "zip.h"

using nlohmann::json;

static const char kTag[] = "https://github.com/CatDesuFR/catberry/releases/download/olive-v";

Remote engineFile() { return {kTag + std::string(kVersion) + "/catberry-olive-engine.zip", kEngineSha256, kEngineSize}; }

std::string engineVersion(const Paths &p) {
    std::error_code ec;
    if (fs::exists(p.engine / ".olive-installing", ec)) return "damaged";
    if (!p.installed()) return "";
    const json j = json::parse(readOrEmpty(p.engine / "engine.json", 4 << 20), nullptr, false);
    if (!j.is_object() || !j.contains("version") || !j["version"].is_string()) return "other";
    return j["version"];
}
bool engineReady(const Paths &p) { return engineVersion(p) == kVersion; }

static bool safeInside(const std::string &name) {
    if (name.empty() || name.size() > 300 || name.find_first_of("\\:*?\"<>|") != std::string::npos) return false;
    for (auto &part : split(name, '/')) if (part.empty() || part == "." || part == ".." || part.back() == '.' || part.back() == ' ') return false;
    return true;
}

void installEngineFrom(const Paths &p, const fs::path &file, const Report &report) {
    std::error_code ec;
    Zip zip(file);
    std::string text_;
    if (!zip.ok() || !zip.read("engine.json", text_, 4 << 20)) throw Fail("That is not the engine of Olive.");
    const json info = json::parse(text_, nullptr, false);
    if (!info.is_object() || info.value("format", 0) != 1 || !info.contains("files")) throw Fail("That engine is for another version of Olive.");
    uint64_t all = 0, done = 0;
    for (auto &[name, f] : info["files"].items()) {
        if (!safeInside(name)) throw Fail("The engine holds a file with an unsafe name.");
        all += f.at("size").get<uint64_t>();
    }
    fs::create_directories(p.engine, ec);
    if (ec) throw Fail("Could not make the folder " + text(p.engine) + ": " + ec.message() + ".");
    if (freeSpace(p.engine) < all + (100u << 20)) throw Fail("There is not enough free space in " + text(p.engine) + ": " + sizeText(all) + " are needed.");
    // Everything is unpacked and checked before the first file in use is touched.
    const fs::path staged = p.engine / ".olive-new";
    fs::remove_all(staged, ec);
    struct Clean {
        fs::path dir;
        ~Clean() { std::error_code e; fs::remove_all(dir, e); }
    } clean{staged};
    for (auto &[name, f] : info["files"].items()) {
        if (report.stopped()) throw Fail("Stopped.");
        std::string data;
        if (!zip.read(name, data) || sha256Hex(data) != f.at("sha256").get<std::string>()) throw Fail("The engine's file is damaged at " + name + ". Try again.");
        writeWhole(staged / path8(name), data);
        report.progress(done += data.size(), all);
    }
    report.say("Putting the engine in its place");
    const json before = json::parse(readOrEmpty(p.engine / "engine.json", 4 << 20), nullptr, false);
    writeWhole(p.engine / ".olive-installing", std::string(kVersion) + "\n");
    for (auto &[name, f] : info["files"].items()) {
        (void)f;
        const fs::path to = p.engine / path8(name);
        fs::create_directories(to.parent_path(), ec);
        try {
            replaceFile(staged / path8(name), to);
        } catch (const Fail &e) {
            throw Fail(std::string(e.what()) + " Is the game still running? Close it and choose Install again.");
        }
#ifndef _WIN32
        if (endsWith(name, ".sh") || endsWith(name, ".py")) fs::permissions(to, fs::perms(0755), ec);
#endif
    }
    // What only the version before had. The shaders are one set: another version's would be used.
    if (before.is_object() && before.contains("files") && before["files"].is_object())
        for (auto &[name, f] : before["files"].items()) {
            (void)f;
            if (safeInside(name) && !info["files"].contains(name)) fs::remove(p.engine / path8(name), ec);
        }
    for (auto &name : filesIn(p.engine / "bin" / "shader-replace"))
        if (!info["files"].contains("bin/shader-replace/" + name)) fs::remove(p.engine / "bin" / "shader-replace" / path8(name), ec);
    writeWhole(p.engine / "engine.json", text_);
    fs::remove(p.engine / ".olive-installing", ec);
}

void installEngine(const Paths &p, const Report &report) {
    const fs::path file = p.downloads() / "catberry-olive-engine.zip";
    report.say("Downloading the engine");
    download(engineFile(), file, report);
    report.say("Installing the engine");
    installEngineFrom(p, file, report);
    std::error_code ec;
    fs::remove(file, ec);
}

std::vector<std::string> checkEngine(const Paths &p, const Report &report) {
    std::vector<std::string> wrong;
    const json info = json::parse(readOrEmpty(p.engine / "engine.json", 4 << 20), nullptr, false);
    if (!info.is_object() || !info.contains("files") || !info["files"].is_object()) return {"engine.json"};
    uint64_t n = 0;
    for (auto &[name, f] : info["files"].items()) {
        if (report.stopped()) throw Fail("Stopped.");
        if (!safeInside(name) || sha256File(p.engine / path8(name)) != f.value("sha256", "")) wrong.push_back(name);
        report.progress(++n, info["files"].size());
    }
    return wrong;
}

std::vector<std::string> checkMakerFiles(const Paths &p, const Report &report) {
    std::vector<std::string> wrong;
    for (auto &m : makerFiles()) {
        if (std::string(m.id) == "d3d12" || !has(p, m)) continue;  // that one comes out of a package
        for (auto &[from, to] : m.files) {
            report.say("Checking " + std::string(m.maker) + "'s files");
            const std::string sum = sha256File(p.engine / path8(to), report.stopped);
            if (report.stopped()) throw Fail("Stopped.");
            if (sum != from.sha256) wrong.push_back(to);
        }
    }
    std::error_code ec;
    for (auto &f : wrong) fs::remove(p.engine / path8(f), ec);
    return wrong;
}

const std::vector<MakerFiles> &makerFiles() {
    static const std::string dlss = "https://github.com/NVIDIA/DLSS/raw/v310.9.16/lib/Windows_x86_64/rel/";
    static const std::string fsr = "https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/raw/v2.4.0/Kits/FidelityFX/signedbin/";
    static const std::vector<MakerFiles> all = {
        {"dlss", "NVIDIA", "DLSS: upscaling, ray reconstruction and frame generation", "NVIDIA.txt",
         {{{dlss + "nvngx_dlss.dll", "d00b5b0ab29c3ca101b70c3a5ecb3a01b7ef33766a3383a28a18623083e6123e", 58956912}, "bin/dlss/nvngx_dlss.dll"},
          {{dlss + "nvngx_dlssd.dll", "b49435ae346f227feafe7bbe937d88277ea0ee7323975ec06488f377fdb46cee", 48343664}, "bin/dlss/nvngx_dlssd.dll"},
          {{dlss + "nvngx_dlssg.dll", "8d59d49b36410dd6b62fef2503a5871d347415bd85d943fa0848563a95dd50c7", 7506544}, "bin/dlss/nvngx_dlssg.dll"}}},
        {"fsr", "AMD", "FSR: upscaling and frame generation", "AMD.txt",
         {{{fsr + "amd_fidelityfx_loader_dx12.dll", "e2191d3c0828be45eb8affd4e3ec0378f2293adc345b772a7170edcf3b021ecb", 39184}, "bin/fsr/amd_fidelityfx_loader_dx12.dll"},
          {{fsr + "amd_fidelityfx_upscaler_dx12.dll", "aad4fccccb29084a655f9a4f9f613bd22c8c03fb4a0f8840148cc6543b4ccace", 57664272}, "bin/fsr/amd_fidelityfx_upscaler_dx12.dll"},
          {{fsr + "amd_fidelityfx_framegeneration_dx12.dll", "e6843252f58b0341a0d80f6a20bc0d840643ee95bc48c22cac08745344577bb6", 29679376}, "bin/fsr/amd_fidelityfx_framegeneration_dx12.dll"}}},
        {"xess", "Intel", "XeSS: upscaling", "Intel.txt",
         {{{"https://github.com/intel/xess/raw/v3.0.2/bin/libxess.dll", "251659dd84a3e84de67c886a4186e01f3eca49b00641906fe38bb6b807e5d5b7", 77795704}, "bin/xess/libxess.dll"}}},
        {"d3d12", "Microsoft", "DirectX 12 Agility SDK", "Microsoft.txt",
         {{{"https://api.nuget.org/v3-flatcontainer/microsoft.direct3d.d3d12/1.620.2/microsoft.direct3d.d3d12.1.620.2.nupkg",
            "70489669c2bbeaf318b62d72b0ac3e753d521387bfc848c9763791c4e920bfcc", 35006223}, "bin/D3D12/D3D12Core.dll"}}},
    };
    return all;
}

bool has(const Paths &p, const MakerFiles &m) {
    std::error_code ec;
    for (auto &[from, to] : m.files) {
        const uint64_t n = fs::file_size(p.engine / path8(to), ec);
        if (ec || (std::string(m.id) != "d3d12" && n != from.size)) return false;
    }
    return true;
}
uint64_t size(const MakerFiles &m) {
    uint64_t n = 0;
    for (auto &f : m.files) n += f.first.size;
    return n;
}
bool wanted(const MakerFiles &m, const Card &card) {
    const std::string id = m.id;
#ifdef _WIN32
    if (id == "d3d12") return true;
#endif
    return (id == "dlss" && card.maker == Maker::Nvidia) || (id == "fsr" && card.maker == Maker::Amd) || (id == "xess" && card.maker == Maker::Intel);
}

void install(const Paths &p, const MakerFiles &m, const Report &report) {
    std::error_code ec;
    const uint64_t all = size(m);
    uint64_t before = 0;
    Report one = report;
    one.progress = [&](uint64_t n, uint64_t) { report.progress(before + n, all); };
    const fs::path licence = p.engine / path8(m.files[0].second).parent_path();
    writeWhole(licence / ("LICENSE-" + std::string(m.maker) + ".txt"), licenceText(m.licence));
    for (auto &[from, to] : m.files) {
        const fs::path at = p.engine / path8(to);
        report.say("Downloading " + std::string(m.maker) + "'s " + from.url.substr(from.url.rfind('/') + 1));
        if (std::string(m.id) != "d3d12") download(from, at, one);
        else {
            const fs::path pack = p.downloads() / "d3d12.nupkg";
            download(from, pack, one);
            Zip zip(pack);
            for (auto &[name, sum] : {std::pair<std::string, std::string>{"D3D12Core.dll", "70a6d47d335b4a15180544c01a35b84474522a369dc582d85fe057313a3aeaa0"},
                                      {"d3d12SDKLayers.dll", "3140822f550003d322b0a0681e0c40af7364c561296a1d7eeb96b3258c9cd32d"}}) {
                std::string data;
                if (!zip.read("build/native/bin/x64/" + name, data) || sha256Hex(data) != sum) throw Fail("Microsoft's package does not hold the right " + name + ".");
                writeWhole(at.parent_path() / path8(name), data);
            }
            fs::remove(pack, ec);
        }
        before += from.size;
    }
}
void remove(const Paths &p, const MakerFiles &m) {
    std::error_code ec;
    for (auto &f : m.files) fs::remove(p.engine / path8(f.second), ec);
    if (std::string(m.id) == "d3d12") fs::remove(p.engine / "bin" / "D3D12" / "d3d12SDKLayers.dll", ec);
}

std::string licenceText(const std::string &name) { return readOrEmpty(asset("licences/" + name), 1 << 20); }
