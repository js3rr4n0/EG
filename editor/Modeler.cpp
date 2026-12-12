// Modeler: build simple 3D models inside the editor. Join shapes (boxes, spheres, cylinders, cones, rings, ramps,
// capsules), round their edges, extrude a drawn outline or spin it into a vase, then sculpt with brushes (pull, push,
// smooth, flatten) and paint colours on it. Saved as models/made/<name>.model.json, usable like any model.
// This is a blockout / low-poly modeler, not Blender: no edit mode with single vertices, no booleans, no UV editing.
#include "Editor.h"
#include "Icons.h"
#include "Lang.h"

#include <ember/ModelBuilder.h>

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <filesystem>

namespace fs = std::filesystem;

namespace editor {
namespace {

const char* kShapeLabels[] = {"Box", "Sphere", "Cylinder", "Cone", "Ring", "Ramp", "Capsule", "Extruded outline", "Spun outline"};
const char* kShapeIcons[] = {ICON_CUBE, ICON_CIRCLE, ICON_DATABASE, ICON_MOUNTAIN, ICON_CIRCLE_DOT, ICON_MOUND, ICON_BATTERY_FULL, ICON_SHAPES, ICON_FLASK};
const char* kToolTips[] = {"Select and move parts (drag them). Right drag turns the view, wheel zooms.",
                           "Pull the surface out", "Push the surface in", "Smooth bumps away", "Flatten the surface",
                           "Paint a colour on the model"};

struct ModelerState {
    ModelDesc desc;
    BuiltModel built;
    int sel = 0;
    bool dirty = true;
    std::vector<ModelDesc> undo;
    char name[64] = "my_model";
    std::string status;
    // preview
    std::unique_ptr<Scene> scene;
    Framebuffer* fb = nullptr;      // freed with the GL context at exit
    float yaw = 35.0f, pitch = -22.0f, dist = 4.0f;
    glm::vec3 target{0.0f, 0.5f, 0.0f};
    glm::mat4 view{1.0f}, proj{1.0f};
    glm::vec3 camPos{0.0f};
    // tools
    int tool = 0;                   // 0 select, 1 pull, 2 push, 3 smooth, 4 flatten, 5 paint
    float radius = 0.25f, strength = 0.4f;
    glm::vec3 paintColor{0.85f, 0.2f, 0.15f};
    bool stroking = false, movingPart = false;
    glm::vec3 lastDab{1e9f};
    float dabTimer = 0.0f;
    int dragPoint = -1;
} M;

ModelPart NewPart(ModelShape s) {
    ModelPart p;
    p.shape = s;
    p.name = T(kShapeLabels[(int)s]);
    p.position = {0.0f, 0.5f, 0.0f};
    p.color = {0.75f, 0.75f, 0.78f};
    if (s == ModelShape::Box) p.bevel = 0.1f;
    if (s == ModelShape::Torus) { p.scale = {1.0f, 0.5f, 1.0f}; p.position.y = 0.25f; }
    if (s == ModelShape::Cone) p.taper = 0.0f;
    if (s == ModelShape::Capsule) p.scale = {0.5f, 1.2f, 0.5f}, p.position.y = 0.6f;
    if (s == ModelShape::Extrude) {
        p.outline = {{0.0f, 0.5f}, {0.12f, 0.15f}, {0.48f, 0.15f}, {0.2f, -0.08f}, {0.3f, -0.45f}, {0.0f, -0.22f}, {-0.3f, -0.45f},
                     {-0.2f, -0.08f}, {-0.48f, 0.15f}, {-0.12f, 0.15f}};
        p.scale = {1.0f, 1.0f, 0.25f};
        p.roundness = 0;
    }
    if (s == ModelShape::Lathe) {
        p.outline = {{0.0f, -0.5f}, {0.3f, -0.5f}, {0.45f, -0.2f}, {0.35f, 0.2f}, {0.18f, 0.35f}, {0.22f, 0.5f}};
        p.roundness = 2;
        p.color = {0.3f, 0.5f, 0.8f};
    }
    return p;
}

void Push() {
    M.undo.push_back(M.desc);
    if (M.undo.size() > 60) M.undo.erase(M.undo.begin());
}

void Starter(int which) {
    Push();
    ModelDesc d;
    auto part = [&](ModelShape s, glm::vec3 pos, glm::vec3 scale, glm::vec3 color, const char* name) -> ModelPart& {
        ModelPart p = NewPart(s);
        p.position = pos;
        p.scale = scale;
        p.color = color;
        p.name = name;
        d.parts.push_back(p);
        return d.parts.back();
    };
    switch (which) {
    case 0: {   // table
        auto& top = part(ModelShape::Box, {0, 0.75f, 0}, {1.4f, 0.08f, 0.8f}, {0.55f, 0.36f, 0.22f}, T("Top"));
        top.bevel = 0.3f;
        for (int i = 0; i < 4; ++i)
            part(ModelShape::Cylinder, {i % 2 ? 0.6f : -0.6f, 0.36f, i / 2 ? 0.32f : -0.32f}, {0.07f, 0.72f, 0.07f}, {0.45f, 0.3f, 0.18f}, T("Leg"));
        break;
    }
    case 1: {   // mushroom
        auto& stem = part(ModelShape::Lathe, {0, 0.35f, 0}, {0.35f, 0.7f, 0.35f}, {0.92f, 0.88f, 0.8f}, T("Stem"));
        stem.outline = {{0.0f, -0.5f}, {0.42f, -0.5f}, {0.32f, -0.1f}, {0.3f, 0.5f}, {0.0f, 0.5f}};
        auto& cap = part(ModelShape::Sphere, {0, 0.72f, 0}, {0.9f, 0.55f, 0.9f}, {0.8f, 0.12f, 0.1f}, T("Cap"));
        cap.roughness = 0.4f;
        d.paint = {{{0.18f, 0.95f, 0.1f}, 0.09f, {1, 1, 1}}, {{-0.2f, 0.88f, 0.22f}, 0.08f, {1, 1, 1}}, {{0.05f, 0.98f, -0.25f}, 0.07f, {1, 1, 1}},
                   {{-0.3f, 0.85f, -0.12f}, 0.06f, {1, 1, 1}}, {{0.3f, 0.82f, 0.25f}, 0.06f, {1, 1, 1}}};
        break;
    }
    case 2: {   // snowman
        part(ModelShape::Sphere, {0, 0.42f, 0}, glm::vec3(0.85f), {0.95f, 0.97f, 1.0f}, T("Body"));
        part(ModelShape::Sphere, {0, 1.05f, 0}, glm::vec3(0.6f), {0.95f, 0.97f, 1.0f}, T("Chest"));
        part(ModelShape::Sphere, {0, 1.5f, 0}, glm::vec3(0.42f), {0.95f, 0.97f, 1.0f}, T("Head"));
        auto& nose = part(ModelShape::Cone, {0, 1.5f, -0.3f}, {0.08f, 0.25f, 0.08f}, {1.0f, 0.5f, 0.1f}, T("Nose"));
        nose.rotation = {-90, 0, 0};
        part(ModelShape::Sphere, {0.08f, 1.58f, -0.18f}, glm::vec3(0.05f), {0.05f, 0.05f, 0.05f}, T("Eye"));
        part(ModelShape::Sphere, {-0.08f, 1.58f, -0.18f}, glm::vec3(0.05f), {0.05f, 0.05f, 0.05f}, T("Eye"));
        auto& hat = part(ModelShape::Cylinder, {0, 1.78f, 0}, {0.3f, 0.3f, 0.3f}, {0.1f, 0.1f, 0.12f}, T("Hat"));
        hat.sides = 20;
        part(ModelShape::Cylinder, {0, 1.64f, 0}, {0.5f, 0.03f, 0.5f}, {0.1f, 0.1f, 0.12f}, T("Brim"));
        d.detail = 2;
        break;
    }
    case 3: {   // lamp
        auto& base = part(ModelShape::Lathe, {0, 0.05f, 0}, {0.5f, 0.1f, 0.5f}, {0.2f, 0.2f, 0.22f}, T("Base"));
        base.metallic = 0.8f;
        base.roughness = 0.3f;
        part(ModelShape::Cylinder, {0, 0.6f, 0}, {0.04f, 1.1f, 0.04f}, {0.25f, 0.25f, 0.27f}, T("Pole")).metallic = 0.8f;
        auto& shade = part(ModelShape::Cone, {0, 1.2f, 0}, {0.6f, 0.4f, 0.6f}, {1.0f, 0.92f, 0.75f}, T("Shade"));
        shade.taper = 0.5f;
        shade.emissive = {1.2f, 0.9f, 0.5f};
        break;
    }
    }
    M.desc = d;
    M.sel = 0;
    M.dirty = true;
    std::string files = "table mushroom snowman lamp", word;   // file name of each starter
    for (int i = 0, at = 0; i <= which; ++i) { size_t sp = files.find(' ', at); word = files.substr(at, sp - at); at = (int)sp + 1; }
    std::snprintf(M.name, sizeof(M.name), "my_%s", word.c_str());
}

bool RayTriangle(const glm::vec3& o, const glm::vec3& d, const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, float& t) {
    glm::vec3 e1 = b - a, e2 = c - a, p = glm::cross(d, e2);
    float det = glm::dot(e1, p);
    if (std::abs(det) < 1e-9f) return false;
    float inv = 1.0f / det;
    glm::vec3 s = o - a;
    float u = glm::dot(s, p) * inv;
    if (u < 0.0f || u > 1.0f) return false;
    glm::vec3 q = glm::cross(s, e1);
    float v = glm::dot(d, q) * inv;
    if (v < 0.0f || u + v > 1.0f) return false;
    t = glm::dot(e2, q) * inv;
    return t > 1e-4f;
}

// nearest triangle under a ray: returns the part index (-1 none) and the hit point
int PickModel(const glm::vec3& o, const glm::vec3& d, glm::vec3& hit) {
    const auto& m = M.built.merged;
    float best = 1e9f;
    int part = -1;
    for (size_t k = 0; k + 2 < m.indices.size(); k += 3) {
        float t;
        if (RayTriangle(o, d, m.vertices[m.indices[k]].position, m.vertices[m.indices[k + 1]].position, m.vertices[m.indices[k + 2]].position, t) &&
            t < best) {
            best = t;
            part = M.built.triPart[k / 3];
        }
    }
    if (part >= 0) hit = o + d * best;
    return part;
}

glm::vec3 ShapeHalfExtents(const ModelPart& p) { return glm::abs(p.scale) * 0.5f; }

// the outline editor: drag points, click to add one on the nearest edge, right click removes
bool OutlineEditor(ModelPart& p) {
    bool lathe = p.shape == ModelShape::Lathe;
    float size = std::min(ImGui::GetContentRegionAvail().x, 230.0f);
    ImVec2 p0 = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##outline", {size, size}, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p0, {p0.x + size, p0.y + size}, IM_COL32(25, 27, 32, 255), 4.0f);
    for (int i = 1; i < 8; ++i) {
        float t = size * i / 8.0f;
        dl->AddLine({p0.x + t, p0.y}, {p0.x + t, p0.y + size}, IM_COL32(255, 255, 255, i == 4 ? 50 : 18));
        dl->AddLine({p0.x, p0.y + t}, {p0.x + size, p0.y + t}, IM_COL32(255, 255, 255, i == 4 ? 50 : 18));
    }
    auto toScreen = [&](glm::vec2 v) { return ImVec2(p0.x + (v.x + 0.5f) * size, p0.y + (0.5f - v.y) * size); };
    auto toLocal = [&](ImVec2 s) { return glm::vec2((s.x - p0.x) / size - 0.5f, 0.5f - (s.y - p0.y) / size); };
    auto& o = p.outline;
    if (lathe) dl->AddLine(toScreen({0.0f, 0.5f}), toScreen({0.0f, -0.5f}), IM_COL32(240, 205, 130, 120), 2.0f);   // the spin axis
    for (size_t i = 0; i < o.size(); ++i) {
        if (lathe && i + 1 == o.size()) break;
        dl->AddLine(toScreen(o[i]), toScreen(o[(i + 1) % o.size()]), IM_COL32(240, 205, 130, 255), 2.0f);
    }
    bool changed = false;
    ImVec2 mouse = ImGui::GetIO().MousePos;
    int hover = -1;
    for (size_t i = 0; i < o.size(); ++i) {
        ImVec2 s = toScreen(o[i]);
        float d = std::hypot(s.x - mouse.x, s.y - mouse.y);
        if (d < 8.0f) hover = (int)i;
        dl->AddCircleFilled(s, (int)i == M.dragPoint || (int)i == hover ? 6.0f : 4.5f, IM_COL32(255, 255, 255, 255));
    }
    if (ImGui::IsItemHovered()) {
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            if (hover >= 0) { M.dragPoint = hover; Push(); }
            else {   // a new point on the closest edge
                glm::vec2 m = toLocal(mouse);
                size_t bestI = o.size();
                float best = 1e9f;
                for (size_t i = 0; i < o.size(); ++i) {
                    glm::vec2 a = o[i], b = o[(i + 1) % o.size()];
                    glm::vec2 ab = b - a;
                    float t = glm::clamp(glm::dot(m - a, ab) / std::max(glm::dot(ab, ab), 1e-6f), 0.0f, 1.0f);
                    float d = glm::length(a + ab * t - m);
                    if (d < best) { best = d; bestI = i + 1; }
                }
                Push();
                o.insert(o.begin() + std::min(bestI, o.size()), m);
                M.dragPoint = (int)std::min(bestI, o.size() - 1);
                changed = true;
            }
        }
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Right) && hover >= 0 && o.size() > 3) { Push(); o.erase(o.begin() + hover); changed = true; }
    }
    if (M.dragPoint >= 0 && M.dragPoint < (int)o.size()) {
        if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            glm::vec2 v = glm::clamp(toLocal(mouse), glm::vec2(-0.5f), glm::vec2(0.5f));
            if (lathe) v.x = std::max(0.0f, v.x);
            if (v != o[M.dragPoint]) { o[M.dragPoint] = v; changed = true; }
        } else M.dragPoint = -1;
    }
    return changed;
}

