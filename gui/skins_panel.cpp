#include "skins_panel.h"

#include <algorithm>
#include <cmath>

namespace skin {
namespace {
constexpr int maxTextureSide = 1536;

void wrap(const char *text) {
    ImGui::PushTextWrapPos(0);
    ImGui::TextUnformatted(text);
    ImGui::PopTextWrapPos();
}
} // namespace

bool readTexture(const fs::path &file, Image &image, std::string &error) {
    std::string bytes;
    if (!readFile(file, bytes, 60u << 20) ||
        (bytes.compare(0, 8, "\x89PNG\r\n\x1a\n") != 0 && bytes.compare(0, 3, "\xff\xd8\xff") != 0) ||
        !loadImage(bytes, image, 4096)) {
        error = "Choose a readable PNG or JPEG up to 60 MiB and 4096 pixels per side.";
        return false;
    }
    const double scale = double(maxTextureSide) / std::max(image.w, image.h);
    if (scale < 1)
        image = resize(image, std::max(1, int(std::round(image.w * scale))),
                      std::max(1, int(std::round(image.h * scale))));
    return true;
}

bool readMesh(const fs::path &file, Mesh &mesh, std::string &error) {
    std::string bytes;
    if (!readFile(file, bytes, maxObjBytes)) {
        error = "Choose a readable UV-mapped OBJ up to 8 MiB.";
        return false;
    }
    return parseObj(bytes, mesh, error);
}

void Panel::releaseTextures() {
    if (orbitTexture) platformFreeTexture(orbitTexture);
    if (flatTexture) platformFreeTexture(flatTexture);
    orbitTexture = flatTexture = 0;
    dirty = true;
}

void Panel::select(size_t entry) {
    selected = entry;
    dirty = true;
    if (flatTexture) platformFreeTexture(flatTexture);
    flatTexture = 0;
}

void Panel::add(fs::path file, Image image) {
    const auto found = std::find_if(entries.begin(), entries.end(), [&](const Entry &entry) {
        return entry.file == file;
    });
    if (found != entries.end()) {
        found->image = std::move(image);
        select(size_t(found - entries.begin()) + 1);
    } else if (!full()) {
        entries.push_back({std::move(file), std::move(image)});
        select(entries.size());
    }
}

void Panel::setMesh(fs::path file, Mesh mesh) {
    importedMesh = std::move(mesh);
    meshFile = std::move(file);
    useImportedMesh = true;
    flat = false;
    camera = {};
    dirty = true;
}

void Panel::drawOrbit(float width, float height, float scale) {
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##orbit", {width, height});
    ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY);
    const auto &io = ImGui::GetIO();
    if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 0) &&
        (io.MouseDelta.x != 0 || io.MouseDelta.y != 0)) {
        camera.yaw = std::remainder(camera.yaw + io.MouseDelta.x * .012f / scale, 6.2831853f);
        camera.pitch = std::remainder(camera.pitch + io.MouseDelta.y * .012f / scale, 6.2831853f);
        dirty = true;
    }
    const auto zoom = [&](float steps) {
        const float distance = std::clamp(camera.distance * std::pow(.84f, steps), 1.38f, 6.5f);
        dirty |= distance != camera.distance;
        camera.distance = distance;
    };
    if (ImGui::IsItemHovered() && io.MouseWheel != 0) zoom(io.MouseWheel);

    ImGui::TextUnformatted("Drag to orbit. Scroll to zoom.");
    if (ImGui::Button("Zoom in")) zoom(1);
    ImGui::SameLine();
    if (ImGui::Button("Zoom out")) zoom(-1);
    ImGui::SameLine();
    if (ImGui::Button("Reset view")) {
        camera = {};
        dirty = true;
    }
    ImGui::SameLine();
    dirty |= ImGui::Checkbox("Lighting", &shaded);

    const float ratio = std::min(1.f, maxRenderSide / std::max(width, height));
    const int w = std::max(1, int(width * ratio)), h = std::max(1, int(height * ratio));
    if (dirty || w != renderW || h != renderH) {
        const Mesh &mesh = useImportedMesh ? importedMesh : builtin;
        const Image &image = selected ? entries[selected - 1].image : sample;
        dirty = false;
        renderW = w;
        renderH = h;
        if (orbitTexture) platformFreeTexture(orbitTexture);
        orbitTexture = 0;
        // A heavily overlapping mesh may need fewer pixels at close zoom.
        for (int divisor : {1, 2, 4}) {
            const int rw = std::max(1, w / divisor), rh = std::max(1, h / divisor);
            if (render(mesh, image, camera, shaded, rw, rh, pixels)) {
                orbitTexture = platformTexture(pixels.data(), rw, rh);
                break;
            }
        }
    }

    auto *draw = ImGui::GetWindowDrawList();
    const ImVec2 end{origin.x + width, origin.y + height};
    if (orbitTexture) draw->AddImage(orbitTexture, origin, end);
    else {
        draw->AddRectFilled(origin, end, IM_COL32(23, 27, 35, 255));
        const ImVec2 caption{origin.x + 12 * scale, origin.y + 12 * scale};
        draw->AddText(nullptr, 0, caption, ImGui::GetColorU32(ImGuiCol_Text),
                      "This view could not be rendered. Zoom out or try a simpler mesh.", nullptr, width - 24 * scale);
    }
}

