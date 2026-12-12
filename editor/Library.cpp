// Start hub (templates), the object Library (drag & drop into the world) and "Save to library".
#include "Editor.h"
#include <glad/gl.h>
#include "Icons.h"
#include "Lang.h"

#include <imgui.h>
#include <imgui_internal.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cfloat>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace editor {

static const char* kCategories[] = {"Characters", "Enemies", "Vehicles", "Buildings", "Street", "Nature", "Items", "Farm & home",
                                    "Effects", "Lights & sound", "Logic", "2D", "Shapes", "Models", "My objects"};
static const char* kCategoryIcons[] = {ICON_PERSON, ICON_SKULL, ICON_CAR, ICON_HOUSE, ICON_ROAD, ICON_TREE, ICON_GEM, ICON_SEEDLING,
                                       ICON_FIRE, ICON_LIGHTBULB, ICON_PUZZLE_PIECE, ICON_GAMEPAD, ICON_CUBE, ICON_BOX_OPEN, ICON_STAR};

static std::string ReadFile(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

// ------------------------------------------------------------------ loading ---
static void LoadItems(const fs::path& file, std::vector<LibraryItem>& out, bool user) {
    if (!fs::exists(file)) return;
    json j = json::parse(ReadFile(file), nullptr, false);
    if (!j.is_array()) return;
    for (auto& ji : j) {
        LibraryItem it;
        it.id = ji.value("id", "");
        if (ji.contains("name") && ji["name"].is_object()) { it.name = ji["name"].value("en", ""); it.nameEs = ji["name"].value("es", ""); }
        else it.name = ji.value("name", it.id);
        it.category = user ? "My objects" : ji.value("category", "Shapes");
        it.icon = ji.value("icon", "cube");
        if (ji.contains("tip") && ji["tip"].is_object()) { it.tip = ji["tip"].value("en", ""); it.tipEs = ji["tip"].value("es", ""); }
        it.ground = ji.value("ground", true);
        it.mode2D = ji.value("mode", "3d") == "2d";
        it.user = user;
        if (!ji.contains("entity")) continue;
        it.entityJson = ji["entity"].dump();
        out.push_back(std::move(it));
    }
}

void Editor::LoadLibrary() {
    m_library.clear();
    fs::path root = AssetRoot();
    LoadItems(root / "library" / "library.json", m_library, false);
    LoadItems(root / "library" / "my_objects.json", m_library, true);
    // imported models (glTF / FBX / OBJ dropped into assets/models)
    for (auto& m : ListAssets("models", {".glb", ".gltf", ".fbx", ".obj", ".model.json"})) {
        LibraryItem it;
        it.id = "model:" + m;
        it.name = it.nameEs = fs::path(m).stem().string();
        bool made = it.name.size() > 6 && it.name.compare(it.name.size() - 6, 6, ".model") == 0;   // from the Modeler
        if (made) it.name = it.nameEs = it.name.substr(0, it.name.size() - 6);
        it.category = "Models";
        it.icon = "box-open";
        json e = {{"name", it.name}, {"transform", {{"position", {0, 0, 0}}, {"rotation", {0, 0, 0}}, {"scale", {1, 1, 1}}}},
                  {"meshRenderer", {{"mesh", m}}}};
        it.entityJson = e.dump();
        it.tip = (made ? "Made in the Modeler: " : "Imported model: ") + m;
        it.tipEs = (made ? "Hecho en el Modelador: " : "Modelo importado: ") + m;
        m_library.push_back(std::move(it));
    }
}

void Editor::LoadTemplates() {
    m_templates.clear();
    json j = json::parse(ReadFile(fs::path(AssetRoot()) / "templates" / "templates.json"), nullptr, false);
    if (!j.is_array()) return;
    for (auto& jt : j) {
        TemplateInfo t;
        t.id = jt.value("id", "");
        if (jt.contains("name")) { t.name = jt["name"].value("en", t.id); t.nameEs = jt["name"].value("es", t.name); }
        if (jt.contains("description")) { t.description = jt["description"].value("en", ""); t.descriptionEs = jt["description"].value("es", ""); }
        t.scene = jt.value("scene", "");
        t.thumbnail = jt.value("thumbnail", "");
        for (auto& tag : jt.value("tags", json::array())) t.tags.push_back(tag.get<std::string>());
        m_templates.push_back(std::move(t));
    }
}

void Editor::OpenTemplate(const TemplateInfo& t) {
    OpenScene(t.scene);
    m_scenePath.clear();          // a template is a starting point: the first save asks for a name
    std::snprintf(m_pathBuf, sizeof(m_pathBuf), "scenes/my_%s.scene.json", t.id.c_str());
    m_dirty = true;
    m_showHub = false;
    SetTitle();
    if (Entity p = m_scene->Player()) Select(p);
}

// --------------------------------------------------------------------- hub ---
void Editor::DrawHub() {
    if (!m_showHub) return;
    if (m_templates.empty()) LoadTemplates();
    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->WorkPos);
    ImGui::SetNextWindowSize(vp->WorkSize);
    ImGui::SetNextWindowBgAlpha(0.97f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {48, 28});
    ImGui::Begin("##Hub", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                   ImGuiWindowFlags_NoDocking);
    ImGui::PopStyleVar();
    ImGui::PushFont(m_fontBig, 34.0f);
    ImGui::TextColored(kAccent, ICON_FIRE " EMBER ENGINE");
    ImGui::PopFont();
    ImGui::SameLine(ImGui::GetWindowWidth() - 330);
    bool es = CurrentLanguage() == Language::Spanish;
    if (ImGui::Button(es ? ICON_LANGUAGE "  Español" : ICON_LANGUAGE "  English", {150, 0})) CurrentLanguage() = es ? Language::English : Language::Spanish;
    ImGui::SameLine();
    if (ImGui::Button(T("Close"), {120, 0})) m_showHub = false;
    ImGui::TextDisabled("%s", T("Make any kind of game without writing code. Pick a starting point - everything in it can be changed."));
    ImGui::Spacing();
    if (!m_projectsScanned) { ScanProjects(); m_projectsScanned = true; }
    DrawProjectCards();
    ImGui::Spacing();
    ImGui::SeparatorText(T("Start a new game"));
    float cardW = 300.0f, cardH = 268.0f, gap = 18.0f;
    int cols = std::max(1, (int)((ImGui::GetContentRegionAvail().x + gap) / (cardW + gap)));
    int i = 0;
    for (auto& t : m_templates) {
        if (i % cols) ImGui::SameLine(0, gap);
        ImGui::PushID(t.id.c_str());
        ImGui::BeginGroup();
        ImVec2 p0 = ImGui::GetCursorScreenPos();
        bool clicked = ImGui::InvisibleButton("##card", {cardW, cardH});
        bool hover = ImGui::IsItemHovered();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(p0, {p0.x + cardW, p0.y + cardH}, hover ? IM_COL32(48, 44, 40, 255) : IM_COL32(32, 32, 35, 255), 10.0f);
        dl->AddRect(p0, {p0.x + cardW, p0.y + cardH}, hover ? ImGui::GetColorU32(kAccent) : IM_COL32(70, 70, 76, 255), 10.0f, 0, hover ? 2.5f : 1.0f);
        auto& tex = m_thumbs["tpl:" + t.id];
        if (!tex && !t.thumbnail.empty()) tex = Assets::GetTexture(t.thumbnail);
        float imgH = cardW * 9.0f / 16.0f - 8.0f;
        if (tex) dl->AddImageRounded((ImTextureID)(intptr_t)tex->Id(), {p0.x + 6, p0.y + 6}, {p0.x + cardW - 6, p0.y + 6 + imgH}, {0, 1}, {1, 0},
                                     IM_COL32_WHITE, 7.0f);
        ImGui::PushFont(m_fontBig, 19.0f);
        dl->AddText({p0.x + 12, p0.y + imgH + 14}, IM_COL32(245, 235, 220, 255), Loc(t.name, t.nameEs).c_str());
        ImGui::PopFont();
        dl->AddText(nullptr, ImGui::GetFontSize(), {p0.x + 12, p0.y + imgH + 42}, IM_COL32(190, 190, 195, 255),
                    Loc(t.description, t.descriptionEs).c_str(), nullptr, cardW - 24);
        ImGui::EndGroup();
        if (clicked) {   // asks for a name: the game gets its own folder
            m_newTemplate = i;
            std::snprintf(m_newName, sizeof(m_newName), "%s", t.id == "blank" ? T("My game") : Loc(t.name, t.nameEs).c_str());
            m_newProjectPopup = true;
        }
        ImGui::PopID();
        ++i;
    }
    ImGui::Spacing();
    ImGui::SeparatorText(T("Examples and loose levels"));
    auto scenes = ListAssets("scenes", {".scene.json"});
    for (auto& s : scenes) {
        if (ImGui::Button((std::string(ICON_FILE "  ") + fs::path(s).filename().string()).c_str())) { CloseProject(); OpenScene(s); m_showHub = false; }
        ImGui::SameLine();
    }
    ImGui::NewLine();
    ImGui::End();
}

