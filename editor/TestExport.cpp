// Test panel (play options + automatic checks with one-click fixes) and "Export game".
#include "Editor.h"
#include "Icons.h"
#include "Lang.h"

#include <imgui.h>
#include <nlohmann/json.hpp>

#include "ember/Zip.h"
#include <algorithm>
#include <cstring>
#include <functional>
#include <set>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace editor {

// ---------------------------------------------------------------------- checks ---
std::vector<Issue> Editor::Validate() {
    std::vector<Issue> out;
    Scene& s = *m_scene;
    auto add = [&](int sev, std::string text, Entity e = {}, std::function<void()> fix = nullptr, std::string fixLabel = "") {
        Issue i;
        i.severity = sev; i.text = std::move(text); i.entity = e ? e.ID() : 0; i.fix = std::move(fix); i.fixLabel = std::move(fixLabel);
        out.push_back(std::move(i));
    };
    Entity player = s.Player();
    bool anyVehiclePlayer = false;
    s.Each([&](Entity e) {
        if (auto* sc = e.TryGet<ScriptComponent>()) {
            for (auto& sl : sc->slots) if (sl.type == "Vehicle" && sl.params.num.count("playerStarts") && sl.params.num.at("playerStarts") > 0.5f) anyVehiclePlayer = true;
        }
    });
    if (!player && !anyVehiclePlayer)
        add(2, T("There is no player. Add a character from Library > Characters."), {}, [this] {
            for (auto& it : m_library) if (it.id == (m_camera.mode2D ? "sprite_player" : "hero")) { PlaceLibraryItem(it, {}, true); break; }
        }, T("Add a player"));
    if (player && !player.Has<SpriteRendererComponent>()) {   // something to stand on?
        Scene::RayHit hit;
        glm::vec3 p = player.Transform().position;
        if (!s.Raycast(p + glm::vec3(0, 0.5f, 0), {0, -1, 0}, 200.0f, hit, player))
            add(2, T("The player has nothing to stand on and would fall forever."), player, [this] {
                Entity g = m_scene->CreateEntity("Ground");
                glm::vec3 at = m_scene->Player() ? m_scene->Player().Transform().position : glm::vec3(0.0f);
                g.Transform().position = {at.x, at.y - 0.6f, at.z};
                g.Transform().scale = {200, 1, 200};
                auto& mr = g.Add<MeshRendererComponent>();
                mr.texture = "textures/nature/ground_grass_albedo.png";
                mr.normalMap = "textures/nature/ground_grass_normal.png";
                mr.triplanar = true;
                mr.triplanarScale = 0.3f;
                g.Add<RigidBodyComponent>().type = BodyType::Static;
                g.Add<BoxColliderComponent>();
                Snapshot();
            }, T("Add ground"));
    }
    if (!s.PrimaryCamera())
        add(2, T("There is no main camera, the game would show nothing."), {}, [this] {
            Entity c = m_scene->CreateEntity("Main Camera");
            auto& cam = c.Add<CameraComponent>();
            cam.orthographic = m_camera.mode2D;
            c.Transform().position = m_camera.position;
            c.Transform().rotation = {m_camera.pitch, -m_camera.yaw, 0};
            Snapshot();
        }, T("Add a camera"));
    int collectibles = 0;
    bool winRule = false, goal = false;
    std::vector<std::string> keysInScene, doorsNeed;
    s.Each([&](Entity e) {
        auto& tag = e.Get<TagComponent>();
        if (tag.tag == "__internal" || tag.name.rfind("__", 0) == 0) return;
        if (auto* sc = e.TryGet<ScriptComponent>()) {
            for (auto& sl : sc->slots) {
                auto text = [&](const char* k) { auto it = sl.params.text.find(k); return it == sl.params.text.end() ? std::string() : it->second; };
                if (sl.type == "Collectible" || sl.type == "Coin" || sl.type == "Relic") ++collectibles;
                if (sl.type == "Goal") goal = true;
                if (sl.type == "KeyItem") keysInScene.push_back(text("item").empty() ? "Gold key" : text("item"));
                if (sl.type == "Door" && !text("needsItem").empty()) doorsNeed.push_back(text("needsItem"));
                if ((sl.type == "Teleporter" || sl.type == "Spawner")) {
                    std::string target = text(sl.type == "Teleporter" ? "target" : "template");
                    if (target.empty() || !s.FindByName(target))
                        add(1, tag.name + ": " + T("choose the object it uses (Details > Behaviours)."), e);
                }
                if (sl.type == "Portal" && text("level").empty() && (text("destination").empty() || !s.FindByName(text("destination")))) {
                    uint64_t id = e.ID();
                    add(1, tag.name + ": " + T("this portal leads nowhere."), e, [this, id] {
                        Entity a = m_scene->FindByID(id);
                        if (!a) return;
                        Entity b = m_scene->Duplicate(a);   // the twin, 10 m to the side, and each one leads to the other
                        std::string an = a.Name(), bn = an + " (exit)";
                        b.Get<TagComponent>().name = bn;
                        float yaw = glm::radians(a.Transform().rotation.y);
                        b.Transform().position = a.Transform().position + glm::vec3(std::cos(yaw), 0.0f, -std::sin(yaw)) * 10.0f;
                        auto link = [](Entity e, const std::string& to) {
                            for (auto& sl2 : e.Get<ScriptComponent>().slots) if (sl2.type == "Portal") sl2.params.text["destination"] = to;
                        };
                        link(a, bn);
                        link(b, an);
                        Select(b);
                        Snapshot();
                    }, T("Make its twin portal"));
                }
                if (sl.type == "FollowRoute") {
                    std::string route = text("route").empty() ? "Route A" : text("route");
                    bool found = false;
                    s.Each([&](Entity o) { if (o.Name().rfind(route + " ", 0) == 0) found = true; });
                    if (!found) add(1, tag.name + ": " + T("no route points named") + " '" + route + " 1', '" + route + " 2'...", e);
                }
                if (!ScriptRegistry::Info(sl.type)) add(1, tag.name + ": " + T("unknown behaviour") + " '" + sl.type + "'", e);
            }
        }
        if (auto* rc = e.TryGet<RulesComponent>()) {
            for (auto& r : rc->rules) {
                for (auto& st : r.steps) if (st.action == RuleAction::Win) winRule = true;
                bool touch = r.trigger == RuleTrigger::PlayerTouches || r.trigger == RuleTrigger::AnythingTouches || r.trigger == RuleTrigger::PlayerLeaves;
                if (touch && !e.Has<BoxColliderComponent>() && !e.Has<SphereColliderComponent>() && !e.Has<ShapeComponent>())
                    add(1, tag.name + ": " + T("a rule waits for a touch but the object has no touch zone."), e,
                        [e]() mutable { auto& b = e.GetOrAdd<BoxColliderComponent>(); b.isTrigger = true; }, T("Add touch zone"));
                if (r.trigger == RuleTrigger::Dies && !e.Has<HealthComponent>())
                    add(1, tag.name + ": " + T("a rule waits for it to die but it has no health."), e, [e]() mutable { e.GetOrAdd<HealthComponent>(); }, T("Add health"));
                for (auto& st : r.steps)
                    if (st.target.rfind("name:", 0) == 0 && !s.FindByName(st.target.substr(5)))
                        add(1, tag.name + ": " + T("a rule uses an object that does not exist:") + " " + st.target.substr(5), e);
            }
        }
        if (e.Has<RigidBodyComponent>() && e.Get<RigidBodyComponent>().type == BodyType::Dynamic && !e.Has<BoxColliderComponent>() &&
            !e.Has<SphereColliderComponent>())
            add(1, tag.name + ": " + T("has physics but no collider, it will fall through the floor."), e,
                [e]() mutable { e.GetOrAdd<BoxColliderComponent>(); }, T("Add collider"));
        glm::vec3 p = e.Transform().position;
        float g;
        if (e.Has<ScriptComponent>() && s.TerrainHeight(p.x, p.z, g) && p.y < g - 1.0f && !e.Has<TerrainComponent>())
            add(1, tag.name + ": " + T("is under the ground."), e, [this, e]() mutable {
                float gg; auto& t = e.Transform(); if (m_scene->TerrainHeight(t.position.x, t.position.z, gg)) t.position.y = gg + 0.05f;
            }, T("Put on ground"));
    });
    for (auto& need : doorsNeed)
        if (std::find(keysInScene.begin(), keysInScene.end(), need) == keysInScene.end())
            add(1, std::string(T("A door needs the item")) + " '" + need + "' " + T("but no key in the level gives it."));
    if (collectibles > 0 && !winRule && !goal)
        add(0, T("There are collectibles but nothing happens when all are found. Tip: add a Goal or a rule 'When everything is collected -> Win'."));
    if (!winRule && !goal && player) add(0, T("No way to win yet (Goal object or a 'Win the game' rule). Fine for sandbox games."));
    if (s.EntityCount() > 4000) add(1, T("Very many objects: older PCs may slow down. Use shapes and the terrain's own trees where you can."));
    if (out.empty()) add(0, T("No problems found. Press Play to try it!"));
    return out;
}

