// Ease of use: the search box that does anything (Ctrl+K) and the "getting started" card for first-time users.
//   Type "car", "lluvia", "save", "night", "story", the name of an object in your level... and press Enter.
#include "Editor.h"
#include "Icons.h"
#include "Lang.h"

#include <imgui.h>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>

namespace editor {

namespace {
struct Command {
    std::string label, hint, icon;
    std::function<void()> run;
};

std::string Lower(std::string s) {
    for (auto& c : s) c = (char)std::tolower((unsigned char)c);
    // fold the accents people may or may not type
    static const std::string accents = "\xc3\xa1a\xc3\xa9e\xc3\xado\xc3\xb3o\xc3\xbau\xc3\xb1n";   // á->a é->e í->i ó->o ú->u ñ->n (UTF-8)
    for (size_t k = 0; k + 2 < accents.size(); k += 3) {
        std::string from = accents.substr(k, 2), to = accents.substr(k + 2, 1);
        if (from == "\xc3\xad") to = "i";
        for (size_t p = s.find(from); p != std::string::npos; p = s.find(from, p)) s.replace(p, 2, to);
    }
    return s;
}

// every word typed must appear somewhere in the label or its hint
int Score(const std::string& query, const std::string& text) {
    std::string t = Lower(text);
    int score = 0;
    size_t start = 0;
    std::string q = Lower(query);
    while (start < q.size()) {
        size_t end = q.find(' ', start);
        std::string w = q.substr(start, end == std::string::npos ? std::string::npos : end - start);
        start = end == std::string::npos ? q.size() : end + 1;
        if (w.empty()) continue;
        size_t at = t.find(w);
        if (at == std::string::npos) return -1;
        score += at == 0 ? 3 : (t[at - 1] == ' ' ? 2 : 1);
    }
    return score;
}

std::string PrefsPath() { return "editor_prefs.json"; }
}   // namespace

void Editor::LoadPrefs() {
    std::ifstream f(PrefsPath());
    std::string s((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    m_gettingStartedDone = s.find("\"gettingStarted\": false") != std::string::npos;
}

void Editor::SavePrefs() {
    std::ofstream f(PrefsPath());
    f << "{\n  \"gettingStarted\": " << (m_gettingStartedDone ? "false" : "true") << "\n}\n";
}

void Editor::DrawCommandPalette() {
    if (ImGui::IsKeyPressed(ImGuiKey_K) && ImGui::GetIO().KeyCtrl) { m_paletteOpen = true; m_paletteQuery[0] = 0; m_paletteSel = 0; }
    if (!m_paletteOpen) return;
    // what can be done, built fresh each time (it is cheap and always up to date)
    std::vector<Command> cmds;
    auto add = [&](std::string label, std::string hint, const char* icon, std::function<void()> run) { cmds.push_back({label, hint, icon, run}); };
    bool playing = m_state == State::Play;
    add(playing ? T("Stop playing") : T("Play the game"), "play test jugar probar", ICON_PLAY, [this, playing] { playing ? Stop() : Play(); });
    add(T("Save"), "save guardar", ICON_FLOPPY_DISK, [this] { SaveScene(); });
    add(T("Undo"), "undo deshacer", ICON_ROTATE_LEFT, [this] { Undo(); });
    add(T("Redo"), "redo rehacer", ICON_ROTATE_RIGHT, [this] { Redo(); });
    add(T("New game"), "new game project nuevo juego", ICON_PLUS, [this] { m_newProjectPopup = true; });
    add(T("Export game"), "export exe share exportar compartir", ICON_FILE_EXPORT, [this] { m_exportPopup = true; });
    add(T("Photo mode (path tracing)"), "photo picture foto imagen", ICON_CAMERA_RETRO, [this] { m_photoMode = true; });
    add(T("Switch the editor view between 2D and 3D"), "2d 3d view vista", ICON_CUBE, [this] { m_camera.mode2D = !m_camera.mode2D; });
    add(T("Start screen"), "hub templates start plantillas inicio", ICON_HOUSE, [this] { m_showHub = true; });
    for (const char* win : {"Library", "Details", "World", "Game", "Game data", "Story", "Textures", "Modeler", "Animation", "Test", "Level"})
        add(std::string(T("Open")) + ": " + T(win), std::string("window panel ventana ") + win, ICON_LIST,
            [this, win] { m_focusQueue.push_back(win); });
    const char* weathers[] = {"Clear", "Cloudy", "Rain", "Storm", "Fog", "Snow"};
    for (int i = 0; i < 6; ++i)
        add(std::string(T("Weather")) + ": " + T(weathers[i]), std::string("weather clima ") + weathers[i], ICON_CLOUD_SUN_RAIN,
            [this, i] { m_scene->environment.weather = i; Snapshot(); });
    {
        const auto& styles = ArtStyleNames();
        for (int i = 0; i < (int)styles.size(); ++i)
            add(std::string(T("Art style")) + ": " + T(styles[i]), std::string("style estilo look filter filtro shader ") + styles[i], ICON_PALETTE,
                [this, i] { m_scene->environment.style = i; Snapshot(); });
    }
    struct TimeOfDay { const char* name; float h; };
    for (auto [name, h] : {TimeOfDay{"Morning", 8.0f}, TimeOfDay{"Noon", 12.5f}, TimeOfDay{"Sunset", 18.3f}, TimeOfDay{"Night", 22.5f}})
        add(std::string(T("Time of day")) + ": " + T(name), std::string("time hora dia ") + name, ICON_SUN,
            [this, h = h] { m_scene->environment.timeOfDay = h; Snapshot(); });
    bool es = CurrentLanguage() == Language::Spanish;
    for (auto& it : m_library)
        add(std::string(T("Add")) + ": " + (es && !it.nameEs.empty() ? it.nameEs : it.name), it.name + " " + it.nameEs + " " + it.category + " add agregar",
            ICON_PLUS, [this, &it] { PlaceLibraryItem(it, {}, true); });
    m_scene->Each([&](Entity e) {
        std::string n = e.Name();
        if (n.rfind("__", 0) == 0 || e.Get<TagComponent>().tag == "__internal") return;
        uint64_t id = e.ID();
        add(std::string(T("Go to")) + ": " + n, "select find buscar ir " + n, ICON_CROSSHAIRS, [this, id] {
            if (Entity x = m_scene->FindByID(id)) { Select(x); FocusSelected(); }
        });
    });
    // filter and rank
    std::vector<std::pair<int, int>> hits;   // score, index
    std::string q = m_paletteQuery;
    for (int i = 0; i < (int)cmds.size(); ++i) {
        int s = q.empty() ? (i < 12 ? 100 - i : -1) : Score(q, cmds[i].label + " " + cmds[i].hint);
        if (s >= 0) hits.push_back({s, i});
    }
    std::stable_sort(hits.begin(), hits.end(), [](auto& a, auto& b) { return a.first > b.first; });
    if (hits.size() > 12) hits.resize(12);
    m_paletteSel = std::clamp(m_paletteSel, 0, std::max(0, (int)hits.size() - 1));

    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos({io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.18f}, ImGuiCond_Always, {0.5f, 0.0f});
    ImGui::SetNextWindowSize({std::min(640.0f, io.DisplaySize.x * 0.9f), 0});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {14, 14});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10.0f);
    ImGui::Begin("##palette", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize);
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(-1);
    ImGui::PushFont(nullptr, 20.0f);
    ImGui::InputTextWithHint("##q", T("Search: add a car, rain, save, night, the name of an object..."), m_paletteQuery, sizeof(m_paletteQuery));
    ImGui::PopFont();
    if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) ++m_paletteSel;
    if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) --m_paletteSel;
    m_paletteSel = std::clamp(m_paletteSel, 0, std::max(0, (int)hits.size() - 1));
    int run = -1;
    if (ImGui::IsKeyPressed(ImGuiKey_Enter) && !hits.empty()) run = hits[m_paletteSel].second;
    ImGui::Spacing();
    for (int k = 0; k < (int)hits.size(); ++k) {
        auto& c = cmds[hits[k].second];
        std::string row = c.icon + "   " + c.label + "##pal" + std::to_string(k);
        if (ImGui::Selectable(row.c_str(), k == m_paletteSel, 0, {0, 26})) run = hits[k].second;
        if (ImGui::IsItemHovered() && io.MouseDelta.x * io.MouseDelta.x + io.MouseDelta.y * io.MouseDelta.y > 0.0f) m_paletteSel = k;
    }
    if (hits.empty()) ImGui::TextDisabled("%s", T("Nothing found. Try other words (English or Spanish)."));
    ImGui::Separator();
    ImGui::TextDisabled("%s", T("Enter  do it      Up / Down  choose      Esc  close"));
    bool close = ImGui::IsKeyPressed(ImGuiKey_Escape) || (!ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !ImGui::IsWindowAppearing());
    ImGui::End();
    ImGui::PopStyleVar(2);
    if (run >= 0) { m_paletteOpen = false; cmds[run].run(); }
    if (close) m_paletteOpen = false;
}