// ----------------------------------------------------------------- library ---
static bool Contains(const std::string& hay, const std::string& needle) {
    if (needle.empty()) return true;
    std::string a = hay, b = needle;
    std::transform(a.begin(), a.end(), a.begin(), ::tolower);
    std::transform(b.begin(), b.end(), b.begin(), ::tolower);
    return a.find(b) != std::string::npos;
}

void Editor::DrawLibrary() {
    ImGui::Begin(WinName("Library").c_str());
    if (m_library.empty()) LoadLibrary();
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##libsearch", T("Search the library..."), m_librarySearch, sizeof(m_librarySearch));
    std::string search = m_librarySearch;
    // category column
    float catW = glm::clamp(ImGui::GetContentRegionAvail().x * 0.4f, 100.0f, 150.0f);
    ImGui::BeginChild("##cats", {catW, 0}, ImGuiChildFlags_Borders);
    for (int c = 0; c < (int)(sizeof(kCategories) / sizeof(kCategories[0])); ++c) {
        bool any = false;
        for (auto& it : m_library) if (it.category == kCategories[c]) { any = true; break; }
        if (!any && std::strcmp(kCategories[c], "My objects") != 0) continue;
        std::string label = std::string(kCategoryIcons[c]) + "  " + T(kCategories[c]);
        if (ImGui::Selectable(label.c_str(), m_libraryCategory == kCategories[c] && search.empty())) {
            m_libraryCategory = kCategories[c];
            m_librarySearch[0] = 0;
        }
    }
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("##items", {0, 0}, ImGuiChildFlags_Borders);
    float availW = ImGui::GetContentRegionAvail().x - 2.0f;
    int cols = std::max(1, (int)(availW / 84.0f));
    float cell = std::min(128.0f, availW / cols);
    int n = 0;
    bool es = CurrentLanguage() == Language::Spanish;
    for (size_t idx = 0; idx < m_library.size(); ++idx) {
        auto& it = m_library[idx];
        if (search.empty() ? it.category != m_libraryCategory : !(Contains(it.name, search) || Contains(it.nameEs, search))) continue;
        if (n % cols) ImGui::SameLine();
        ImGui::PushID((int)idx);
        ImGui::BeginGroup();
        ImVec2 p0 = ImGui::GetCursorScreenPos();
        const float cellH = cell + 20.0f;
        ImGui::InvisibleButton("##item", {cell - 8, cellH});
        bool hover = ImGui::IsItemHovered();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(p0, {p0.x + cell - 8, p0.y + cellH}, hover ? IM_COL32(60, 52, 44, 255) : IM_COL32(36, 36, 40, 255), 6.0f);
        if (hover) dl->AddRect(p0, {p0.x + cell - 8, p0.y + cellH}, ImGui::GetColorU32(kAccent), 6.0f, 0, 1.5f);
        auto& tex = m_thumbs[it.id];
        if (!tex) {
            fs::path f = fs::path("library") / "thumbs" / (it.id + ".png");
            if (fs::exists(fs::path(AssetRoot()) / f)) tex = Assets::GetTexture(f.generic_string());
        }
        float img = cell - 22;
        if (tex) dl->AddImageRounded((ImTextureID)(intptr_t)tex->Id(), {p0.x + 7, p0.y + 4}, {p0.x + 7 + img, p0.y + 4 + img}, {0, 1}, {1, 0},
                                     IM_COL32_WHITE, 5.0f);
        else {
            ImGui::PushFont(nullptr, 34.0f);
            const char* ic = IconByName(it.icon.c_str());
            ImVec2 ts = ImGui::CalcTextSize(ic);
            dl->AddText({p0.x + (cell - 8 - ts.x) * 0.5f, p0.y + 4 + (img - ts.y) * 0.5f}, ImGui::GetColorU32(kAccent), ic);
            ImGui::PopFont();
        }
        std::string label = es && !it.nameEs.empty() ? it.nameEs : it.name;
        {   // name under the picture: up to two centred lines
            float fs = ImGui::GetFontSize() * 0.86f, wrapW = cell - 14;
            ImFont* font = ImGui::GetFont();
            std::string lines[2];
            std::string rest = label;
            for (int li = 0; li < 2 && !rest.empty(); ++li) {
                const char* end = font->CalcWordWrapPosition(fs, rest.c_str(), rest.c_str() + rest.size(), wrapW);
                if (li == 1 || end >= rest.c_str() + rest.size()) end = rest.c_str() + rest.size();
                lines[li] = std::string(rest.c_str(), end);
                rest = std::string(end);
                while (!rest.empty() && rest[0] == ' ') rest.erase(0, 1);
            }
            dl->PushClipRect(p0, {p0.x + cell - 8, p0.y + cellH}, true);
            for (int li = 0; li < 2; ++li) {
                if (lines[li].empty()) continue;
                ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, lines[li].c_str());
                dl->AddText(font, fs, {p0.x + std::max(3.0f, (cell - 8 - ts.x) * 0.5f), p0.y + img + 6 + li * (fs + 1)}, IM_COL32(225, 225, 230, 255),
                            lines[li].c_str());
            }
            dl->PopClipRect();
        }
        ImGui::EndGroup();
        if (hover) {
            std::string tip = es && !it.tipEs.empty() ? it.tipEs : it.tip;
            ImGui::SetTooltip("%s%s%s\n\n%s", label.c_str(), tip.empty() ? "" : "\n", tip.c_str(),
                              T("Drag it into the world, or double-click to place it in front of the camera."));
        }
        if (m_state == State::Edit && ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID)) {
            int payload = (int)idx;
            ImGui::SetDragDropPayload("EMBER_LIB", &payload, sizeof(int));
            ImGui::Text("%s %s", IconByName(it.icon.c_str()), label.c_str());
            ImGui::EndDragDropSource();
        }
        if (hover && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && m_state == State::Edit) PlaceLibraryItem(it, {}, true);
        if (it.user && ImGui::BeginPopupContextItem("##ctx")) {
            if (ImGui::MenuItem(T("Remove from library"))) {
                fs::path file = fs::path(AssetRoot()) / "library" / "my_objects.json";
                json j = json::parse(ReadFile(file), nullptr, false);
                if (j.is_array()) {
                    json out = json::array();
                    for (auto& ji : j) if (ji.value("id", "") != it.id) out.push_back(ji);
                    std::ofstream(file) << out.dump(1);
                }
                LoadLibrary();
                ImGui::EndPopup();
                ImGui::PopID();
                break;
            }
            ImGui::EndPopup();
        }
        ImGui::PopID();
        ++n;
    }
    if (n == 0) {
        ImGui::TextWrapped("%s", m_libraryCategory == "My objects" && search.empty()
                                     ? T("Right-click any object in the scene and choose 'Save to library' to reuse it in any game.")
                                     : T("Nothing found."));
    }
    ImGui::EndChild();
    ImGui::End();
}