void Presets(ModelPart& p) {
    auto set = [&](std::vector<glm::vec2> v) { Push(); p.outline = std::move(v); M.dirty = true; };
    if (p.shape == ModelShape::Extrude) {
        if (ImGui::SmallButton(T("Star"))) set({{0.0f, 0.5f}, {0.12f, 0.15f}, {0.48f, 0.15f}, {0.2f, -0.08f}, {0.3f, -0.45f}, {0.0f, -0.22f},
                                                {-0.3f, -0.45f}, {-0.2f, -0.08f}, {-0.48f, 0.15f}, {-0.12f, 0.15f}});
        ImGui::SameLine();
        if (ImGui::SmallButton(T("Heart"))) set({{0.0f, -0.45f}, {0.42f, 0.0f}, {0.45f, 0.25f}, {0.3f, 0.42f}, {0.12f, 0.38f}, {0.0f, 0.25f},
                                                 {-0.12f, 0.38f}, {-0.3f, 0.42f}, {-0.45f, 0.25f}, {-0.42f, 0.0f}});
        ImGui::SameLine();
        if (ImGui::SmallButton(T("Arrow"))) set({{-0.5f, 0.12f}, {0.1f, 0.12f}, {0.1f, 0.35f}, {0.5f, 0.0f}, {0.1f, -0.35f}, {0.1f, -0.12f}, {-0.5f, -0.12f}});
        ImGui::SameLine();
        if (ImGui::SmallButton(T("Arch"))) set({{-0.5f, -0.5f}, {-0.5f, 0.2f}, {-0.35f, 0.42f}, {0.0f, 0.5f}, {0.35f, 0.42f}, {0.5f, 0.2f},
                                                {0.5f, -0.5f}, {0.25f, -0.5f}, {0.25f, 0.1f}, {0.0f, 0.25f}, {-0.25f, 0.1f}, {-0.25f, -0.5f}});
    } else {
        if (ImGui::SmallButton(T("Vase"))) set({{0.0f, -0.5f}, {0.3f, -0.5f}, {0.45f, -0.2f}, {0.35f, 0.2f}, {0.18f, 0.35f}, {0.22f, 0.5f}});
        ImGui::SameLine();
        if (ImGui::SmallButton(T("Bottle"))) set({{0.0f, -0.5f}, {0.3f, -0.5f}, {0.32f, 0.05f}, {0.12f, 0.25f}, {0.1f, 0.45f}, {0.12f, 0.5f}});
        ImGui::SameLine();
        if (ImGui::SmallButton(T("Bowl"))) set({{0.0f, -0.2f}, {0.25f, -0.2f}, {0.45f, 0.0f}, {0.5f, 0.2f}, {0.44f, 0.2f}, {0.38f, 0.02f},
                                                {0.2f, -0.12f}, {0.0f, -0.12f}});
        ImGui::SameLine();
        if (ImGui::SmallButton(T("Column"))) set({{0.0f, -0.5f}, {0.45f, -0.5f}, {0.45f, -0.42f}, {0.32f, -0.38f}, {0.3f, 0.38f}, {0.45f, 0.42f},
                                                  {0.45f, 0.5f}, {0.0f, 0.5f}});
    }
}

}   // namespace

