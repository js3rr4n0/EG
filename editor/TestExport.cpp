// Test panel (play options + automatic checks with one-click fixes) and "Export game".
#include "Editor.h"
#include "Icons.h"
#include "Lang.h"

#include <imgui.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstring>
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
static bool CopyTree(const fs::path& from, const fs::path& to, std::string& err) {
    std::error_code ec;
    fs::create_directories(to, ec);
    for (auto& e : fs::recursive_directory_iterator(from, ec)) {
        fs::path rel = fs::relative(e.path(), from, ec);
        fs::path dst = to / rel;
        if (e.is_directory()) fs::create_directories(dst, ec);
        else if (e.is_regular_file()) {
            if (rel.generic_string().rfind("library/thumbs", 0) == 0) continue;   // editor-only
            fs::create_directories(dst.parent_path(), ec);
            fs::copy_file(e.path(), dst, fs::copy_options::overwrite_existing, ec);
            if (ec) { err = dst.string() + ": " + ec.message(); return false; }
        }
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
    std::string err;
    if (!CopyTree(AssetRoot(), out / "assets", err)) { message = err; return false; }
    std::string scene = m_scenePath;
    if (!m_projectDir.empty()) {   // the game's own levels and files go on top of the engine's
        for (auto& e : fs::directory_iterator(m_projectDir, ec)) {
            std::string n = e.path().filename().string();
            if (!e.is_directory() || n == "exports" || n.rfind(".", 0) == 0) continue;
            if (!CopyTree(e.path(), out / "assets" / n, err)) { message = err; return false; }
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
    message = std::string(T("Done! Your game is in:")) + "\n" + out.string() + "\n" + T("Share the whole folder; players double-click") + " " +
              dest.filename().string() + ".";
    EMBER_INFO("Exported '%s' to %s", name.c_str(), out.string().c_str());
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
    ImGui::Text("%s %s", T("Starts in level:"), m_scenePath.empty() ? T("(save the level first)") : m_scenePath.c_str());
    if (!m_exportMessage.empty()) { ImGui::Separator(); ImGui::TextWrapped("%s", m_exportMessage.c_str()); }
    ImGui::Separator();
    if (ImGui::Button((std::string(ICON_FILE_EXPORT "  ") + T("Export")).c_str(), {180, 30})) ExportGame(m_exportName, m_exportFolder, m_exportMessage);
    ImGui::SameLine();
    if (ImGui::Button(T("Close"), {120, 30})) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

} // namespace editor