// Places a copy of a library item. `pos` is where it was dropped (or in front of the camera).
Entity Editor::PlaceLibraryItem(const LibraryItem& item, const glm::vec3& posIn, bool atCamera) {
    if (m_state != State::Edit) return {};
    Entity e = SceneSerializer::EntityFromString(*m_scene, item.entityJson);
    if (!e) return {};
    glm::vec3 pos = posIn;
    if (atCamera) {
        if (m_camera.mode2D || item.mode2D) pos = glm::vec3(glm::round(m_camera.center2D), 0.0f);
        else {
            pos = m_camera.position + m_camera.Forward() * 8.0f;
            glm::vec3 hit;
            if (MouseToWorld(m_viewportSize * 0.5f, hit) && glm::distance(hit, m_camera.position) < 60.0f) pos = hit;
        }
    }
    auto& tf = e.Transform();
    if (item.ground && !item.mode2D) {
        float g;
        if (m_scene->TerrainHeight(pos.x, pos.z, g) && pos.y < g + 0.5f) pos.y = g;
    }
    if (e.Has<GroundSnapComponent>()) {
        float g;
        if (m_scene->TerrainHeight(pos.x, pos.z, g)) pos.y = std::max(pos.y, g);
        pos.y += e.Get<GroundSnapComponent>().offset;
        e.Remove<GroundSnapComponent>();   // placed where it was dropped (also on roofs, platforms...)
    }
    if (e.Has<TerrainComponent>() || e.Has<WaterComponent>() && e.Get<WaterComponent>().ocean) pos = glm::vec3(0.0f);
    tf.position = pos;
    if (!m_camera.mode2D && !item.mode2D && !e.Has<TerrainComponent>()) {
        // face the camera (objects look toward -Z)
        glm::vec3 d = m_camera.position - pos;
        if (glm::length(glm::vec2(d.x, d.z)) > 0.1f && (e.Has<ScriptComponent>() || e.Has<ShapeComponent>()))
            tf.rotation.y = std::round(glm::degrees(std::atan2(-d.x, -d.z)) / 15.0f) * 15.0f + 180.0f;
    }
    Select(e);
    Snapshot();
    EMBER_INFO("%s: %s", T("Added"), Loc(item.name, item.nameEs).c_str());
    return e;
}