// The starter models, saved into models/made (examples shipped with the engine): ember_editor --texture-gallery models
bool MakeStarterModels() {
    fs::path dir = fs::path(AssetRoot()) / "models" / "made";
    std::error_code ec;
    fs::create_directories(dir, ec);
    bool ok = true;
    for (int i = 0; i < 4; ++i) {
        Starter(i);
        ok &= SaveModelDesc((dir / (std::string(M.name).substr(3) + ".model.json")).string(), M.desc);
    }
    // a sculpted, painted boulder: a sphere pushed and pulled, moss painted on top
    ModelDesc rock;
    ModelPart p = NewPart(ModelShape::Sphere);
    p.scale = {1.2f, 0.8f, 1.0f};
    p.position = {0.0f, 0.35f, 0.0f};
    p.color = {0.5f, 0.48f, 0.45f};
    p.roughness = 0.9f;
    rock.parts.push_back(p);
    rock.detail = 3;
    uint32_t h = 12345;
    auto rnd = [&]() { h = h * 1664525u + 1013904223u; return (h >> 8) / 16777216.0f; };
    for (int i = 0; i < 40; ++i) {
        float a = rnd() * 6.2831f, b = (rnd() - 0.3f) * 1.4f;
        glm::vec3 dir(std::cos(a) * std::cos(b), std::sin(b), std::sin(a) * std::cos(b));
        glm::vec3 pos = p.position + dir * glm::vec3(0.6f, 0.4f, 0.5f);
        rock.sculpt.push_back({pos, 0.15f + rnd() * 0.25f, 0.02f + rnd() * 0.05f, rnd() < 0.55f ? 1 : 0});
    }
    for (int i = 0; i < 10; ++i) rock.sculpt.push_back({p.position + glm::vec3((rnd() - 0.5f) * 0.8f, 0.4f, (rnd() - 0.5f) * 0.6f), 0.3f, 0.03f, 2});
    for (int i = 0; i < 26; ++i) {
        float a = rnd() * 6.2831f, r = rnd() * 0.45f;
        rock.paint.push_back({p.position + glm::vec3(std::cos(a) * r, 0.42f - r * 0.3f, std::sin(a) * r * 0.8f), 0.16f + rnd() * 0.1f,
                              glm::vec3(0.25f + rnd() * 0.08f, 0.42f + rnd() * 0.1f, 0.15f)});
    }
    ok &= SaveModelDesc((dir / "mossy_boulder.model.json").string(), rock);
    // a vase spun from an outline
    ModelDesc vase;
    ModelPart v = NewPart(ModelShape::Lathe);
    v.scale = {0.6f, 0.9f, 0.6f};
    v.position = {0.0f, 0.45f, 0.0f};
    v.sides = 40;
    v.color = {0.2f, 0.42f, 0.75f};
    v.roughness = 0.25f;
    vase.parts.push_back(v);
    for (int i = 0; i < 12; ++i) {
        float a = i / 12.0f * 6.2831f;
        vase.paint.push_back({{std::cos(a) * 0.26f, 0.42f, std::sin(a) * 0.26f}, 0.06f, {0.95f, 0.9f, 0.7f}});
    }
    ok &= SaveModelDesc((dir / "blue_vase.model.json").string(), vase);
    M = ModelerState();
    return ok;
}

