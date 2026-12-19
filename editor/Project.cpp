// Game projects: every game lives in its own folder.
//   <folder>/project.json      name, first level, engine version
//   <folder>/levels/           the game's levels (*.scene.json)
//   <folder>/models, textures, sounds/   the game's own files (they win over the engine's assets)
//   <folder>/exports/          finished games made with File > Export game
//   <folder>/thumbnail.png     picture shown on the start screen
#include "Editor.h"
#include "Icons.h"
#include "Lang.h"

#include <glad/gl.h>
#include <imgui.h>
#include <nlohmann/json.hpp>
#include <stb_image_write.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace editor {
using namespace ember;
using json = nlohmann::json;
namespace fs = std::filesystem;

static std::string Slurp(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

std::string DefaultProjectsDir() {
    const char* home = std::getenv(
#ifdef _WIN32
        "USERPROFILE"
#else
        "HOME"
#endif
    );
    fs::path base = home ? fs::path(home) : fs::path(GetExecutableDir());
#ifdef _WIN32
    if (fs::exists(base / "Documents")) base /= "Documents";
#endif
    return (base / "Ember Projects").string();
}

static fs::path RecentFile() { return fs::path(GetExecutableDir()) / "editor_projects.json"; }

static std::string SafeFolderName(const std::string& name) {
    std::string out;
    for (char c : name) {
        unsigned char u = (unsigned char)c;
        if (std::isalnum(u) || c == ' ' || c == '-' || c == '_' || u >= 0x80) out += c;
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out.empty() ? std::string("My game") : out;
}

void Editor::ScanProjects() {
    m_projects.clear();
    std::vector<std::string> folders;
    std::error_code ec;
    fs::path base = DefaultProjectsDir();
    if (fs::exists(base, ec))
        for (auto& e : fs::directory_iterator(base, ec))
            if (e.is_directory() && fs::exists(e.path() / "project.json")) folders.push_back(e.path().string());
    json recent = json::parse(Slurp(RecentFile()), nullptr, false);
    if (recent.is_array())
        for (auto& r : recent)
            if (r.is_string() && fs::exists(fs::path(r.get<std::string>()) / "project.json", ec)) folders.push_back(r.get<std::string>());
    for (auto& f : folders) {
        std::string canon = fs::weakly_canonical(f, ec).string();
        if (std::any_of(m_projects.begin(), m_projects.end(), [&](const ProjectInfo& p) { return p.folder == canon; })) continue;
        json pj = json::parse(Slurp(fs::path(f) / "project.json"), nullptr, false);
        if (!pj.is_object()) continue;
        ProjectInfo p;
        p.folder = canon;
        p.name = pj.value("name", fs::path(f).filename().string());
        p.startLevel = pj.value("startLevel", "levels/main.scene.json");
        auto t = fs::last_write_time(fs::path(f) / "project.json", ec);
        p.modified = ec ? 0 : (long long)t.time_since_epoch().count();
        m_projects.push_back(std::move(p));
    }
    std::sort(m_projects.begin(), m_projects.end(), [](const ProjectInfo& a, const ProjectInfo& b) { return a.modified > b.modified; });
}

static void RememberProject(const std::string& folder) {
    json recent = json::parse(Slurp(RecentFile()), nullptr, false);
    if (!recent.is_array()) recent = json::array();
    json out = json::array({folder});
    for (auto& r : recent)
        if (r.is_string() && r.get<std::string>() != folder && out.size() < 30) out.push_back(r);
    std::ofstream(RecentFile()) << out.dump(1);
}

bool Editor::CreateProject(const std::string& name, const std::string& parent, const TemplateInfo* tpl) {
    std::error_code ec;
    fs::path dir = fs::path(parent.empty() ? DefaultProjectsDir() : parent) / SafeFolderName(name);
    for (int n = 2; fs::exists(dir / "project.json", ec); ++n)   // never overwrite another game
        dir = fs::path(parent.empty() ? DefaultProjectsDir() : parent) / (SafeFolderName(name) + " " + std::to_string(n));
    for (const char* sub : {"levels", "models", "textures", "sounds", "exports"}) fs::create_directories(dir / sub, ec);
    if (ec) { EMBER_ERROR("Could not create the project folder %s", dir.string().c_str()); return false; }
    std::string level = Slurp(tpl ? fs::path(AssetPath(tpl->scene)) : fs::path(AssetPath("templates/blank/scene.json")));
    json lj = json::parse(level, nullptr, false);
    if (lj.is_object()) { lj["name"] = name; level = lj.dump(1); }
    std::ofstream(dir / "levels" / "main.scene.json") << level;
    json pj = {{"name", name}, {"startLevel", "levels/main.scene.json"}, {"engine", std::string("Ember ") + kVersion},
               {"template", tpl ? tpl->id : "blank"}};
    std::ofstream(dir / "project.json") << pj.dump(1);
    std::ofstream(dir / "README.txt") << "Ember project.\nlevels/   your levels\nmodels/, textures/, sounds/   your own files (glb, fbx, png, wav, mp3...)\n"
                                         "exports/  finished games (File > Export game)\nOpen this folder from the Ember Editor start screen.\n";
    if (tpl && !tpl->thumbnail.empty()) fs::copy_file(AssetPath(tpl->thumbnail), dir / "thumbnail.png", fs::copy_options::overwrite_existing, ec);
    return OpenProject(dir.string());
}

bool Editor::OpenProject(const std::string& folder) {
    std::error_code ec;
    json pj = json::parse(Slurp(fs::path(folder) / "project.json"), nullptr, false);
    if (!pj.is_object()) { EMBER_ERROR("%s: %s", T("Not an Ember project folder"), folder.c_str()); return false; }
    if (m_state == State::Play) Stop();
    m_projectDir = fs::weakly_canonical(folder, ec).string();
    m_projectName = pj.value("name", fs::path(folder).filename().string());
    m_projectStart = pj.value("startLevel", "levels/main.scene.json");
    SetProjectRoot(m_projectDir);
    RememberProject(m_projectDir);
    OpenScene(m_projectStart);
    std::snprintf(m_pathBuf, sizeof(m_pathBuf), "levels/level2.scene.json");
    std::snprintf(m_exportName, sizeof(m_exportName), "%s", m_projectName.c_str());
    m_showHub = false;
    SetTitle();
    EMBER_INFO("%s %s", T("Project opened:"), m_projectDir.c_str());
    return true;
}

void Editor::SaveProjectFiles() {
    if (m_projectDir.empty()) return;
    std::error_code ec;
    fs::path pf = fs::path(m_projectDir) / "project.json";
    json pj = json::parse(Slurp(pf), nullptr, false);
    if (!pj.is_object()) pj = json::object();
    pj["name"] = m_projectName;
    pj["startLevel"] = m_projectStart;
    pj["engine"] = std::string("Ember ") + kVersion;
    std::ofstream(pf) << pj.dump(1);
    // small picture of the viewport for the start screen
    int w = m_viewportFb->Width(), h = m_viewportFb->Height();
    if (w < 16 || h < 16) return;
    std::vector<unsigned char> px((size_t)w * h * 3);
    m_viewportFb->Bind();
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    Framebuffer::BindDefault(m_window.Width(), m_window.Height());
    int tw = 480, th = 270;
    std::vector<unsigned char> out((size_t)tw * th * 3);
    float scale = std::max((float)tw / w, (float)th / h);   // cover, centred
    float ox = (w * scale - tw) * 0.5f, oy = (h * scale - th) * 0.5f;
    for (int y = 0; y < th; ++y)
        for (int x = 0; x < tw; ++x) {
            int sx = std::clamp((int)((x + ox) / scale), 0, w - 1), sy = std::clamp((int)((y + oy) / scale), 0, h - 1);
            for (int c = 0; c < 3; ++c) out[((size_t)(th - 1 - y) * tw + x) * 3 + c] = px[((size_t)sy * w + sx) * 3 + c];
        }
    stbi_write_png((fs::path(m_projectDir) / "thumbnail.png").string().c_str(), tw, th, 3, out.data(), tw * 3);
    m_thumbs.erase("proj:" + m_projectDir);
}

void Editor::CloseProject() {
    m_projectDir.clear();
    m_projectName.clear();
    SetProjectRoot("");
}

// "New game" dialog: name + where; the template is copied into the new folder.
void Editor::DrawNewProjectPopup() {
    if (m_newProjectPopup) {
        ImGui::OpenPopup(WinName("New game").c_str());
        m_newProjectPopup = false;
        if (!m_newFolder[0]) std::snprintf(m_newFolder, sizeof(m_newFolder), "%s", DefaultProjectsDir().c_str());
    }
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, {0.5f, 0.5f});
    if (!ImGui::BeginPopupModal(WinName("New game").c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    const TemplateInfo* t = m_newTemplate >= 0 && m_newTemplate < (int)m_templates.size() ? &m_templates[m_newTemplate] : nullptr;
    if (t) {
        auto& tex = m_thumbs["tpl:" + t->id];
        if (!tex && !t->thumbnail.empty()) tex = Assets::GetTexture(t->thumbnail);
        if (tex) ImGui::Image((ImTextureID)(intptr_t)tex->Id(), {320, 180}, {0, 1}, {1, 0});
        ImGui::SameLine();
        ImGui::BeginGroup();
        ImGui::PushFont(m_fontBig, 22.0f);
        ImGui::TextUnformatted(Loc(t->name, t->nameEs).c_str());
        ImGui::PopFont();
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 300);
        ImGui::TextDisabled("%s", Loc(t->description, t->descriptionEs).c_str());
        ImGui::PopTextWrapPos();
        ImGui::EndGroup();
    }
    ImGui::Spacing();
    ImGui::TextUnformatted(T("Name of your game"));
    ImGui::SetNextItemWidth(640);
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::InputText("##pname", m_newName, sizeof(m_newName));
    ImGui::TextUnformatted(T("Saved in this folder (one folder per game)"));
    ImGui::SetNextItemWidth(640);
    ImGui::InputText("##pfolder", m_newFolder, sizeof(m_newFolder));
    ImGui::TextDisabled("%s: %s", T("Your game will be in"), (fs::path(m_newFolder) / SafeFolderName(m_newName)).string().c_str());
    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.55f, 0.28f, 1));
    if (ImGui::Button((std::string(ICON_FOLDER_PLUS "  ") + T("Create")).c_str(), {200, 34})) {
        if (CreateProject(m_newName, m_newFolder, t)) ImGui::CloseCurrentPopup();
    }
    ImGui::PopStyleColor();
    ImGui::SameLine();
    if (t && ImGui::Button(T("Just try it (don't save)"), {220, 34})) {
        CloseProject();
        OpenTemplate(*t);
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button(T("Cancel"), {120, 34})) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

// Start-screen section listing the saved games (cards with their picture).
void Editor::DrawProjectCards() {
    ImGui::SeparatorText(T("Your games"));
    if (m_projects.empty()) ImGui::TextDisabled("%s", T("Your games will appear here. Each one is saved in its own folder."));
    float cardW = 240.0f, cardH = 176.0f, gap = 14.0f;
    int cols = std::max(1, (int)((ImGui::GetContentRegionAvail().x + gap) / (cardW + gap)));
    int i = 0;
    std::string open;
    for (auto& p : m_projects) {
        if (i % cols) ImGui::SameLine(0, gap);
        ImGui::PushID(p.folder.c_str());
        ImVec2 p0 = ImGui::GetCursorScreenPos();
        bool clicked = ImGui::InvisibleButton("##proj", {cardW, cardH});
        bool hover = ImGui::IsItemHovered();
        if (hover) ImGui::SetTooltip("%s", p.folder.c_str());
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(p0, {p0.x + cardW, p0.y + cardH}, hover ? IM_COL32(48, 44, 40, 255) : IM_COL32(32, 32, 35, 255), 8.0f);
        dl->AddRect(p0, {p0.x + cardW, p0.y + cardH}, hover ? ImGui::GetColorU32(kAccent) : IM_COL32(70, 70, 76, 255), 8.0f, 0, hover ? 2.0f : 1.0f);
        auto& tex = m_thumbs["proj:" + p.folder];
        if (!tex) {
            fs::path tp = fs::path(p.folder) / "thumbnail.png";
            if (fs::exists(tp)) tex = Texture::Load(tp.string());
        }
        float imgH = cardW * 9.0f / 16.0f - 6.0f;
        if (tex) dl->AddImageRounded((ImTextureID)(intptr_t)tex->Id(), {p0.x + 5, p0.y + 5}, {p0.x + cardW - 5, p0.y + 5 + imgH}, {0, 1}, {1, 0}, IM_COL32_WHITE, 6.0f);
        else dl->AddRectFilled({p0.x + 5, p0.y + 5}, {p0.x + cardW - 5, p0.y + 5 + imgH}, IM_COL32(24, 24, 26, 255), 6.0f);
        dl->AddText({p0.x + 10, p0.y + imgH + 12}, IM_COL32(245, 235, 220, 255), (std::string(ICON_FOLDER "  ") + p.name).c_str());
        ImGui::PopID();
        if (clicked) open = p.folder;
        ++i;
    }
    if (!open.empty()) OpenProject(open);
    DrawSampleCards();
    ImGui::Spacing();
    ImGui::TextUnformatted(T("Open a game folder:"));
    ImGui::SameLine();
    ImGui::SetNextItemWidth(460);
    ImGui::InputTextWithHint("##openpath", T("Paste the folder path here"), m_openPath, sizeof(m_openPath));
    ImGui::SameLine();
    if (ImGui::Button((std::string(ICON_FOLDER_OPEN "  ") + T("Open")).c_str())) OpenProject(m_openPath);
}

// ------------------------------------------------------------ complete example games ---
// Finished games shipped next to the editor (samples/<name>/project.json). Opening one makes your own copy,
// so you can change everything and the original stays as it was.
static fs::path SamplesDir() {
    std::error_code ec;
    fs::path a = fs::weakly_canonical(fs::path(AssetRoot()) / ".." / "samples", ec);
    if (fs::is_directory(a, ec)) return a;
    return fs::path(GetExecutableDir()) / "samples";
}

void Editor::DrawSampleCards() {
    std::error_code ec;
    fs::path dir = SamplesDir();
    if (!fs::is_directory(dir, ec)) return;
    std::vector<fs::path> games;
    for (auto& e : fs::directory_iterator(dir, ec))
        if (e.is_directory() && fs::exists(e.path() / "project.json", ec)) games.push_back(e.path());
    if (games.empty()) return;
    std::sort(games.begin(), games.end());
    ImGui::Spacing();
    ImGui::SeparatorText(T("Complete example games"));
    std::string open;
    for (auto& g : games) {
        json pj = json::parse(Slurp(g / "project.json"), nullptr, false);
        if (!pj.is_object()) continue;
        auto loc = [&](const char* key) {
            if (!pj.contains(key)) return std::string();
            if (pj[key].is_string()) return pj[key].get<std::string>();
            return Loc(pj[key].value("en", ""), pj[key].value("es", pj[key].value("en", "")));
        };
        std::string name = pj.value("name", g.filename().string());
        ImGui::PushID(g.string().c_str());
        float w = std::min(ImGui::GetContentRegionAvail().x, 980.0f), h = 230.0f;
        ImVec2 p0 = ImGui::GetCursorScreenPos();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(p0, {p0.x + w, p0.y + h}, IM_COL32(34, 31, 29, 255), 10.0f);
        dl->AddRect(p0, {p0.x + w, p0.y + h}, IM_COL32(110, 90, 60, 255), 10.0f, 0, 1.5f);
        auto& tex = m_thumbs["sample:" + g.string()];
        if (!tex && fs::exists(g / "thumbnail.png", ec)) tex = Texture::Load((g / "thumbnail.png").string());
        float iw = (h - 16) * 16.0f / 9.0f;
        if (tex) dl->AddImageRounded((ImTextureID)(intptr_t)tex->Id(), {p0.x + 8, p0.y + 8}, {p0.x + 8 + iw, p0.y + h - 8}, {0, 1}, {1, 0}, IM_COL32_WHITE, 8.0f);
        ImGui::SetCursorScreenPos({p0.x + iw + 26, p0.y + 14});
        ImGui::BeginGroup();
        ImGui::PushFont(m_fontBig, 24.0f);
        ImGui::TextColored(kAccent, "%s", name.c_str());
        ImGui::PopFont();
        std::string len = loc("length");
        if (!len.empty()) ImGui::TextDisabled("%s  %s", ICON_CLOCK, len.c_str());
        ImGui::PushTextWrapPos(p0.x + w - 18 - ImGui::GetWindowPos().x);
        ImGui::TextWrapped("%s", loc("description").c_str());
        ImGui::PopTextWrapPos();
        ImGui::Spacing();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.55f, 0.32f, 0.12f, 1));
        if (ImGui::Button((std::string(ICON_PEN "  ") + T("Open my own copy to change it")).c_str(), {0, 34})) open = g.string();
        ImGui::PopStyleColor();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Copies the whole game into your games folder. The original is never changed."));
        ImGui::EndGroup();
        ImGui::SetCursorScreenPos({p0.x, p0.y + h + 10});
        ImGui::Dummy({w, 0});
        ImGui::PopID();
    }
    if (!open.empty()) OpenSample(open);
}

bool Editor::OpenSample(const std::string& folder) {
    std::error_code ec;
    json pj = json::parse(Slurp(fs::path(folder) / "project.json"), nullptr, false);
    std::string name = pj.is_object() ? pj.value("name", fs::path(folder).filename().string()) : fs::path(folder).filename().string();
    fs::path base = DefaultProjectsDir();
    fs::path dir = base / SafeFolderName(name);
    for (int n = 2; fs::exists(dir, ec); ++n) dir = base / (SafeFolderName(name) + " " + std::to_string(n));   // never over another copy
    fs::create_directories(dir, ec);
    fs::copy(folder, dir, fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
    if (ec) { EMBER_ERROR("%s %s: %s", T("Could not copy the example to"), dir.string().c_str(), ec.message().c_str()); return false; }
    fs::remove_all(dir / "saves", ec);
    EMBER_INFO("%s %s", T("Your copy of the example is in"), dir.string().c_str());
    m_projectsScanned = false;
    return OpenProject(dir.string());
}

} // namespace editor