void Editor::SaveToLibrary(Entity e) {
    if (!e) return;
    fs::path dir = fs::path(AssetRoot()) / "library";
    fs::create_directories(dir);
    fs::path file = dir / "my_objects.json";
    json list = json::array();
    if (fs::exists(file)) { list = json::parse(ReadFile(file), nullptr, false); if (!list.is_array()) list = json::array(); }
    json ent = json::parse(SceneSerializer::EntityToString(e), nullptr, false);
    if (ent.is_discarded()) return;
    ent["transform"]["position"] = {0, 0, 0};
    std::string id = "my_" + std::to_string((long long)std::chrono::system_clock::now().time_since_epoch().count() % 1000000000LL);
    const char* icon = e.Has<ShapeComponent>() ? "building" : e.Has<ScriptComponent>() ? "person" : e.Has<ParticleEmitterComponent>() ? "fire" : "star";
    list.push_back({{"id", id}, {"name", {{"en", e.Name()}, {"es", e.Name()}}}, {"category", "My objects"}, {"icon", icon}, {"entity", ent},
                    {"ground", true}});
    std::ofstream(file) << list.dump(1);
    LoadLibrary();
    m_libraryCategory = "My objects";
    EMBER_INFO("%s '%s'", T("Saved to the library:"), e.Name().c_str());
}