void Editor::DrawModeler() {
    bool open = ImGui::Begin(WinName("Modeler").c_str(), nullptr, ImGuiWindowFlags_NoFocusOnAppearing);
    if (!open) { ImGui::End(); return; }
    if (M.desc.parts.empty() && M.undo.empty()) { Starter(1); M.undo.clear(); }
    ImGui::TextDisabled("%s", T("Build models from shapes: join them, round the edges, extrude or spin an outline, then sculpt and paint. Save it to use it in your game."));
    float leftW = std::min(330.0f, ImGui::GetContentRegionAvail().x * 0.38f);
    ImGui::BeginChild("##mleft", {leftW, 0}, ImGuiChildFlags_Borders);
    // ------------------------------------------------------------ file
    ImGui::SetNextItemWidth(-90);
    ImGui::InputText("##mname", M.name, sizeof(M.name));
    for (char* c = M.name; *c; ++c) if (!std::isalnum((unsigned char)*c) && *c != '_' && *c != '-') *c = '_';
    ImGui::SameLine();
    std::string rel = std::string("models/made/") + M.name + ".model.json";
    if (ImGui::Button((std::string(ICON_FLOPPY_DISK "  ") + T("Save")).c_str(), {-1, 0})) {
        fs::path root = ProjectRoot().empty() ? fs::path(AssetRoot()) : fs::path(ProjectRoot());
        std::error_code ec;
        fs::create_directories(root / "models" / "made", ec);
        bool ok = SaveModelDesc((root / rel).string(), M.desc);
        Assets::ReloadModel(rel);
        M.status = ok ? std::string(T("Saved")) + ": " + rel : T("Could not save the model");
    }
    static std::vector<std::string> files;
    if (ImGui::BeginCombo(T("Open"), T("Saved models"))) {
        if (files.empty()) files = ListAssets("models", {".model.json"});
        for (auto& f : files)
            if (ImGui::Selectable(f.c_str())) {
                ModelDesc d;
                if (LoadModelDesc(f, d)) {
                    Push();
                    M.desc = d;
                    M.sel = 0;
                    M.dirty = true;
                    std::string base = fs::path(f).filename().string();
                    base = base.substr(0, base.size() - 11);
                    std::snprintf(M.name, sizeof(M.name), "%s", base.c_str());
                }
            }
        ImGui::EndCombo();
    } else files.clear();
    if (ImGui::BeginCombo(T("Start from"), T("Choose..."))) {
        const char* starters[] = {"Table", "Mushroom", "Snowman", "Lamp"};
        for (int i = 0; i < 4; ++i) if (ImGui::Selectable(T(starters[i]))) Starter(i);
        if (ImGui::Selectable(T("Empty"))) { Push(); M.desc = ModelDesc(); M.desc.parts.push_back(NewPart(ModelShape::Box)); M.sel = 0; M.dirty = true; }
        ImGui::EndCombo();
    }
    Entity selected = Selected();
    if (ImGui::Button((std::string(ICON_PLUS "  ") + T("Place in the world")).c_str(), {-1, 0})) {
        fs::path root = ProjectRoot().empty() ? fs::path(AssetRoot()) : fs::path(ProjectRoot());
        std::error_code ec;
        fs::create_directories(root / "models" / "made", ec);
        SaveModelDesc((root / rel).string(), M.desc);
        Assets::ReloadModel(rel);
        Entity e = m_scene->CreateEntity(M.name);
        e.Add<MeshRendererComponent>().mesh = rel;
        glm::vec3 p = m_camera.position + m_camera.Forward() * 6.0f;
        Scene::RayHit hit;
        if (m_scene->Raycast(p + glm::vec3(0, 20, 0), {0, -1, 0}, 200.0f, hit)) p.y = hit.point.y;
        e.Transform().position = p;
        glm::vec3 mn(1e9f), mx(-1e9f);
        for (auto& v : M.built.merged.vertices) { mn = glm::min(mn, v.position); mx = glm::max(mx, v.position); }
        if (mn.x < mx.x) {
            auto& bc = e.Add<BoxColliderComponent>();
            bc.halfExtents = (mx - mn) * 0.5f;
            bc.offset = (mx + mn) * 0.5f;
        }
        Select(e);
        Snapshot();
        M.status = std::string(T("Placed")) + ": " + M.name;
    }
    bool canPut = selected && selected.TryGet<MeshRendererComponent>();
    ImGui::BeginDisabled(!canPut);
    if (ImGui::Button((std::string(ICON_PAINT_ROLLER "  ") + T("Use on the selected object")).c_str(), {-1, 0})) {
        fs::path root = ProjectRoot().empty() ? fs::path(AssetRoot()) : fs::path(ProjectRoot());
        std::error_code ec;
        fs::create_directories(root / "models" / "made", ec);
        SaveModelDesc((root / rel).string(), M.desc);
        Assets::ReloadModel(rel);
        selected.Get<MeshRendererComponent>().mesh = rel;
        Snapshot();
    }
    ImGui::EndDisabled();
    if (!M.status.empty()) ImGui::TextWrapped("%s", M.status.c_str());
    // ------------------------------------------------------------ add shapes
    ImGui::SeparatorText(T("Add a shape"));
    for (int s = 0; s < (int)ModelShape::Count; ++s) {
        if (s % 3) ImGui::SameLine();
        if (ImGui::Button((std::string(kShapeIcons[s]) + " " + T(kShapeLabels[s])).c_str(), {(leftW - 34) / 3.0f, 0})) {
            Push();
            ModelPart p = NewPart((ModelShape)s);
            if (!M.desc.parts.empty()) p.position = M.desc.parts[std::clamp(M.sel, 0, (int)M.desc.parts.size() - 1)].position + glm::vec3(0.0f, 0.6f, 0.0f);
            M.desc.parts.push_back(p);
            M.sel = (int)M.desc.parts.size() - 1;
            M.dirty = true;
            M.tool = 0;
        }
    }
    // ------------------------------------------------------------ parts
    ImGui::SeparatorText(T("Parts"));
    ImGui::BeginChild("##parts", {0, 120}, ImGuiChildFlags_Borders);
    for (int i = 0; i < (int)M.desc.parts.size(); ++i) {
        auto& p = M.desc.parts[i];
        ImVec4 c(p.color.r, p.color.g, p.color.b, 1.0f);
        ImGui::ColorButton(("##c" + std::to_string(i)).c_str(), c, ImGuiColorEditFlags_NoTooltip, {14, 14});
        ImGui::SameLine();
        if (ImGui::Selectable((std::string(kShapeIcons[(int)p.shape]) + "  " + (p.name.empty() ? T(kShapeLabels[(int)p.shape]) : p.name) + "##p" + std::to_string(i)).c_str(), M.sel == i))
            M.sel = i;
    }
    ImGui::EndChild();
    bool changed = false;
    if (M.sel >= 0 && M.sel < (int)M.desc.parts.size()) {
        auto& p = M.desc.parts[M.sel];
        if (ImGui::Button((std::string(ICON_CLONE "  ") + T("Copy")).c_str())) {
            Push();
            ModelPart c = p;
            c.position.x += 0.3f;
            M.desc.parts.push_back(c);
            M.sel = (int)M.desc.parts.size() - 1;
            M.dirty = true;
        }
        ImGui::SameLine();
        if (ImGui::Button((std::string(ICON_LEFT_RIGHT "  ") + T("Mirror copy")).c_str())) {
            Push();
            ModelPart c = M.desc.parts[M.sel];
            c.position.x = -c.position.x;
            c.rotation.y = -c.rotation.y;
            c.rotation.z = -c.rotation.z;
            M.desc.parts.push_back(c);
            M.sel = (int)M.desc.parts.size() - 1;
            M.dirty = true;
        }
        ImGui::SameLine();
        if (ImGui::Button((std::string(ICON_TRASH "  ") + T("Remove")).c_str()) && M.desc.parts.size() > 1) {
            Push();
            M.desc.parts.erase(M.desc.parts.begin() + M.sel);
            M.sel = std::min(M.sel, (int)M.desc.parts.size() - 1);
            M.dirty = true;
        }
    }
    if (M.sel >= 0 && M.sel < (int)M.desc.parts.size()) {
        auto& p = M.desc.parts[M.sel];
        static bool editing = false;
        bool active = false;
        ImGui::PushItemWidth(-100);
        char nameBuf[64];
        std::snprintf(nameBuf, sizeof(nameBuf), "%s", p.name.c_str());
        if (ImGui::InputText(T("Name"), nameBuf, sizeof(nameBuf))) p.name = nameBuf;
        changed |= ImGui::DragFloat3(T("Position"), &p.position.x, 0.01f); active |= ImGui::IsItemActive();
        changed |= ImGui::DragFloat3(T("Rotation"), &p.rotation.x, 0.5f); active |= ImGui::IsItemActive();
        changed |= ImGui::DragFloat3(T("Size"), &p.scale.x, 0.01f, 0.01f, 50.0f); active |= ImGui::IsItemActive();
        changed |= ImGui::ColorEdit3(T("Colour"), &p.color.x); active |= ImGui::IsItemActive();
        changed |= ImGui::SliderFloat(T("Roughness"), &p.roughness, 0.0f, 1.0f, "%.2f"); active |= ImGui::IsItemActive();
        changed |= ImGui::SliderFloat(T("Metallic"), &p.metallic, 0.0f, 1.0f, "%.2f"); active |= ImGui::IsItemActive();
        changed |= ImGui::ColorEdit3(T("Glow"), &p.emissive.x, ImGuiColorEditFlags_HDR | ImGuiColorEditFlags_Float); active |= ImGui::IsItemActive();
        static std::vector<std::string> textures;
        if (textures.empty()) textures = ListAssets("textures", {".png", ".jpg"});
        std::string tex = p.texture;
        if (AssetCombo(T("Picture"), tex, textures)) {
            Push();
            p.texture = tex;
            std::string n = tex.size() > 4 ? tex.substr(0, tex.size() - 4) + "_normal.png" : "";
            p.normalMap = std::find(textures.begin(), textures.end(), n) != textures.end() ? n : "";
            changed = true;
        }
        switch (p.shape) {
        case ModelShape::Box: changed |= ImGui::SliderFloat(T("Rounded edges"), &p.bevel, 0.0f, 0.5f, "%.2f"); active |= ImGui::IsItemActive(); break;
        case ModelShape::Torus: changed |= ImGui::SliderFloat(T("Thickness"), &p.thickness, 0.02f, 0.25f, "%.2f"); active |= ImGui::IsItemActive(); break;
        case ModelShape::Cone: changed |= ImGui::SliderFloat(T("Top size"), &p.taper, 0.0f, 1.0f, "%.2f"); active |= ImGui::IsItemActive(); break;
        default: break;
        }
        if (p.shape != ModelShape::Box && p.shape != ModelShape::Wedge && p.shape != ModelShape::Extrude) {
            changed |= ImGui::SliderInt(T("Sides"), &p.sides, 3, 64);
            active |= ImGui::IsItemActive();
        }
        ImGui::PopItemWidth();
        if (p.shape == ModelShape::Extrude || p.shape == ModelShape::Lathe) {
            ImGui::TextDisabled("%s", p.shape == ModelShape::Lathe ? T("Draw half of the profile; it spins around the line.")
                                                                  : T("Draw the shape seen from the front. Click to add points, right click removes."));
            if (OutlineEditor(p)) changed = true;
            Presets(p);
            ImGui::SetNextItemWidth(-100);
            changed |= ImGui::SliderInt(T("Round corners"), &p.roundness, 0, 4);
        }
        // one undo step per drag, not per frame
        if (active && !editing) Push();
        editing = active;
        if (changed) M.dirty = true;
    }
    // ------------------------------------------------------------ whole model
    ImGui::SeparatorText(T("Whole model"));
    ImGui::SetNextItemWidth(-100);
    if (ImGui::SliderInt(T("Detail"), &M.desc.detail, 1, 4)) M.dirty = true;
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("More polygons: smoother sculpting, slower to draw."));
    if (ImGui::Checkbox(T("Mirror brushes (left = right)"), &M.desc.mirror)) M.dirty = true;
    if (ImGui::Button(T("Clear sculpting"))) { Push(); M.desc.sculpt.clear(); M.dirty = true; }
    ImGui::SameLine();
    if (ImGui::Button(T("Clear paint"))) { Push(); M.desc.paint.clear(); M.dirty = true; }
    ImGui::BeginDisabled(M.undo.empty());
    if (ImGui::Button((std::string(ICON_ROTATE_LEFT "  ") + T("Undo")).c_str(), {-1, 0})) { M.desc = M.undo.back(); M.undo.pop_back(); M.sel = std::min(M.sel, (int)M.desc.parts.size() - 1); M.dirty = true; }
    ImGui::EndDisabled();
    size_t tris = M.built.merged.indices.size() / 3;
    ImGui::TextDisabled("%zu %s, %zu %s", tris, T("triangles"), M.built.parts.size(), T("materials"));
    ImGui::EndChild();
    ImGui::SameLine();

    // ---------------------------------------------------------------- preview
    ImGui::BeginChild("##mright", {0, 0}, ImGuiChildFlags_Borders);
    struct ToolB { const char* icon; const char* name; };
    const ToolB tools[] = {{ICON_ARROW_POINTER, "Select"}, {ICON_ARROW_UP, "Pull"}, {ICON_ARROW_DOWN, "Push"}, {ICON_WAND_MAGIC_SPARKLES, "Smooth"},
                           {ICON_RULER, "Flatten"}, {ICON_PAINTBRUSH, "Paint"}};
    for (int i = 0; i < 6; ++i) {
        if (i) ImGui::SameLine();
        bool on = M.tool == i;
        if (on) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
        if (ImGui::Button((std::string(tools[i].icon) + "  " + T(tools[i].name)).c_str())) M.tool = i;
        if (on) ImGui::PopStyleColor();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T(kToolTips[i]));
    }
    if (M.tool > 0) {
        ImGui::SetNextItemWidth(120);
        ImGui::SliderFloat(T("Brush size"), &M.radius, 0.02f, 1.5f, "%.2f m");
        ImGui::SameLine();
        if (M.tool < 5) {
            ImGui::SetNextItemWidth(110);
            ImGui::SliderFloat(T("Strength"), &M.strength, 0.05f, 1.0f, "%.2f");
        } else {
            ImGui::ColorEdit3(T("Paint colour"), &M.paintColor.x, ImGuiColorEditFlags_NoInputs);
            ImGui::SameLine();
            if (ImGui::SmallButton(T("Pick from the part"))) if (M.sel >= 0 && M.sel < (int)M.desc.parts.size()) M.paintColor = M.desc.parts[M.sel].color;
        }
    }
    // build when something changed
    if (M.dirty) {
        M.built = BuildModel(M.desc);
        Assets::SetModelParts("__modeler_preview", M.built.parts);
        M.dirty = false;
    }
    ImVec2 avail = ImGui::GetContentRegionAvail();
    int W = std::max(64, (int)avail.x), H = std::max(64, (int)avail.y);
    if (!M.scene) {
        M.scene = std::make_unique<Scene>();
        auto& env = M.scene->environment;
        env.dayNight = true;
        env.timeOfDay = 14.5f;
        env.drawSky = true;
        env.shadows = true;
        Entity e = M.scene->CreateEntity("Model");
        e.Add<MeshRendererComponent>().mesh = "__modeler_preview";
    }
    if (!M.fb) M.fb = new Framebuffer(W, H);
    if (M.fb->Width() != W || M.fb->Height() != H) M.fb->Resize(W, H);
    // camera
    glm::quat q(glm::radians(glm::vec3(M.pitch, M.yaw, 0.0f)));
    M.camPos = M.target + q * glm::vec3(0.0f, 0.0f, M.dist);
    RenderCamera cam;
    cam.position = M.camPos;
    cam.view = glm::lookAt(M.camPos, M.target, glm::vec3(0, 1, 0));
    cam.projection = glm::perspective(glm::radians(40.0f), (float)W / H, 0.05f, 200.0f);
    cam.nearClip = 0.05f;
    cam.farClip = 200.0f;
    cam.cut = true;
    M.view = cam.view;
    M.proj = cam.projection;
    M.fb->Bind();
    M.scene->Render(cam, W, H);
    Renderer::SetGrid(true, false);
    Renderer::EndScene();
    Framebuffer::BindDefault(m_window.Width(), m_window.Height());
    ImVec2 p0 = ImGui::GetCursorScreenPos();
    ImGui::Image((ImTextureID)(intptr_t)M.fb->ColorTexture(), {(float)W, (float)H}, {0, 1}, {1, 0});
    bool hovered = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    // mouse ray
    ImVec2 mp = ImGui::GetIO().MousePos;
    glm::vec2 ndc((mp.x - p0.x) / W * 2.0f - 1.0f, 1.0f - (mp.y - p0.y) / H * 2.0f);
    glm::mat4 inv = glm::inverse(M.proj * M.view);
    glm::vec4 a = inv * glm::vec4(ndc, -1, 1), b = inv * glm::vec4(ndc, 1, 1);
    glm::vec3 ro = glm::vec3(a) / a.w, rd = glm::normalize(glm::vec3(b) / b.w - ro);
    auto project = [&](const glm::vec3& w, ImVec2& out) {
        glm::vec4 c = M.proj * M.view * glm::vec4(w, 1.0f);
        if (c.w <= 0.01f) return false;
        out = {p0.x + (c.x / c.w * 0.5f + 0.5f) * W, p0.y + (0.5f - c.y / c.w * 0.5f) * H};
        return true;
    };
    ImGuiIO& io = ImGui::GetIO();
    if (hovered) {
        if (io.MouseWheel != 0.0f) M.dist = glm::clamp(M.dist * std::pow(0.88f, io.MouseWheel), 0.5f, 60.0f);
    }
    // orbit: right / middle drag (and left drag on empty space with the select tool)
    static bool orbiting = false;
    if (hovered && (ImGui::IsMouseClicked(ImGuiMouseButton_Right) || ImGui::IsMouseClicked(ImGuiMouseButton_Middle))) orbiting = true;
    if (orbiting) {
        if (ImGui::IsMouseDown(ImGuiMouseButton_Right) || ImGui::IsMouseDown(ImGuiMouseButton_Middle) || ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            if (io.KeyShift) {   // pan
                glm::vec3 right = glm::normalize(glm::cross(M.target - M.camPos, glm::vec3(0, 1, 0)));
                glm::vec3 up = glm::cross(right, glm::normalize(M.target - M.camPos));
                M.target += (-right * io.MouseDelta.x + up * io.MouseDelta.y) * M.dist * 0.0015f;
            } else {
                M.yaw -= io.MouseDelta.x * 0.35f;
                M.pitch = glm::clamp(M.pitch - io.MouseDelta.y * 0.3f, -88.0f, 88.0f);
            }
        } else orbiting = false;
    }
    glm::vec3 hit(0.0f);
    int part = hovered ? PickModel(ro, rd, hit) : -1;
    if (M.tool == 0) {
        if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            if (part >= 0) { M.sel = part; M.movingPart = true; Push(); }
            else orbiting = true;
        }
        if (M.movingPart) {   // drag the part in the view plane
            if (ImGui::IsMouseDown(ImGuiMouseButton_Left) && M.sel >= 0 && M.sel < (int)M.desc.parts.size()) {
                glm::vec3 fwd = glm::normalize(M.target - M.camPos);
                glm::vec3 right = glm::normalize(glm::cross(fwd, glm::vec3(0, 1, 0)));
                glm::vec3 up = glm::cross(right, fwd);
                float k = M.dist * 0.0016f;
                if (io.MouseDelta.x != 0.0f || io.MouseDelta.y != 0.0f) {
                    M.desc.parts[M.sel].position += (right * io.MouseDelta.x - up * io.MouseDelta.y) * k;
                    M.dirty = true;
                }
            } else M.movingPart = false;
        }
        // outline the selected part
        if (M.sel >= 0 && M.sel < (int)M.desc.parts.size()) {
            const auto& p = M.desc.parts[M.sel];
            glm::mat4 t = glm::translate(glm::mat4(1.0f), p.position) * glm::toMat4(glm::quat(glm::radians(p.rotation)));
            glm::vec3 h = ShapeHalfExtents(p);
            ImVec2 c[8];
            bool ok = true;
            for (int i = 0; i < 8; ++i) ok &= project(glm::vec3(t * glm::vec4(i & 1 ? h.x : -h.x, i & 2 ? h.y : -h.y, i & 4 ? h.z : -h.z, 1.0f)), c[i]);
            if (ok) {
                const int e[12][2] = {{0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3}, {4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
                for (auto& ed : e) dl->AddLine(c[ed[0]], c[ed[1]], IM_COL32(240, 205, 130, 200), 1.5f);
            }
        }
    } else if (hovered || M.stroking) {
        // brushes: dabs along the stroke
        if (part >= 0) {
            ImVec2 sc;
            if (project(hit, sc)) {
                float px = M.radius / std::max(0.01f, glm::length(hit - M.camPos)) * (H * 0.5f) / std::tan(glm::radians(20.0f));
                dl->AddCircle(sc, px, M.tool == 5 ? ImGui::ColorConvertFloat4ToU32({M.paintColor.r, M.paintColor.g, M.paintColor.b, 1.0f})
                                                  : IM_COL32(255, 255, 255, 220), 40, 2.0f);
            }
        }
        if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            if (part >= 0) { M.stroking = true; Push(); M.lastDab = glm::vec3(1e9f); }
            else orbiting = true;
        }
        if (M.stroking) {
            if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) M.stroking = false;
            else if (part >= 0) {
                M.dabTimer -= io.DeltaTime;
                if (glm::length(hit - M.lastDab) > M.radius * 0.3f || M.dabTimer <= 0.0f) {
                    M.dabTimer = 0.1f;
                    M.lastDab = hit;
                    if (M.tool == 5) M.desc.paint.push_back({hit, M.radius, M.paintColor});
                    else M.desc.sculpt.push_back({hit, M.radius, M.strength * M.radius * 0.18f, M.tool - 1});
                    M.dirty = true;
                }
            }
        }
    }
    if (hovered) {
        const char* hint = M.tool == 0 ? T("Click a part to select it, drag to move it. Right drag turns, Shift+drag pans, wheel zooms.")
                                       : T("Drag on the model to use the brush. Right drag turns, wheel zooms.");
        dl->AddText({p0.x + 10, p0.y + H - 26}, IM_COL32(230, 230, 230, 220), hint);
    }
    if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Z) && !M.undo.empty()) {
        M.desc = M.undo.back();
        M.undo.pop_back();
        M.sel = std::min(M.sel, (int)M.desc.parts.size() - 1);
        M.dirty = true;
    }
    ImGui::EndChild();
    ImGui::End();
}

}   // namespace editor