void Panel::drawFlat(float width, float height) {
    const Image &image = selected ? entries[selected - 1].image : sample;
    if (!flatTexture) {
        std::vector<uint8_t> rgba;
        rgba.reserve(size_t(image.w) * image.h * 4);
        for (size_t i = 0; i < image.rgb.size(); i += 3)
            rgba.insert(rgba.end(), {image.rgb[i], image.rgb[i + 1], image.rgb[i + 2], 255});
        flatTexture = platformTexture(rgba.data(), image.w, image.h);
    }
    if (flatTexture) {
        const float fit = std::min(width / image.w, height / image.h);
        ImGui::Image(flatTexture, {image.w * fit, image.h * fit});
    }
}

void Panel::draw(float scale, bool picking, void (*pick)(bool), void (*copied)()) {
    ImGui::BeginDisabled(picking || full());
    if (ImGui::Button("Import skin image...")) pick(false);
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(picking);
    if (ImGui::Button("Open UV-mapped OBJ...")) pick(true);
    ImGui::EndDisabled();
    if (picking) wrap("Waiting for the file picker or loading your selection.");
    if (full()) wrap("12 imported skins. Remove one to add another.");

    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Skin");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1);
    const auto label = [&](size_t i) {
        if (i == 0) return std::string("Sample / Circuit enamel");
        return std::to_string(i) + " / " + entries[i - 1].file.filename().string();
    };
    if (ImGui::BeginCombo("##skin-list", label(selected).c_str())) {
        for (size_t i = 0; i <= entries.size(); ++i) {
            ImGui::PushID(int(i));
            if (ImGui::Selectable(label(i).c_str(), i == selected)) select(i);
            if (i && ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", entries[i - 1].file.c_str());
            if (i == selected) ImGui::SetItemDefaultFocus();
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    if (selected) {
        if (ImGui::Button("Copy file path")) {
            ImGui::SetClipboardText(entries[selected - 1].file.c_str());
            copied();
        }
        ImGui::SameLine();
        if (ImGui::Button("Remove from list")) {
            entries.erase(entries.begin() + (selected - 1));
            select(std::min(selected, entries.size()));
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Keeps the original image on disk.");
    }

    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Mesh");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1);
    const std::string ownMesh = meshFile.empty() ? "" : "Local / " + meshFile.filename().string();
    const char *generic = "Generic / Arc caster";
    if (ImGui::BeginCombo("##mesh-list", useImportedMesh ? ownMesh.c_str() : generic)) {
        if (ImGui::Selectable(generic, !useImportedMesh)) {
            useImportedMesh = false;
            camera = {};
            dirty = true;
        }
        if (!ownMesh.empty() && ImGui::Selectable(ownMesh.c_str(), useImportedMesh)) {
            useImportedMesh = true;
            camera = {};
            dirty = true;
        }
        ImGui::EndCombo();
    }

    if (ImGui::RadioButton("3D preview", !flat)) flat = false;
    ImGui::SameLine();
    if (ImGui::RadioButton("Flat image", flat)) flat = true;
    const float width = std::max(1.f, ImGui::GetContentRegionAvail().x);
    const float room = ImGui::GetMainViewport()->Size.y - 490 * scale;
    const float height = std::clamp(std::min(width * .48f, room), 160 * scale, 350 * scale);
    if (flat) drawFlat(width, height);
    else drawOrbit(width, height, scale);
    wrap("Imported skins and the local mesh stay in this session. Removing a skin keeps its original file.");
}
} // namespace skin