// --------------------------------------------------------- thumbnails (tool) ---
// Renders every library item on a neutral stage and saves 128x128 PNGs (run once when the library changes).
int Editor::MakeLibraryThumbnails() {
    LoadLibrary();
    LoadTemplates();
    const int S = 192;
    Framebuffer fb(S, S);
    fs::path out = fs::path(AssetRoot()) / "library" / "thumbs";
    fs::create_directories(out);
    int made = 0;
    GraphicsSettings keep = Renderer::Settings();
    Renderer::Settings() = GraphicsSettings::Preset(2);
    Renderer::Settings().taa = false;
    Renderer::Settings().dof = false;
    Renderer::Settings().motionBlur = false;
    Renderer::Settings().viewDistance = 0.0f;
    for (auto& it : m_library) {
        if (it.category == "Models" || it.user) continue;
        Scene stage;
        stage.environment.dayNight = false;
        stage.environment.sunDirection = {-0.5f, -0.75f, -0.45f};
        stage.environment.drawSky = true;
        stage.environment.clouds = false;
        stage.environment.fogDensity = 0.0f;
        stage.environment.godRays = 0.0f;
        stage.environment.skyTop = {0.24f, 0.26f, 0.3f};
        stage.environment.skyHorizon = {0.42f, 0.44f, 0.48f};
        stage.environment.shadowDistance = 40.0f;
        Entity e = SceneSerializer::EntityFromString(stage, it.entityJson);
        if (!e) continue;
        e.Transform().position = glm::vec3(0.0f);
        if (e.Has<GroundSnapComponent>()) e.Remove<GroundSnapComponent>();
        stage.UpdateShapes();
        bool is2D = it.mode2D;
        glm::vec3 mn(-0.5f), mx(0.5f);
        if (auto* mr = e.TryGet<MeshRendererComponent>()) {
            if (Model* m = Assets::GetModel(mr->mesh)) {
                glm::mat4 M = e.Transform().Matrix();
                mn = glm::vec3(1e9f); mx = glm::vec3(-1e9f);
                for (int c = 0; c < 8; ++c) {
                    glm::vec3 p((c & 1) ? m->boundsMax.x : m->boundsMin.x, (c & 2) ? m->boundsMax.y : m->boundsMin.y, (c & 4) ? m->boundsMax.z : m->boundsMin.z);
                    glm::vec3 w = glm::vec3(M * glm::vec4(p, 1.0f));
                    mn = glm::min(mn, w); mx = glm::max(mx, w);
                }
            }
        } else if (e.Has<SpriteRendererComponent>()) {
            glm::vec3 s = e.Transform().scale;
            mn = -s * 0.5f; mx = s * 0.5f;
        } else if (e.Has<TerrainComponent>() || e.Has<WaterComponent>()) {
            mn = {-60, -5, -60}; mx = {60, 25, 60};
        }
        // floor under the object
        if (!is2D && !e.Has<TerrainComponent>()) {
            Entity floor = stage.CreateEntity("__floor");
            floor.Transform().position = {0, mn.y - 0.05f, 0};
            floor.Transform().scale = {200, 0.1f, 200};
            auto& fm = floor.Add<MeshRendererComponent>();
            fm.mesh = "Cube";
            fm.color = {0.36f, 0.37f, 0.4f, 1.0f};
        }
        if (e.Has<ParticleEmitterComponent>()) {   // let effects run a little
            stage.Start();
            for (int k = 0; k < 40; ++k) stage.Update(1.0f / 30.0f);
            mn = {-1.5f, -0.2f, -1.5f}; mx = {1.5f, 2.5f, 1.5f};
        }
        glm::vec3 center = (mn + mx) * 0.5f, ext = (mx - mn) * 0.5f;
        float radius = std::max(glm::length(ext), 0.3f);
        RenderCamera cam;
        if (is2D) {
            float h = std::max(ext.x, ext.y) * 1.25f;
            cam.position = center + glm::vec3(0, 0, 20);
            cam.view = glm::lookAt(cam.position, center, {0, 1, 0});
            cam.projection = glm::ortho(-h, h, -h, h, 0.1f, 100.0f);
            cam.orthographic = true;
            stage.environment.shadows = false;
        } else {
            glm::vec3 dir = glm::normalize(glm::vec3(0.75f, 0.55f, -1.0f));   // front three-quarter view (objects face -Z)
            float dist = radius / std::sin(glm::radians(17.0f));
            cam.position = center + dir * dist;
            cam.view = glm::lookAt(cam.position, center, {0, 1, 0});
            cam.projection = glm::perspective(glm::radians(34.0f), 1.0f, std::max(0.05f, dist - radius * 3.0f), dist + radius * 4.0f + 50.0f);
            cam.nearClip = std::max(0.05f, dist - radius * 3.0f);
            cam.farClip = dist + radius * 4.0f + 50.0f;
        }
        auto render = [&](std::vector<unsigned char>& px) {
            for (int pass = 0; pass < 3; ++pass) {   // a few frames so streaming / shadows settle
                if (!stage.Running()) stage.AnimatePreview(1.0f / 30.0f);
                fb.Bind();
                stage.Render(cam, S, S);
                Renderer::EndScene();
            }
            fb.Bind();
            px.resize(S * S * 3);
            glPixelStorei(GL_PACK_ALIGNMENT, 1);
            glReadPixels(0, 0, S, S, GL_RGB, GL_UNSIGNED_BYTE, px.data());
        };
        // Same shot without the object: if almost nothing changes (empty helpers, faint effects) the
        // Library shows the item's icon instead of a blank picture.
        std::vector<unsigned char> without, with;
        e.Get<TagComponent>().active = false;
        render(without);
        e.Get<TagComponent>().active = true;
        render(with);
        int changed = 0;
        for (int k = 0; k < S * S; ++k) {
            int d = std::abs(with[k * 3] - without[k * 3]) + std::abs(with[k * 3 + 1] - without[k * 3 + 1]) + std::abs(with[k * 3 + 2] - without[k * 3 + 2]);
            if (d > 60) ++changed;
        }
        fs::path file = out / (it.id + ".png");
        std::error_code ec;
        if (changed < S * S / 120) fs::remove(file, ec);
        else { FrameRecorder::SaveScreenshot(file.string(), S, S); ++made; }
        if (stage.Running()) stage.Stop();
    }
    Renderer::Settings() = keep;
    EMBER_INFO("Library thumbnails: %d written to %s", made, out.string().c_str());
    return made;
}

} // namespace editor