// A small card for people who just opened the editor: four steps, ticked as they do them.
void Editor::DrawGettingStarted(ImVec2 viewportMin, ImVec2 viewportMax) {
    if (m_gettingStartedDone || m_state != State::Edit || m_showHub) return;
    size_t count = 0;
    m_scene->Each([&](Entity) { ++count; });
    if (m_gsEntities == 0) m_gsEntities = count;
    if (count > m_gsEntities) m_gsAdded = true;
    if (m_selectedId != 0 && m_dirty) m_gsChanged = true;
    bool steps[4] = {m_gsAdded, m_gsChanged, m_gsPlayed, m_gsSaved};
    const char* text[4] = {T("Drag something from the Library into the world"), T("Select it and change it in Details"),
                           T("Press Play to try your game"), T("Save (Ctrl+S): your game has its own folder")};
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float w = 360.0f, h = 30.0f + 4 * 26.0f + 34.0f;
    ImVec2 a(viewportMax.x - w - 14, viewportMax.y - h - 14), b(viewportMax.x - 14, viewportMax.y - 14);
    if (a.x < viewportMin.x || a.y < viewportMin.y) return;
    dl->AddRectFilled(a, b, IM_COL32(18, 20, 26, 235), 8.0f);
    dl->AddRect(a, b, IM_COL32(240, 160, 60, 200), 8.0f, 0, 1.5f);
    dl->AddText({a.x + 14, a.y + 10}, IM_COL32(240, 170, 70, 255), (std::string(ICON_FLAG_CHECKERED "  ") + T("Getting started")).c_str());
    for (int i = 0; i < 4; ++i) {
        ImVec2 p(a.x + 14, a.y + 36 + i * 26.0f);
        dl->AddText(p, steps[i] ? IM_COL32(110, 210, 120, 255) : IM_COL32(150, 150, 150, 255), steps[i] ? ICON_SQUARE_CHECK : ICON_SQUARE);
        dl->AddText({p.x + 24, p.y}, steps[i] ? IM_COL32(150, 160, 150, 255) : IM_COL32(230, 230, 230, 255), text[i]);
    }
    ImGui::SetCursorScreenPos({a.x + 14, b.y - 30});
    if (ImGui::SmallButton((std::string(ICON_MAGNIFYING_GLASS "  ") + T("Search anything: Ctrl+K")).c_str())) { m_paletteOpen = true; m_paletteQuery[0] = 0; }
    ImGui::SameLine();
    ImGui::SetCursorScreenPos({b.x - 80, b.y - 30});
    bool all = steps[0] && steps[1] && steps[2] && steps[3];
    if (ImGui::SmallButton(all ? T("Done!") : T("Hide"))) { m_gettingStartedDone = true; SavePrefs(); }
}

} // namespace editor