// ------------------------------------------------------------------------ test ---
void Editor::DrawTest() {
    ImGui::Begin(WinName("Test").c_str());
    bool playing = m_state == State::Play;
    ImGui::PushStyleColor(ImGuiCol_Button, playing ? ImVec4(0.75f, 0.2f, 0.2f, 1) : ImVec4(0.18f, 0.55f, 0.28f, 1));
    if (ImGui::Button((std::string(playing ? ICON_STOP "  " : ICON_PLAY "  ") + T(playing ? "Stop" : "Play")).c_str(), {140, 34})) { if (playing) Stop(); else Play(); }
    ImGui::PopStyleColor();
    ImGui::SameLine();
    ImGui::BeginDisabled(!playing);
    if (ImGui::Button(m_scene->paused ? ICON_PLAY "  " : ICON_PAUSE "  ", {48, 34})) m_scene->paused = !m_scene->paused;
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("%s", T("Pause"));
    ImGui::SameLine();
    if (ImGui::Button(ICON_ROTATE_LEFT, {48, 34})) Restart();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("%s", T("Restart from the beginning"));
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginGroup();
    ImGui::Checkbox(T("Start where the editor camera is"), &m_playFromCamera);
    ImGui::Checkbox(T("Show the game HUD"), &m_testHud);
    ImGui::EndGroup();
    ImGui::SameLine(0, 30);
    ImGui::BeginGroup();
    if (ImGui::Checkbox(T("God mode (can't die)"), &m_godMode)) m_scene->game.godMode = m_godMode;
    ImGui::SetNextItemWidth(160);
    if (ImGui::SliderFloat(T("Game speed"), &m_timeScale, 0.1f, 2.0f, "x%.2f")) m_scene->timeScale = m_timeScale;
    ImGui::EndGroup();
    ImGui::SameLine(0, 30);
    ImGui::BeginGroup();
    if (ImGui::Checkbox(T("Simulate a weak PC"), &m_weakPc)) {
        if (m_weakPc) { m_savedSettings = Renderer::Settings(); Renderer::Settings() = GraphicsSettings::Preset(0); }
        else Renderer::Settings() = m_savedSettings;
        Renderer::ApplySettings();
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Low graphics preset, like a laptop with integrated graphics."));
    ImGui::Text("%.0f FPS  %.1f ms  %.0f MB", m_fps, m_frameMs, ProcessMemoryMB());
    ImGui::EndGroup();

    ImGui::SeparatorText(T("Checks"));
    if ((m_checkTimer -= ImGui::GetIO().DeltaTime) <= 0.0f && m_state == State::Edit) { m_issues = Validate(); m_checkTimer = 1.0f; }
    for (size_t i = 0; i < m_issues.size(); ++i) {
        auto& is = m_issues[i];
        ImGui::PushID((int)i);
        ImVec4 col = is.severity == 2 ? ImVec4(1, 0.4f, 0.35f, 1) : is.severity == 1 ? ImVec4(1, 0.78f, 0.3f, 1) : ImVec4(0.5f, 0.8f, 1, 1);
        ImGui::TextColored(col, "%s", is.severity == 2 ? ICON_CIRCLE_XMARK : is.severity == 1 ? ICON_TRIANGLE_EXCLAMATION : ICON_CIRCLE_INFO);
        ImGui::SameLine();
        ImGui::TextWrapped("%s", is.text.c_str());
        if (is.entity) {
            ImGui::SameLine();
            if (ImGui::SmallButton(T("Show"))) { Select(m_scene->FindByID(is.entity)); FocusSelected(); }
        }
        if (is.fix && m_state == State::Edit) {
            ImGui::SameLine();
            if (ImGui::SmallButton(is.fixLabel.empty() ? T("Fix") : is.fixLabel.c_str())) { is.fix(); Snapshot(); m_checkTimer = 0.0f; }
        }
        ImGui::PopID();
    }
    ImGui::End();
}

// ---------------------------------------------------------------------- export ---
// ------------------------------------------------- what a game uses (to leave the rest out) ---
// Every quoted name in the game's levels, scripts and settings that is a file in one of its folders, and what
// those files pull in: a level that sends you to another level, a script, a .gltf's .bin and pictures.
static void QuotedNames(const std::string& text, std::vector<std::string>& out) {
    for (size_t i = 0; i < text.size(); ++i) {
        char q = text[i];
        if (q != '"' && q != '\'') continue;
        std::string cur;
        size_t j = i + 1;
        for (; j < text.size() && text[j] != q && text[j] != '\n'; ++j) {
            if (text[j] == '\\' && j + 1 < text.size()) { cur += text[++j]; continue; }
            cur += text[j];
        }
        if (j < text.size() && text[j] == q) {
            size_t a = 0;   // "a.ogg;b.ogg" lists and "level.json#Door" arrivals
            while (a <= cur.size()) {
                size_t b = cur.find(';', a);
                std::string piece = cur.substr(a, b == std::string::npos ? std::string::npos : b - a);
                if (size_t h = piece.find('#'); h != std::string::npos) piece = piece.substr(0, h);
                while (!piece.empty() && std::isspace((unsigned char)piece.back())) piece.pop_back();
                while (!piece.empty() && std::isspace((unsigned char)piece.front())) piece.erase(piece.begin());
                if (piece.size() > 2 && piece.size() < 260 && piece.find(':') == std::string::npos) out.push_back(piece);
                if (b == std::string::npos) break;
                a = b + 1;
            }
        }
        i = j;
    }
}

static std::set<std::string> UsedFiles(const std::vector<fs::path>& roots, const std::vector<fs::path>& start) {
    std::set<std::string> used;
    std::vector<fs::path> todo = start;
    std::error_code ec;
    auto add = [&](const fs::path& f) {
        std::string k = fs::weakly_canonical(f, ec).string();
        if (!used.insert(k).second) return;
        std::string ext = f.extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
        if (ext == ".json" || ext == ".lua" || ext == ".gltf" || ext == ".mtl") todo.push_back(f);
        if (ext == ".obj") { fs::path m = f; m.replace_extension(".mtl"); if (fs::exists(m, ec)) todo.push_back(m), used.insert(fs::weakly_canonical(m, ec).string()); }
        if (ext == ".fbx")   // its pictures are found by name next to it
            for (auto& e : fs::directory_iterator(f.parent_path(), ec)) {
                std::string x = e.path().extension().string();
                std::transform(x.begin(), x.end(), x.begin(), ::tolower);
                if (x == ".png" || x == ".jpg" || x == ".jpeg" || x == ".tga") used.insert(fs::weakly_canonical(e.path(), ec).string());
            }
    };
    for (auto& s : start) used.insert(fs::weakly_canonical(s, ec).string());
    std::vector<std::string> names;
    while (!todo.empty()) {
        fs::path f = todo.back();
        todo.pop_back();
        std::ifstream in(f, std::ios::binary);
        std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        names.clear();
        QuotedNames(text, names);
        for (auto& n : names) {
            std::vector<fs::path> where;
            for (auto& r : roots) where.push_back(r / fs::u8path(n));
            where.push_back(f.parent_path() / fs::u8path(n));   // a .gltf's own files sit beside it
            for (auto& w : where) {
                if (fs::is_regular_file(w, ec)) { add(w); break; }
                if (fs::is_directory(w, ec) && n.find('/') != std::string::npos) {   // "music/forest": a folder of tracks
                    for (auto& e : fs::recursive_directory_iterator(w, ec)) if (e.is_regular_file(ec)) add(e.path());
                    break;
                }
            }
        }
    }
    return used;
}

static bool CopyTreeIf(const fs::path& from, const fs::path& to, const std::function<bool(const std::string&, const fs::path&)>& keep,
                       std::string& err, uintmax_t& bytes, int& files) {
    std::error_code ec;
    for (auto& e : fs::recursive_directory_iterator(from, ec)) {
        if (!e.is_regular_file()) continue;
        std::string rel = fs::relative(e.path(), from, ec).generic_string();
        if (!keep(rel, e.path())) continue;
        fs::path dst = to / fs::u8path(rel);
        fs::create_directories(dst.parent_path(), ec);
        fs::copy_file(e.path(), dst, fs::copy_options::overwrite_existing, ec);
        if (ec) { err = dst.string() + ": " + ec.message(); return false; }
        bytes += e.file_size(ec);
        ++files;
    }
    return true;
}

bool Editor::ExportGame(const std::string& name, const std::string& folder, std::string& message) {
    if (m_state == State::Play) Stop();
    if (m_scenePath.empty()) { message = T("Save the level first (File > Save)."); return false; }
    SaveScene();
    std::string clean;
    for (char c : name) clean += (std::isalnum((unsigned char)c) || c == ' ' || c == '-' || c == '_') ? c : '_';
    if (clean.empty()) clean = "My Game";
    fs::path out = !folder.empty() ? fs::path(folder)
                   : !m_projectDir.empty() ? fs::path(m_projectDir) / "exports" / clean
                                           : fs::path(GetExecutableDir()) / "exports" / clean;
    std::error_code ec;
    if (fs::exists(out / "game.json", ec)) fs::remove_all(out / "assets", ec);   // an older export: start clean
    fs::create_directories(out, ec);
    if (ec) { message = ec.message(); return false; }
    fs::path exeDir = GetExecutableDir();
#ifdef _WIN32
    fs::path player = exeDir / "ember_player.exe";
    fs::path dest = out / (clean + ".exe");
#else
    fs::path player = exeDir / "ember_player";
    fs::path dest = out / clean;
#endif
    if (!fs::exists(player)) { message = std::string(T("The game runtime was not found next to the editor:")) + " " + player.string(); return false; }
    fs::copy_file(player, dest, fs::copy_options::overwrite_existing, ec);
    if (ec) { message = ec.message(); return false; }
#ifndef _WIN32
    fs::permissions(dest, fs::perms::owner_exec | fs::perms::group_exec | fs::perms::others_exec, fs::perm_options::add, ec);
#endif
    for (auto& extra : {"ffmpeg.exe", "tools"})   // optional helpers shipped with the editor
        if (fs::exists(exeDir / extra) && fs::is_regular_file(exeDir / extra)) fs::copy_file(exeDir / extra, out / extra, fs::copy_options::overwrite_existing, ec);
    // what the game mentions, starting from its levels, scripts and settings
    std::vector<fs::path> roots, start;
    if (!m_projectDir.empty()) {
        roots.push_back(m_projectDir);
        start.push_back(fs::path(m_projectDir) / "project.json");
        for (auto& e : fs::recursive_directory_iterator(fs::path(m_projectDir) / "levels", ec))
            if (e.is_regular_file() && e.path().filename().string()[0] != '_') start.push_back(e.path());
    } else start.push_back(fs::path(m_scenePath).is_absolute() ? fs::path(m_scenePath) : fs::path(AssetRoot()) / m_scenePath);
    roots.push_back(AssetRoot());
    std::set<std::string> used = UsedFiles(roots, start);
    auto isUsed = [&](const fs::path& f) { return used.count(fs::weakly_canonical(f, ec).string()) > 0; };
    uintmax_t bytes = 0, skipped = 0;
    int files = 0;
    std::string err;
    // the engine's own files: all of them, but only the levels, templates and library pictures the game names
    auto engineKeep = [&](const std::string& rel, const fs::path& f) {
        if (rel.rfind("library/thumbs", 0) == 0 || rel.rfind("saves/", 0) == 0) return false;   // editor-only, a tester's saves
        if (!m_exportUsedOnly) return true;
        for (const char* opt : {"templates/", "scenes/", "library/"})
            if (rel.rfind(opt, 0) == 0 && !isUsed(f)) { skipped += fs::file_size(f, ec); return false; }
        return true;
    };
    if (!CopyTreeIf(AssetRoot(), out / "assets", engineKeep, err, bytes, files)) { message = err; return false; }
    std::string scene = m_scenePath;
    if (!m_projectDir.empty()) {   // the game's own levels and files go on top of the engine's
        auto projectKeep = [&](const std::string& rel, const fs::path& f) {
            std::string top = rel.substr(0, rel.find('/'));
            if (top == "exports" || top.rfind(".", 0) == 0 || top == "saves") return false;
            if (rel.find('/') == std::string::npos) {   // loose files at the top: credits and licences travel with the game
                std::string x = f.extension().string();
                return x == ".txt" || x == ".md" || rel == "project.json";
            }
            if (!m_exportUsedOnly) return true;
            if (top == "levels" && f.filename().string()[0] != '_') return true;
            if (isUsed(f)) return true;
            skipped += fs::file_size(f, ec);
            return false;
        };
        if (!CopyTreeIf(m_projectDir, out / "assets", projectKeep, err, bytes, files)) { message = err; return false; }
        for (auto& e : fs::directory_iterator(m_projectDir, ec)) {   // credits next to the program too
            std::string x = e.path().extension().string();
            if (e.is_regular_file() && (x == ".txt" || x == ".md")) fs::copy_file(e.path(), out / e.path().filename(), fs::copy_options::overwrite_existing, ec);
        }
        scene = m_projectStart.empty() ? m_scenePath : m_projectStart;
    }
    if (fs::path(scene).is_absolute()) {   // games open levels from their own assets folder
        fs::path rel = fs::relative(fs::path(scene), fs::absolute(AssetRoot()), ec);
        if (!ec && !rel.empty() && rel.begin()->string() != "..") scene = rel.generic_string();
        else {
            fs::create_directories(out / "assets" / "scenes", ec);
            fs::copy_file(scene, out / "assets" / "scenes" / fs::path(scene).filename(), fs::copy_options::overwrite_existing, ec);
            scene = "scenes/" + fs::path(scene).filename().generic_string();
        }
    }
    json game = {{"name", name}, {"scene", scene}, {"engine", "Ember " + std::string(kVersion)}};
    std::ofstream(out / "game.json") << game.dump(2);
    char size[160];
    std::snprintf(size, sizeof(size), "%d %s, %.0f MB", files, T("files"), bytes / 1048576.0);
    message = std::string(T("Done! Your game is in:")) + "\n" + out.string() + "\n(" + size + ")";
    if (m_exportUsedOnly && skipped > 0) {
        char s2[120];
        std::snprintf(s2, sizeof(s2), "%.0f MB", skipped / 1048576.0);
        message += std::string("\n") + T("Left out because the game never uses them:") + " " + s2;
    }
    if (m_exportZip) {
        fs::path zip = out.parent_path() / (clean + ".zip");
        std::string zerr;
        if (WriteZip(zip.string(), ZipFolderEntries(out.string(), clean), zerr))
            message += std::string("\n\n") + T("One file to share:") + "\n" + zip.string() + "\n(" +
                       std::to_string((long long)(fs::file_size(zip, ec) / 1048576)) + " MB)";
        else message += std::string("\n\n") + T("The .zip could not be made:") + " " + zerr;
    }
    message += std::string("\n") + T("Share the whole folder; players double-click") + " " + dest.filename().string() + ".";
    EMBER_INFO("Exported '%s' to %s (%d files, %.0f MB)", name.c_str(), out.string().c_str(), files, bytes / 1048576.0);
    return true;
}

void Editor::DrawExport() {
    if (m_exportPopup) { ImGui::OpenPopup(WinName("Export game").c_str()); m_exportPopup = false; m_exportMessage.clear(); }
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, {0.5f, 0.5f});
    if (!ImGui::BeginPopupModal(WinName("Export game").c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    ImGui::TextWrapped("%s", T("Creates a folder with your game ready to play: the game program, the levels and all the assets."));
    ImGui::SetNextItemWidth(380);
    ImGui::InputText(T("Game name"), m_exportName, sizeof(m_exportName));
    ImGui::SetNextItemWidth(380);
    ImGui::InputTextWithHint(T("Folder"), T("(empty = exports/<name> next to the editor)"), m_exportFolder, sizeof(m_exportFolder));
    ImGui::Text("%s %s", T("Starts in level:"), m_scenePath.empty() ? T("(save the level first)") : (m_projectDir.empty() ? m_scenePath : m_projectStart).c_str());
    ImGui::Checkbox(T("Only the files the game uses"), &m_exportUsedOnly);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Leaves out models, sounds and pictures that no level or script mentions. The game is smaller to share."));
    ImGui::Checkbox(T("Also make a .zip (one file to share)"), &m_exportZip);
    if (!m_exportMessage.empty()) { ImGui::Separator(); ImGui::TextWrapped("%s", m_exportMessage.c_str()); }
    ImGui::Separator();
    if (ImGui::Button((std::string(ICON_FILE_EXPORT "  ") + T("Export")).c_str(), {180, 30})) ExportGame(m_exportName, m_exportFolder, m_exportMessage);
    ImGui::SameLine();
    if (ImGui::Button(T("Close"), {120, 30})) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

} // namespace editor
