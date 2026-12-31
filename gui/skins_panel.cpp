#include "skins_panel.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace skin {
namespace {
void wrap(const char *text) {
    ImGui::PushTextWrapPos(0);
    ImGui::TextUnformatted(text);
    ImGui::PopTextWrapPos();
}
} // namespace

void Panel::releaseTextures() {
    if (orbitTexture) platformFreeTexture(orbitTexture);
    if (flatTexture) platformFreeTexture(flatTexture);
    orbitTexture = flatTexture = 0;
    dirty = true;
}

void Panel::loadLibrary(const Paths &data, const fs::path &root, bool required) {
    paths = data;
    readPreviews(paths, saved, libraryError);
    readPreviewBundle(root, required, bundled, bundleError);
}

void Panel::select(size_t entry) {
    opened = {};
    pairedMesh = {};
    pairedImage = {};
    previewLoaded = false;
    previewError.clear();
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
    select(selected);
    importedMesh = std::move(mesh);
    meshFile = std::move(file);
    useImportedMesh = true;
    flat = false;
    camera = {};
    dirty = true;
}

void Panel::drawOrbit(const Mesh &mesh, const Image &image, float width, float height, float scale) {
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

void Panel::drawFlat(const Image &image, float width, float height) {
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

void Panel::openPreview(const Preview &entry) {
    select(selected);
    opened = entry;
    camera = {};
    flat = false;
    previewLoaded = loadPreview(opened, pairedMesh, pairedImage, previewError);
}

void Panel::drawPreviewList() {
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Preview");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1);
    const auto label = [](const Preview &entry) {
        return (entry.bundled ? "Local bundle / " : "Saved / ") + entry.name;
    };
    const auto current = opened.name.empty() ? "Quick preview" : label(opened);
    if (ImGui::BeginCombo("##preview-list", current.c_str())) {
        if (ImGui::Selectable("Quick preview", opened.name.empty())) select(selected);
        for (const auto *group : {&saved, &bundled}) {
            for (const auto &entry : *group) {
                if (ImGui::Selectable(label(entry).c_str(), entry.name == opened.name && entry.bundled == opened.bundled))
                    openPreview(entry);
            }
        }
        ImGui::EndCombo();
    }
    if (!libraryError.empty()) wrap(libraryError.c_str());
    if (!bundleError.empty()) wrap(bundleError.c_str());
}

void Panel::drawSavePreview() {
    ImGui::BeginDisabled(!useImportedMesh);
    if (ImGui::Button("Save named preview...")) {
        std::snprintf(previewName, sizeof previewName, "%s", meshFile.stem().c_str());
        neutral = selected == 0;
        saveError.clear();
        ImGui::OpenPopup("Save named preview");
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled) && !useImportedMesh)
        ImGui::SetTooltip("Open and select a local OBJ first.");
    if (!ImGui::BeginPopupModal("Save named preview", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    ImGui::InputText("Name", previewName, sizeof previewName);
    ImGui::BeginDisabled(selected == 0);
    ImGui::Checkbox("Use neutral material", &neutral);
    ImGui::EndDisabled();
    if (!neutral && selected) ImGui::Text("Texture: %s", entries[selected - 1].file.filename().c_str());
    if (ImGui::Button("Save preview")) {
        Preview entry{previewName, meshFile, neutral || !selected ? fs::path{} : entries[selected - 1].file};
        if (addPreview(paths, entry, saved, saveError)) {
            libraryError.clear();
            openPreview(entry);
            ImGui::CloseCurrentPopup();
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
    if (!saveError.empty()) wrap(saveError.c_str());
    ImGui::EndPopup();
}

void Panel::draw(float scale, bool picking, void (*pick)(bool), void (*copied)()) {
    drawPreviewList();
    if (!opened.name.empty()) {
        if (opened.texture.empty()) wrap("Neutral material");
        else if (ImGui::Button("Copy file path")) {
            ImGui::SetClipboardText(opened.texture.c_str());
            copied();
        }
        if (!opened.bundled) {
            if (!opened.texture.empty()) ImGui::SameLine();
            if (ImGui::Button("Remove saved preview")) {
                if (removePreview(paths, opened.name, saved, libraryError)) select(selected);
            }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Keeps the original OBJ and texture on disk.");
        }
        if (!previewError.empty()) {
            wrap(previewError.c_str());
            if (ImGui::Button("Retry loading")) {
                const auto entry = opened;
                openPreview(entry);
            }
        }
        if (!previewLoaded) return;
    } else {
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

        drawSavePreview();
    }

    if (ImGui::RadioButton("3D preview", !flat)) flat = false;
    ImGui::SameLine();
    if (ImGui::RadioButton("Flat image", flat)) flat = true;
    const float width = std::max(1.f, ImGui::GetContentRegionAvail().x);
    const float room = ImGui::GetMainViewport()->Size.y - 490 * scale;
    const float height = std::clamp(std::min(width * .48f, room), 160 * scale, 350 * scale);
    const Image &image = previewLoaded ? pairedImage : selected ? entries[selected - 1].image : sample;
    const Mesh &mesh = previewLoaded ? pairedMesh : useImportedMesh ? importedMesh : builtin;
    if (flat) drawFlat(image, width, height);
    else drawOrbit(mesh, image, width, height, scale);
}
} // namespace skin
