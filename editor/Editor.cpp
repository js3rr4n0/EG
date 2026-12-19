#include "Editor.h"
#include "Icons.h"
#include "Lang.h"

#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <ImGuizmo.h>

#include <glad/gl.h>
#include <GLFW/glfw3.h>
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtx/matrix_decompose.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <chrono>
#include <ember/ui/SettingsMenu.h>

namespace fs = std::filesystem;

namespace editor {

// ======================================================== helpers ===========
const ImVec4 kAccent{1.0f, 0.55f, 0.18f, 1.0f};

std::string WinName(const char* english) { return std::string(T(english)) + "###" + english; }

bool IconButton(const char* icon, const char* tip, bool active, const ImVec2& size) {
    if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.85f, 0.45f, 0.15f, 1.0f));
    bool pressed = ImGui::Button(icon, size);
    if (active) ImGui::PopStyleColor();
    if (tip && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tip);
    return pressed;
}

static void ApplyTheme() {
    ImGuiStyle& s = ImGui::GetStyle();
    ImGui::StyleColorsDark();
    s.WindowRounding = 4.0f;
    s.FrameRounding = 3.0f;
    s.GrabRounding = 3.0f;
    s.TabRounding = 3.0f;
    s.FramePadding = {6, 4};
    s.ItemSpacing = {8, 5};
    s.WindowBorderSize = 0.0f;
    ImVec4* c = s.Colors;
    c[ImGuiCol_WindowBg] = {0.11f, 0.11f, 0.12f, 1.0f};
    c[ImGuiCol_ChildBg] = {0.11f, 0.11f, 0.12f, 1.0f};
    c[ImGuiCol_PopupBg] = {0.13f, 0.13f, 0.14f, 0.98f};
    c[ImGuiCol_Header] = {0.22f, 0.22f, 0.24f, 1.0f};
    c[ImGuiCol_HeaderHovered] = {0.30f, 0.30f, 0.33f, 1.0f};
    c[ImGuiCol_HeaderActive] = {0.85f, 0.45f, 0.15f, 0.8f};
    c[ImGuiCol_Button] = {0.20f, 0.20f, 0.22f, 1.0f};
    c[ImGuiCol_ButtonHovered] = {0.30f, 0.30f, 0.33f, 1.0f};
    c[ImGuiCol_ButtonActive] = {0.85f, 0.45f, 0.15f, 1.0f};
    c[ImGuiCol_FrameBg] = {0.17f, 0.17f, 0.19f, 1.0f};
    c[ImGuiCol_FrameBgHovered] = {0.23f, 0.23f, 0.26f, 1.0f};
    c[ImGuiCol_FrameBgActive] = {0.28f, 0.28f, 0.31f, 1.0f};
    c[ImGuiCol_Tab] = {0.14f, 0.14f, 0.15f, 1.0f};
    c[ImGuiCol_TabHovered] = {0.85f, 0.45f, 0.15f, 0.8f};
    c[ImGuiCol_TabSelected] = {0.22f, 0.22f, 0.24f, 1.0f};
    c[ImGuiCol_TabSelectedOverline] = kAccent;
    c[ImGuiCol_TabDimmed] = {0.12f, 0.12f, 0.13f, 1.0f};
    c[ImGuiCol_TabDimmedSelected] = {0.18f, 0.18f, 0.2f, 1.0f};
    c[ImGuiCol_TitleBg] = {0.09f, 0.09f, 0.1f, 1.0f};
    c[ImGuiCol_TitleBgActive] = {0.09f, 0.09f, 0.1f, 1.0f};
    c[ImGuiCol_MenuBarBg] = {0.09f, 0.09f, 0.1f, 1.0f};
    c[ImGuiCol_CheckMark] = kAccent;
    c[ImGuiCol_SliderGrab] = kAccent;
    c[ImGuiCol_SliderGrabActive] = {1.0f, 0.65f, 0.3f, 1.0f};
    c[ImGuiCol_DockingPreview] = {1.0f, 0.55f, 0.18f, 0.5f};
    c[ImGuiCol_SeparatorHovered] = kAccent;
    c[ImGuiCol_SeparatorActive] = kAccent;
    c[ImGuiCol_ResizeGrip] = {0, 0, 0, 0};
}

// Coloured X/Y/Z vector control, Unity/Unreal style.
bool Vec3Control(const char* label, glm::vec3& v, float reset, float speed) {
    bool changed = false;
    ImGui::PushID(label);
    ImGui::Columns(2, nullptr, false);
    ImGui::SetColumnWidth(0, 96.0f);
    ImGui::TextUnformatted(label);
    ImGui::NextColumn();
    float w = (ImGui::GetContentRegionAvail().x - 3 * 22.0f) / 3.0f;
    const char* axes[3] = {"X", "Y", "Z"};
    const ImVec4 cols[3] = {{0.75f, 0.2f, 0.2f, 1}, {0.25f, 0.65f, 0.25f, 1}, {0.2f, 0.4f, 0.85f, 1}};
    for (int i = 0; i < 3; ++i) {
        ImGui::PushStyleColor(ImGuiCol_Button, cols[i]);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(cols[i].x + 0.1f, cols[i].y + 0.1f, cols[i].z + 0.1f, 1));
        if (ImGui::Button(axes[i], {20, 0})) { v[i] = reset; changed = true; }
        ImGui::PopStyleColor(2);
        ImGui::SameLine(0, 2);
        ImGui::SetNextItemWidth(w);
        changed |= ImGui::DragFloat((std::string("##") + axes[i]).c_str(), &v[i], speed, 0, 0, "%.2f");
        if (i < 2) ImGui::SameLine(0, 4);
    }
    ImGui::Columns(1);
    ImGui::PopID();
    return changed;
}

std::vector<std::string> ListAssets(const std::string& sub, std::initializer_list<const char*> exts) {
    std::vector<std::string> out;
    // the open game's own files first, then the engine's
    std::vector<std::string> roots;
    if (!ProjectRoot().empty()) roots.push_back(ProjectRoot());
    roots.push_back(AssetRoot());
    for (auto& root : roots) {
        std::error_code ec;
        fs::path dir = fs::path(root) / sub;
        if (!fs::exists(dir, ec)) continue;
        for (auto& e : fs::recursive_directory_iterator(dir, ec)) {
            if (!e.is_regular_file()) continue;
            std::string name = e.path().filename().string();
            for (auto* ext : exts)
                if (name.size() >= std::strlen(ext) && name.compare(name.size() - std::strlen(ext), std::strlen(ext), ext) == 0) {
                    std::string rel = fs::relative(e.path(), root).generic_string();
                    if (std::find(out.begin(), out.end(), rel) == out.end()) out.push_back(rel);
                }
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

// Combo listing asset files, also accepts drag & drop from the Content Browser.
bool AssetCombo(const char* label, std::string& value, const std::vector<std::string>& options) {
    bool changed = false;
    if (ImGui::BeginCombo(label, value.empty() ? T("(none)") : value.c_str())) {
        if (ImGui::Selectable(T("(none)"), value.empty())) { value.clear(); changed = true; }
        for (auto& o : options)
            if (ImGui::Selectable(o.c_str(), o == value)) { value = o; changed = true; }
        ImGui::EndCombo();
    }
    if (ImGui::BeginDragDropTarget()) {
        if (auto* p = ImGui::AcceptDragDropPayload("EMBER_ASSET")) { value = (const char*)p->Data; changed = true; }
        ImGui::EndDragDropTarget();
    }
    return changed;
}

// ===================================================== EditorCamera =========
glm::vec3 EditorCamera::Forward() const {
    float y = glm::radians(yaw), p = glm::radians(pitch);
    return glm::normalize(glm::vec3(std::sin(y) * std::cos(p), std::sin(p), -std::cos(y) * std::cos(p)));
}

RenderCamera EditorCamera::Build(float aspect) const {
    RenderCamera rc;
    if (mode2D) {
        float h = orthoSize * 0.5f, w = h * aspect;
        rc.position = glm::vec3(center2D, 50.0f);
        rc.view = glm::lookAt(rc.position, glm::vec3(center2D, 0.0f), glm::vec3(0, 1, 0));
        rc.projection = glm::ortho(-w, w, -h, h, 0.1f, 500.0f);
        rc.orthographic = true;
    } else {
        rc.position = position;
        rc.view = glm::lookAt(position, position + Forward(), glm::vec3(0, 1, 0));
        rc.projection = glm::perspective(glm::radians(fov), aspect, 0.1f, 4000.0f);
        rc.nearClip = 0.1f;
        rc.farClip = 4000.0f;
    }
    return rc;
}

// =========================================================== Editor =========
Editor::Editor(Window& window, std::string startScene) : m_window(window) {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable | ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = "ember_editor_v33.ini";
    LoadPrefs();
    float xs = 1.0f, ys = 1.0f;
    glfwGetWindowContentScale(window.Native(), &xs, &ys);
    ApplyTheme();
    // Fonts: Roboto for text with Font Awesome icons merged in, Montserrat for titles
    {
        std::string roboto = AssetPath("fonts/Roboto.ttf"), icons = AssetPath("fonts/FontAwesome-Solid.ttf");
        std::string title = AssetPath("fonts/Montserrat.ttf");
        if (fs::exists(roboto)) {
            m_fontUI = io.Fonts->AddFontFromFileTTF(roboto.c_str(), 15.0f);
            if (fs::exists(icons)) {
                ImFontConfig cfg;
                cfg.MergeMode = true;
                cfg.GlyphMinAdvanceX = 15.0f;
                cfg.GlyphOffset = {0.0f, 1.0f};
                io.Fonts->AddFontFromFileTTF(icons.c_str(), 13.0f, &cfg);
            }
        } else m_fontUI = io.Fonts->AddFontDefault();
        m_fontBig = fs::exists(title) ? io.Fonts->AddFontFromFileTTF(title.c_str(), 30.0f) : m_fontUI;
        if (m_fontBig != m_fontUI && fs::exists(icons)) {   // icons in titles too
            ImFontConfig cfg;
            cfg.MergeMode = true;
            cfg.GlyphOffset = {0.0f, 2.0f};
            io.Fonts->AddFontFromFileTTF(icons.c_str(), 26.0f, &cfg);
        }
        m_fontHudText = fs::exists(roboto) ? io.Fonts->AddFontFromFileTTF(roboto.c_str(), 18.0f) : m_fontUI;
        m_fontHudTitle = m_fontBig;
        m_hud.text = m_fontHudText;
        m_hud.title = m_fontHudTitle;
    }
    ImGui::GetStyle().FontSizeBase = 15.0f;
    ImGui::GetStyle().FontScaleDpi = xs;
    ImGui::GetStyle().ScaleAllSizes(xs);
    m_firstLayout = !fs::exists(io.IniFilename);
    ImGui_ImplGlfw_InitForOpenGL(window.Native(), true);
    ImGui_ImplOpenGL3_Init("#version 330");

    m_viewportFb = std::make_unique<Framebuffer>(1280, 720);
    m_scene = std::make_unique<Scene>();
    {   // language: remembered between sessions
        std::string lang;
        if (ReadTextFile("editor_language.txt", lang) && lang.rfind("es", 0) == 0) CurrentLanguage() = Language::Spanish;
    }
    LoadLibrary();
    LoadTemplates();
    if (startScene.empty() || !SceneSerializer::Load(*m_scene, startScene)) NewScene();
    else m_scenePath = startScene;
    if (m_scene->FindByName("Player")) Select(m_scene->FindByName("Player"));
    CameraFromScene();
    Snapshot();
    SetTitle();
}

Editor::~Editor() {
    if (m_state == State::Play) Stop();
    m_scene.reset();
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
}

void Editor::Run() {
    float last = m_window.Time();
    int frame = 0;
    if (showHubAtStart) m_showHub = true;
    if (!autoSelect.empty())
        if (Entity e = m_scene->FindByName(autoSelect)) { Select(e); FocusSelected(); }
    while (!m_window.ShouldClose()) {
        m_window.PollEvents();
        Input::NewFrame();
        float now = m_window.Time();
        float dt = autoFrames > 0 ? 1.0f / 60.0f : now - last;
        last = now;
        if (autoPlay && frame == 2) Play();
        if (frame == 3 && !autoFocus.empty()) m_focusQueue.push_back(autoFocus);   // waits until the window exists
        if (frame == 2 && autoPhoto) m_photoMode = true;
        if (frame == 4 && !autoSearch.empty()) { m_paletteOpen = true; std::snprintf(m_paletteQuery, sizeof(m_paletteQuery), "%s", autoSearch.c_str()); }
        if (frame == 4 && autoTestDrive && Selected()) { StartTestDrive(Selected()); m_td.forceSpeed = m_td.walkSpeed; m_td.view = 2; }
        Frame(dt);
        ++frame;
        if (autoFrames > 0 && frame >= autoFrames) {
            if (!screenshotPath.empty()) {
                int w = m_window.Width(), h = m_window.Height();
                std::vector<unsigned char> px(w * h * 3);
                glPixelStorei(GL_PACK_ALIGNMENT, 1);
                glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
                std::ofstream f(screenshotPath, std::ios::binary);
                f << "P6\n" << w << " " << h << "\n255\n";
                for (int y = h - 1; y >= 0; --y) f.write((const char*)&px[y * w * 3], w * 3);
            }
            EMBER_INFO("Editor self-test: %d frames, %.1f MB", frame, ProcessMemoryMB());
            break;
        }
        m_window.SwapBuffers();
    }
}

void Editor::Frame(float dt) {
    // the game's own texts: in the game's language while testing, in the editor's language otherwise (HUD previews)
    ui::ApplyControls(Renderer::Settings());
    if (m_scene) {   // the game's own fonts (3.7)
        m_hud.text = ui::GameFont(m_scene->hud.font, m_fontHudText);
        m_hud.title = ui::GameFont(m_scene->hud.titleFont, m_fontHudTitle);
    }
    if (m_scene) m_scene->UseLanguage(m_scene->Running() ? m_scene->gameLanguage : (CurrentLanguage() == Language::Spanish ? "es" : "en"));
    m_lastStats = Stats();
    Stats() = {};
    m_fpsAccum += dt; ++m_fpsFrames;
    ui::RecordFrameTime(dt * 1000.0f);
    if (m_fpsAccum >= 0.5f) { m_fps = m_fpsFrames / m_fpsAccum; m_frameMs = 1000.0f * m_fpsAccum / m_fpsFrames; m_fpsAccum = 0; m_fpsFrames = 0; }

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    ImGuizmo::BeginFrame();

    HandleShortcuts();
    DrawDockspace();
    if (m_pendingFocus.empty() && !m_focusQueue.empty()) {   // one per frame, once the windows exist
        if (ImGui::FindWindowByName(WinName(m_focusQueue.front().c_str()).c_str())) { m_pendingFocus = m_focusQueue.front(); m_focusQueue.erase(m_focusQueue.begin()); }
    }
    if (!m_pendingFocus.empty()) { ImGui::SetWindowFocus(WinName(m_pendingFocus.c_str()).c_str()); m_pendingFocus.clear(); }
    DrawViewport(dt);
    DrawLibrary();
    DrawHierarchy();
    DrawDetails();
    DrawWorld();
    DrawGame();
    DrawTest();
    DrawContentBrowser();
    DrawConsole();
    DrawStats();
    DrawGraphics();
    DrawAnimation();
    DrawCinematics();
    DrawStory();
    DrawTextureCreator();
    DrawGameData();
    DrawModeler();
    DrawPopups();
    DrawCommandPalette();
    DrawExport();
    DrawHub();
    DrawNewProjectPopup();
    RecordStep();
    TrackEdits();

    ImGui::Render();
    Framebuffer::BindDefault(m_window.Width(), m_window.Height());
    glClearColor(0.08f, 0.08f, 0.09f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

void Editor::SetTitle() {
    std::string name = m_scenePath.empty() ? std::string(T("Untitled")) + " (" + m_scene->name + ")" : fs::path(m_scenePath).filename().string();
    if (!m_projectName.empty()) name = m_projectName + " - " + name;
    m_window.SetTitle("Ember Editor 3 - " + name + (m_dirty ? " *" : "") + (m_state == State::Play ? std::string("  [") + T("PLAYING") + "]" : ""));
}

void Editor::CameraFromScene() {
    Entity cam = m_scene->PrimaryCamera();
    if (!cam) return;
    auto& c = cam.Get<CameraComponent>();
    m_camera.mode2D = c.orthographic;
    auto& t = cam.Transform();
    if (c.orthographic) { m_camera.center2D = glm::vec2(t.position); m_camera.orthoSize = c.orthoSize * 1.4f; return; }
    m_camera.position = t.position + glm::vec3(0, 1.5f, 0);
    m_camera.yaw = -t.rotation.y;
    m_camera.pitch = t.rotation.x - 6.0f;
}

Entity Editor::Selected() { return m_selectedId ? m_scene->FindByID(m_selectedId) : Entity(); }
void Editor::Select(Entity e) { m_selectedId = e ? e.ID() : 0; }

// ------------------------------------------------------------ shortcuts ----
void Editor::HandleShortcuts() {
    ImGuiIO& io = ImGui::GetIO();
    bool ctrl = io.KeyCtrl || io.KeySuper;
    if (ctrl && ImGui::IsKeyPressed(ImGuiKey_S, false)) SaveScene();
    if (ctrl && ImGui::IsKeyPressed(ImGuiKey_N, false)) NewScene();
    if (ctrl && ImGui::IsKeyPressed(ImGuiKey_O, false)) m_openScenePopup = true;
    if (ctrl && ImGui::IsKeyPressed(ImGuiKey_P, false)) { if (m_state == State::Edit) Play(); else Stop(); }
    if (m_state == State::Play) {
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !m_viewportFocused) Stop();
        return;
    }
    if (io.WantTextInput) return;
    if (ctrl && ImGui::IsKeyPressed(ImGuiKey_Z, false)) { if (io.KeyShift) Redo(); else Undo(); }
    if (ctrl && ImGui::IsKeyPressed(ImGuiKey_Y, false)) Redo();
    if (ctrl && ImGui::IsKeyPressed(ImGuiKey_D, false)) DuplicateSelected();
    if (ImGui::IsKeyPressed(ImGuiKey_Delete, false)) DeleteSelected();
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Right) && !ctrl) {
        if (ImGui::IsKeyPressed(ImGuiKey_W, false)) m_gizmoOp = ToolMove;
        if (ImGui::IsKeyPressed(ImGuiKey_E, false)) m_gizmoOp = ToolRotate;
        if (ImGui::IsKeyPressed(ImGuiKey_R, false)) m_gizmoOp = ToolScale;
        if (ImGui::IsKeyPressed(ImGuiKey_B, false) && m_scene->Terrain()) m_gizmoOp = ToolSculpt;
        if (ImGui::IsKeyPressed(ImGuiKey_F, false)) FocusSelected();
        if (ImGui::IsKeyPressed(ImGuiKey_F1, false)) m_helpPopup = true;
    }
}

// ------------------------------------------------------------- dockspace ----
void Editor::DrawDockspace() {
    ImGuiViewport* vp = ImGui::GetMainViewport();
    DrawMenuBar();
    float toolbarH = ImGui::GetFrameHeight() + 10.0f;
    // Toolbar strip under the menu bar
    ImGui::SetNextWindowPos({vp->WorkPos.x, vp->WorkPos.y});
    ImGui::SetNextWindowSize({vp->WorkSize.x, toolbarH});
    ImGuiWindowFlags tf = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoDocking |
                          ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollWithMouse;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {8, 5});
    ImGui::Begin("##Toolbar", nullptr, tf);
    ImGui::PopStyleVar();
    DrawToolbar();
    ImGui::End();

    ImGui::SetNextWindowPos({vp->WorkPos.x, vp->WorkPos.y + toolbarH});
    ImGui::SetNextWindowSize({vp->WorkSize.x, vp->WorkSize.y - toolbarH});
    ImGui::SetNextWindowViewport(vp->ID);
    ImGuiWindowFlags hf = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoDocking |
                          ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_NoSavedSettings;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
    ImGui::Begin("##DockHost", nullptr, hf);
    ImGui::PopStyleVar();
    ImGuiID id = ImGui::GetID("EmberDock");
    if (m_firstLayout) {
        m_firstLayout = false;
        ImGui::DockBuilderRemoveNode(id);
        ImGui::DockBuilderAddNode(id, ImGuiDockNodeFlags_DockSpace);
        ImGui::DockBuilderSetNodeSize(id, {vp->WorkSize.x, vp->WorkSize.y - toolbarH});
        ImGuiID center = id;
        ImGuiID left = ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, 0.22f, nullptr, &center);
        ImGuiID right = ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, 0.3f, nullptr, &center);
        ImGuiID bottom = ImGui::DockBuilderSplitNode(center, ImGuiDir_Down, 0.26f, nullptr, &center);
        ImGuiID leftBottom = ImGui::DockBuilderSplitNode(left, ImGuiDir_Down, 0.4f, nullptr, &left);
        ImGui::DockBuilderDockWindow(WinName("Story").c_str(), center);
        ImGui::DockBuilderDockWindow(WinName("Textures").c_str(), center);
        ImGui::DockBuilderDockWindow(WinName("Modeler").c_str(), center);
        ImGui::DockBuilderDockWindow(WinName("Viewport").c_str(), center);
        ImGui::DockBuilderDockWindow(WinName("Library").c_str(), left);
        ImGui::DockBuilderDockWindow(WinName("Scene").c_str(), leftBottom);
        ImGui::DockBuilderDockWindow(WinName("Details").c_str(), right);
        ImGui::DockBuilderDockWindow(WinName("World").c_str(), right);
        ImGui::DockBuilderDockWindow(WinName("Game").c_str(), right);
        ImGui::DockBuilderDockWindow(WinName("Game data").c_str(), right);
        ImGui::DockBuilderDockWindow(WinName("Graphics").c_str(), right);
        ImGui::DockBuilderDockWindow(WinName("Test").c_str(), bottom);
        ImGui::DockBuilderDockWindow(WinName("Content").c_str(), bottom);
        ImGui::DockBuilderDockWindow(WinName("Console").c_str(), bottom);
        ImGui::DockBuilderDockWindow(WinName("Animation").c_str(), bottom);
        ImGui::DockBuilderDockWindow(WinName("Cinematics").c_str(), bottom);
        ImGui::DockBuilderDockWindow(WinName("Stats").c_str(), bottom);
        ImGui::DockBuilderFinish(id);
        m_focusQueue.push_back("Viewport");
        m_focusQueue = {"Test", "Library", "Details"};   // the tabs shown first in each area
    }
    ImGui::DockSpace(id, {0, 0}, ImGuiDockNodeFlags_None);
    ImGui::End();
}


void Editor::DrawMenuBar() {
    if (!ImGui::BeginMainMenuBar()) return;
    ImGui::TextColored(kAccent, ICON_FIRE " EMBER");
    if (ImGui::BeginMenu(T("File"))) {
        if (ImGui::MenuItem((std::string(ICON_WAND_MAGIC_SPARKLES "  ") + T("New game...")).c_str())) { m_showHub = true; m_projectsScanned = false; }
        if (ImGui::MenuItem((std::string(ICON_FOLDER_OPEN "  ") + T("Open a game...")).c_str())) { m_showHub = true; m_projectsScanned = false; }
        if (!m_projectDir.empty()) {
            if (ImGui::MenuItem((std::string(ICON_FLAG "  ") + T("Make this the first level")).c_str(), nullptr, m_projectStart == m_scenePath, !m_scenePath.empty())) {
                m_projectStart = m_scenePath;
                SaveProjectFiles();
            }
            ImGui::TextDisabled("%s %s", ICON_FOLDER, m_projectDir.c_str());
        }
        ImGui::Separator();
        if (ImGui::MenuItem((std::string(ICON_FILE "  ") + T("Empty level")).c_str(), "Ctrl+N")) NewScene();
        if (ImGui::MenuItem((std::string(ICON_FOLDER_OPEN "  ") + T("Open...")).c_str(), "Ctrl+O")) m_openScenePopup = true;
        if (ImGui::MenuItem((std::string(ICON_FLOPPY_DISK "  ") + T("Save")).c_str(), "Ctrl+S")) SaveScene();
        if (ImGui::MenuItem((std::string(ICON_FLOPPY_DISK "  ") + T("Save as...")).c_str())) m_saveAsPopup = true;
        ImGui::Separator();
        if (ImGui::MenuItem((std::string(ICON_FILE_EXPORT "  ") + T("Export game...")).c_str())) m_exportPopup = true;
        ImGui::Separator();
        if (ImGui::MenuItem(T("Exit"))) m_window.Close();
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu(T("Edit"))) {
        if (ImGui::MenuItem(T("Undo"), "Ctrl+Z", false, m_undo.size() > 1)) Undo();
        if (ImGui::MenuItem(T("Redo"), "Ctrl+Y", false, !m_redo.empty())) Redo();
        ImGui::Separator();
        if (ImGui::MenuItem(T("Duplicate"), "Ctrl+D", false, (bool)Selected())) DuplicateSelected();
        if (ImGui::MenuItem(T("Delete"), "Del", false, (bool)Selected())) DeleteSelected();
        if (ImGui::MenuItem(T("Show selection"), "F", false, (bool)Selected())) FocusSelected();
        if (ImGui::MenuItem(T("Save to my library"), nullptr, false, (bool)Selected())) SaveToLibrary(Selected());
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu(T("View"))) {
        ImGui::MenuItem(T("Show colliders"), nullptr, &m_showColliders);
        ImGui::MenuItem(T("Show grid"), nullptr, &m_showGrid);
        ImGui::MenuItem(T("2D mode"), nullptr, &m_camera.mode2D);
        ImGui::MenuItem(T("Preview animations"), nullptr, &m_previewAnimation);
        if (ImGui::MenuItem(T("Screenshot (viewport)"))) {
            m_viewportFb->Bind();
            auto stamp = std::to_string((long long)std::chrono::system_clock::now().time_since_epoch().count() / 1000000);
            FrameRecorder::SaveScreenshot((fs::current_path() / "screenshots" / ("viewport_" + stamp + ".png")).string(), m_viewportFb->Width(), m_viewportFb->Height());
            Framebuffer::BindDefault(m_window.Width(), m_window.Height());
        }
        if (ImGui::MenuItem(T("Photo mode (path tracing)"), nullptr, m_photoMode)) { m_photoMode = !m_photoMode; Renderer::ResetPathTrace(); }
        if (ImGui::MenuItem(T("Reset layout"))) m_firstLayout = true;
        ImGui::Separator();
        if (ImGui::MenuItem("English", nullptr, CurrentLanguage() == Language::English)) { CurrentLanguage() = Language::English; WriteTextFile("editor_language.txt", "en"); }
        if (ImGui::MenuItem("Español", nullptr, CurrentLanguage() == Language::Spanish)) { CurrentLanguage() = Language::Spanish; WriteTextFile("editor_language.txt", "es"); }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu(T("Help"))) {
        if (ImGui::MenuItem(T("Controls"), "F1")) m_helpPopup = true;
        if (ImGui::MenuItem(T("About Ember"))) m_aboutPopup = true;
        ImGui::EndMenu();
    }
    ImGui::EndMainMenuBar();
}

void Editor::DrawToolbar() {
    ImVec2 bs(34, 0);
    bool edit = m_state == State::Edit;
    ImGui::BeginDisabled(!edit);
    if (IconButton(ICON_ARROWS_UP_DOWN_LEFT_RIGHT, T("Move (W)"), m_gizmoOp == ToolMove, bs)) m_gizmoOp = ToolMove;
    ImGui::SameLine(0, 2);
    if (IconButton(ICON_ROTATE_RIGHT, T("Rotate (E)"), m_gizmoOp == ToolRotate, bs)) m_gizmoOp = ToolRotate;
    ImGui::SameLine(0, 2);
    if (IconButton(ICON_UP_RIGHT_AND_DOWN_LEFT_FROM_CENTER, T("Size (R)"), m_gizmoOp == ToolScale, bs)) m_gizmoOp = ToolScale;
    ImGui::SameLine(0, 2);
    bool hasTerrain = m_scene->Terrain() != nullptr;
    ImGui::BeginDisabled(!hasTerrain);
    if (IconButton(ICON_PAINTBRUSH, hasTerrain ? T("Sculpt the terrain (B)") : T("Add a terrain to sculpt it"), m_gizmoOp == ToolSculpt, bs)) m_gizmoOp = ToolSculpt;
    ImGui::EndDisabled();
    ImGui::SameLine(0, 10);
    if (IconButton(m_gizmoLocal ? ICON_CUBE : ICON_EARTH_AMERICAS, m_gizmoLocal ? T("Arrows follow the object") : T("Arrows follow the world"), false, bs))
        m_gizmoLocal = !m_gizmoLocal;
    ImGui::SameLine(0, 2);
    if (IconButton(ICON_MAGNET, T("Snap to grid (or hold Ctrl)"), m_snap, bs)) m_snap = !m_snap;
    ImGui::SameLine(0, 10);
    if (IconButton(m_camera.mode2D ? "2D" : "3D", T("Switch the editor view between 2D and 3D"), m_camera.mode2D, {38, 0})) m_camera.mode2D = !m_camera.mode2D;
    ImGui::EndDisabled();
    if (m_gizmoOp == ToolSculpt && edit) {
        ImGui::SameLine(0, 14);
        static const char* modes[] = {"Raise", "Lower", "Flatten", "Smooth", "Roughen"};
        static const char* micons[] = {ICON_ARROW_UP, ICON_ARROW_DOWN, ICON_GRIP_LINES, ICON_WATER, ICON_MOUNTAIN};
        for (int i = 0; i < 5; ++i) {
            if (IconButton((std::string(micons[i]) + " " + T(modes[i])).c_str(), nullptr, m_brushMode == i)) m_brushMode = i;
            ImGui::SameLine(0, 2);
        }
        ImGui::SameLine(0, 8);
        ImGui::SetNextItemWidth(110);
        ImGui::SliderFloat("##radius", &m_brushRadius, 1.0f, 120.0f, T("Size %.0f m"));
        ImGui::SameLine();
        ImGui::SetNextItemWidth(110);
        ImGui::SliderFloat("##strength", &m_brushStrength, 0.05f, 3.0f, T("Strength %.2f"));
    }

    // search box that does anything
    ImGui::SameLine(0, 14);
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.13f, 0.14f, 0.17f, 1.0f));
    if (ImGui::Button((std::string(ICON_MAGNIFYING_GLASS "  ") + T("Search or do anything...") + "   Ctrl+K").c_str(), {0, 0})) {
        m_paletteOpen = true;
        m_paletteQuery[0] = 0;
    }
    ImGui::PopStyleColor();
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Add objects, change the weather, open windows, find things in your level, save, play..."));

    // centred play controls
    float w = 200.0f;
    float x = (ImGui::GetWindowWidth() - w) * 0.5f;
    if (ImGui::GetCursorPosX() < x) ImGui::SameLine(x); else ImGui::SameLine();
    bool playing = m_state == State::Play;
    ImGui::PushStyleColor(ImGuiCol_Button, playing ? ImVec4(0.75f, 0.2f, 0.2f, 1) : ImVec4(0.18f, 0.55f, 0.28f, 1));
    if (ImGui::Button(playing ? (std::string(ICON_STOP "  ") + T("Stop")).c_str() : (std::string(ICON_PLAY "  ") + T("Play")).c_str(), {110, 0})) {
        if (playing) Stop(); else Play();
    }
    ImGui::PopStyleColor();
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Play / Stop (Ctrl+P)"));
    ImGui::SameLine(0, 2);
    ImGui::BeginDisabled(!playing);
    if (IconButton(m_scene->paused ? ICON_PLAY : ICON_PAUSE, T("Pause"), m_scene->paused, bs)) m_scene->paused = !m_scene->paused;
    ImGui::SameLine(0, 2);
    if (IconButton(ICON_ROTATE_LEFT, T("Restart"), false, bs)) Restart();
    ImGui::EndDisabled();
    ImGui::SameLine(0, 10);
    if (IconButton(ICON_CAMERA_RETRO, T("Photo mode: a path traced picture of this view (real light bounces and soft shadows)"), m_photoMode, bs)) {
        m_photoMode = !m_photoMode;
        Renderer::ResetPathTrace();
    }

    ImGui::SameLine(ImGui::GetWindowWidth() - 300.0f);
    bool es = CurrentLanguage() == Language::Spanish;
    if (ImGui::Button(es ? ICON_LANGUAGE " ES" : ICON_LANGUAGE " EN")) {
        CurrentLanguage() = es ? Language::English : Language::Spanish;
        WriteTextFile("editor_language.txt", es ? "en" : "es");
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Español / English");
    ImGui::SameLine();
    if (IconButton(ICON_FILE_EXPORT, T("Export game"))) m_exportPopup = true;
    ImGui::SameLine();
    ImGui::TextDisabled("%.0f FPS | %.0f MB", m_fps, ProcessMemoryMB());
}

// --------------------------------------------------------------- viewport ---
void Editor::DrawViewport(float dt) {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
    ImGui::Begin(WinName("Viewport").c_str());
    ImGui::PopStyleVar();
    ImVec2 avail = ImGui::GetContentRegionAvail();
    ImVec2 pos = ImGui::GetCursorScreenPos();
    m_viewportPos = {pos.x, pos.y};
    m_viewportSize = {std::max(avail.x, 8.0f), std::max(avail.y, 8.0f)};
    m_viewportHovered = ImGui::IsWindowHovered();
    m_viewportFocused = ImGui::IsWindowFocused();
    int fbw = (int)(m_viewportSize.x * ImGui::GetIO().DisplayFramebufferScale.x);
    int fbh = (int)(m_viewportSize.y * ImGui::GetIO().DisplayFramebufferScale.y);
    m_viewportFb->Resize(fbw, fbh);
    float aspect = m_viewportSize.x / m_viewportSize.y;
    ImGuiIO& io = ImGui::GetIO();
    if (m_gizmoOp == ToolSculpt && (!m_scene->Terrain() || m_state != State::Edit)) m_gizmoOp = ToolMove;

    // --- camera controls (edit mode) ---
    if (m_td.active) UpdateTestDrive(dt);
    else if (m_state == State::Edit && m_viewportHovered) {
        if (m_camera.mode2D) {
            float unitsPerPixel = m_camera.orthoSize / m_viewportSize.y;
            if (ImGui::IsMouseDown(ImGuiMouseButton_Right) || ImGui::IsMouseDown(ImGuiMouseButton_Middle))
                m_camera.center2D += glm::vec2(-io.MouseDelta.x, io.MouseDelta.y) * unitsPerPixel;
            if (io.MouseWheel != 0.0f) m_camera.orthoSize = glm::clamp(m_camera.orthoSize * (1.0f - io.MouseWheel * 0.1f), 1.0f, 500.0f);
        } else {
            if (ImGui::IsMouseDown(ImGuiMouseButton_Right)) {
                m_camera.yaw += io.MouseDelta.x * 0.15f;
                m_camera.pitch = glm::clamp(m_camera.pitch - io.MouseDelta.y * 0.15f, -89.0f, 89.0f);
                glm::vec3 f = m_camera.Forward();
                glm::vec3 r = glm::normalize(glm::cross(f, glm::vec3(0, 1, 0)));
                float sp = m_camera.speed * (io.KeyShift ? 3.0f : 1.0f) * dt;
                if (ImGui::IsKeyDown(ImGuiKey_W)) m_camera.position += f * sp;
                if (ImGui::IsKeyDown(ImGuiKey_S)) m_camera.position -= f * sp;
                if (ImGui::IsKeyDown(ImGuiKey_D)) m_camera.position += r * sp;
                if (ImGui::IsKeyDown(ImGuiKey_A)) m_camera.position -= r * sp;
                if (ImGui::IsKeyDown(ImGuiKey_E)) m_camera.position.y += sp;
                if (ImGui::IsKeyDown(ImGuiKey_Q)) m_camera.position.y -= sp;
                if (io.MouseWheel != 0.0f) m_camera.speed = glm::clamp(m_camera.speed * (1.0f + io.MouseWheel * 0.15f), 1.0f, 300.0f);
            } else if (io.MouseWheel != 0.0f && !(m_gizmoOp == ToolSculpt && io.KeyCtrl)) {
                m_camera.position += m_camera.Forward() * io.MouseWheel * std::max(1.5f, m_camera.speed * 0.25f);
            }
            if (ImGui::IsMouseDown(ImGuiMouseButton_Middle)) {
                glm::vec3 f = m_camera.Forward();
                glm::vec3 r = glm::normalize(glm::cross(f, glm::vec3(0, 1, 0)));
                glm::vec3 u = glm::cross(r, f);
                m_camera.position += (-r * io.MouseDelta.x + u * io.MouseDelta.y) * 0.02f * std::max(1.0f, m_camera.speed / 10.0f);
            }
            if (m_gizmoOp == ToolSculpt && io.KeyCtrl && io.MouseWheel != 0.0f)
                m_brushRadius = glm::clamp(m_brushRadius * (1.0f + io.MouseWheel * 0.1f), 1.0f, 120.0f);
        }
    }

    // --- terrain brush ---
    m_brushHit = false;
    if (m_state == State::Edit && m_gizmoOp == ToolSculpt && !m_camera.mode2D) SculptStep(dt);

    // --- update + render ---
    Input::SetEnabled(m_state == State::Play && m_viewportFocused && !m_photoMode);
    bool ptRecording = m_recorder && m_recordPT;
    if (m_state == State::Play) {
        if (m_photoMode) m_scene->paused = true;   // photo mode: the game holds still
        if (!ptRecording) m_scene->Update(dt);
        if (m_hud.mapOpen || m_hud.journalOpen) m_scene->paused = true;
        if (!m_scene->game.nextScene.empty()) {   // 4.0: the game goes to another level while testing (Stop comes back here)
            std::string next = m_scene->game.nextScene, spawn;
            m_scene->game.nextScene.clear();
            if (size_t hash = next.find('#'); hash != std::string::npos) { spawn = next.substr(hash + 1); next = next.substr(0, hash); }
            std::string travel = m_scene->TravelState();
            auto s = std::make_unique<Scene>();
            if (SceneSerializer::Load(*s, fs::exists(next) ? next : AssetPath(next))) {
                m_scene->Stop();
                m_scene = std::move(s);
                m_scene->Start();
                m_scene->ApplyTravel(travel);
                if (!spawn.empty()) m_scene->PlacePlayerAt(spawn);
                m_scene->game.godMode = m_godMode;
                m_hud.map.Invalidate();
                m_selectedId = 0;
                EMBER_INFO("%s %s", T("Testing goes on in"), next.c_str());
            } else EMBER_WARN("%s %s", T("Could not open the level"), next.c_str());
        }
    } else if (m_previewAnimation && !m_photoMode && !ptRecording) m_scene->AnimatePreview(dt);

    RenderCamera cam;
    Entity cineEnt = m_cinematicId ? m_scene->FindByID(m_cinematicId) : Entity();
    bool cineView = cineEnt && cineEnt.Has<CinematicComponent>() && (m_cinePreview || m_recorder);
    if (m_state == State::Play && m_scene->ActiveCinematic()) {
        auto c = m_scene->ActiveCinematic();
        cam = Scene::EvaluateCinematic(c.Get<CinematicComponent>(), c.Get<CinematicComponent>().time, fbw, fbh);
    } else if (cineView) cam = Scene::EvaluateCinematic(cineEnt.Get<CinematicComponent>(), m_cineTime, fbw, fbh);
    else if (m_state == State::Play) cam = m_scene->CameraFor(m_scene->PrimaryCamera(), fbw, fbh);
    else cam = m_camera.Build(aspect);

    if (!ptRecording) {   // a path traced recording shows its own frames instead
        Renderer::PathTracing().enabled = m_photoMode;
        m_viewportFb->Bind();
        m_scene->Render(cam, fbw, fbh);
        if (m_state == State::Edit && !cineView && !m_photoMode) {
            Renderer::SetGrid(m_showGrid && !m_scene->Terrain(), m_camera.mode2D);
            DrawEditorOverlays();
        } else {
            Renderer::SetGrid(false);
        }
        Renderer::EndScene();
        Renderer::PathTracing().enabled = false;
        Framebuffer::BindDefault(m_window.Width(), m_window.Height());
    }

    ImGui::Image((ImTextureID)(intptr_t)(ptRecording && m_recordFb ? m_recordFb->ColorTexture() : m_viewportFb->ColorTexture()), avail, {0, 1}, {1, 0});
    {
        ImVec2 after = ImGui::GetCursorScreenPos();
        DrawGettingStarted(ImVec2(m_viewportPos.x, m_viewportPos.y), ImVec2(m_viewportPos.x + m_viewportSize.x, m_viewportPos.y + m_viewportSize.y));
        ImGui::SetCursorScreenPos(after);
        ImGui::Dummy(ImVec2(0.0f, 0.0f));   // ImGui wants an item after moving the cursor
    }
    if (cineView || (m_state == State::Play && m_scene->ActiveCinematic())) {   // letterbox preview
        float bar = m_viewportSize.y * 0.1f;
        ImDrawList* dlb = ImGui::GetWindowDrawList();
        dlb->AddRectFilled({m_viewportPos.x, m_viewportPos.y}, {m_viewportPos.x + m_viewportSize.x, m_viewportPos.y + bar}, IM_COL32(0, 0, 0, 255));
        dlb->AddRectFilled({m_viewportPos.x, m_viewportPos.y + m_viewportSize.y - bar}, {m_viewportPos.x + m_viewportSize.x, m_viewportPos.y + m_viewportSize.y}, IM_COL32(0, 0, 0, 255));
    }

    // --- drag & drop: library items, models and scenes ---
    m_dropPreview = false;
    if (ImGui::BeginDragDropTarget()) {
        glm::vec2 local(io.MousePos.x - m_viewportPos.x, io.MousePos.y - m_viewportPos.y);
        if (auto* p = ImGui::AcceptDragDropPayload("EMBER_LIB", ImGuiDragDropFlags_AcceptBeforeDelivery | ImGuiDragDropFlags_AcceptNoDrawDefaultRect)) {
            int idx = *(const int*)p->Data;
            glm::vec3 hit;
            if (!MouseToWorld(local, hit)) hit = m_camera.position + m_camera.Forward() * 8.0f;
            m_dropPreview = true;
            m_dropPoint = hit;
            if (p->IsDelivery() && idx >= 0 && idx < (int)m_library.size() && m_state == State::Edit) PlaceLibraryItem(m_library[idx], hit, false);
        }
        if (auto* p = ImGui::AcceptDragDropPayload("EMBER_ASSET")) {
            std::string path = (const char*)p->Data;
            if (path.find(".scene.json") != std::string::npos && m_state == State::Edit) OpenScene(path);
            else if (m_state == State::Edit && (path.find(".glb") != std::string::npos || path.find(".gltf") != std::string::npos ||
                                                path.find(".fbx") != std::string::npos || path.find(".obj") != std::string::npos)) SpawnModel(path);
        }
        ImGui::EndDragDropTarget();
    }
    if (m_dropPreview) {   // where it will land
        ImDrawList* dl = ImGui::GetWindowDrawList();
        glm::vec4 c = cam.projection * cam.view * glm::vec4(m_dropPoint, 1.0f);
        if (c.w > 0.0f) {
            ImVec2 sp(m_viewportPos.x + (c.x / c.w * 0.5f + 0.5f) * m_viewportSize.x, m_viewportPos.y + (0.5f - c.y / c.w * 0.5f) * m_viewportSize.y);
            dl->AddCircle(sp, 16.0f, ImGui::GetColorU32(kAccent), 24, 3.0f);
            dl->AddLine({sp.x, sp.y - 26}, {sp.x, sp.y + 4}, ImGui::GetColorU32(kAccent), 2.0f);
        }
    }

    // --- the baked walk map (World > Navigation) ---
    if (m_showNav && !m_photoMode)
        if (const LevelNav* ln = m_scene->LevelNavigation()) {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            glm::mat4 vp = cam.projection * cam.view;
            const ImU32 cols[LevelNav::kFloors] = {IM_COL32(60, 200, 255, 150), IM_COL32(120, 255, 120, 160), IM_COL32(255, 200, 60, 170), IM_COL32(255, 110, 200, 170)};
            int cx, cz;
            ln->Cell(m_camera.position, cx, cz);
            int reach = std::max(8, (int)(45.0f / ln->cell)), stride = std::max(1, reach / 90);
            for (int z = std::max(0, cz - reach); z < std::min(ln->nz, cz + reach); z += stride)
                for (int x = std::max(0, cx - reach); x < std::min(ln->nx, cx + reach); x += stride)
                    for (int f = 0; f < LevelNav::kFloors; ++f) {
                        if (!ln->Has(x, z, f)) continue;
                        glm::vec4 c = vp * glm::vec4(ln->origin.x + (x + 0.5f) * ln->cell, ln->Y(x, z, f) + 0.06f, ln->origin.z + (z + 0.5f) * ln->cell, 1.0f);
                        if (c.w <= 0.05f) continue;
                        ImVec2 sp(m_viewportPos.x + (c.x / c.w * 0.5f + 0.5f) * m_viewportSize.x, m_viewportPos.y + (0.5f - c.y / c.w * 0.5f) * m_viewportSize.y);
                        if (sp.x < m_viewportPos.x || sp.y < m_viewportPos.y || sp.x > m_viewportPos.x + m_viewportSize.x || sp.y > m_viewportPos.y + m_viewportSize.y) continue;
                        float dot = std::clamp(ln->cell * stride * 0.3f * m_viewportSize.y / c.w, 1.0f, 5.0f);
                        dl->AddRectFilled({sp.x - dot, sp.y - dot}, {sp.x + dot, sp.y + dot}, cols[f]);
                    }
        }

    // --- gizmo ---
    Entity sel = Selected();
    bool gizmoActive = false;
    if (m_state == State::Edit && sel && m_gizmoOp != ToolSculpt && !m_photoMode) {
        ImGuizmo::SetOrthographic(cam.orthographic);
        ImGuizmo::SetDrawlist();
        ImGuizmo::SetRect(m_viewportPos.x, m_viewportPos.y, m_viewportSize.x, m_viewportSize.y);
        auto& tf = sel.Transform();
        glm::mat4 model = tf.Matrix();
        ImGuizmo::OPERATION op = m_gizmoOp == ToolMove ? ImGuizmo::TRANSLATE : m_gizmoOp == ToolRotate ? ImGuizmo::ROTATE : ImGuizmo::SCALE;
        if (m_camera.mode2D && m_gizmoOp == ToolMove) op = (ImGuizmo::OPERATION)(ImGuizmo::TRANSLATE_X | ImGuizmo::TRANSLATE_Y);
        if (m_camera.mode2D && m_gizmoOp == ToolRotate) op = ImGuizmo::ROTATE_Z;
        bool snap = io.KeyCtrl || m_snap;
        float snapVal = m_gizmoOp == ToolRotate ? 15.0f : m_gizmoOp == ToolScale ? 0.25f : 0.5f;
        float snaps[3] = {snapVal, snapVal, snapVal};
        if (ImGuizmo::Manipulate(glm::value_ptr(cam.view), glm::value_ptr(cam.projection), op,
                                 m_gizmoLocal ? ImGuizmo::LOCAL : ImGuizmo::WORLD, glm::value_ptr(model),
                                 nullptr, snap ? snaps : nullptr)) {
            glm::vec3 scale, translation, skew;
            glm::vec4 persp;
            glm::quat rot;
            glm::decompose(model, scale, rot, translation, skew, persp);
            tf.position = translation;
            if (m_gizmoOp == ToolRotate) tf.rotation = glm::degrees(glm::eulerAngles(rot));
            if (m_gizmoOp == ToolScale) tf.scale = scale;
            if (sel.Has<GroundSnapComponent>() && m_gizmoOp == ToolMove) {
                float g;
                if (m_scene->TerrainHeight(tf.position.x, tf.position.z, g)) tf.position.y = g + sel.Get<GroundSnapComponent>().offset;
            }
        }
        gizmoActive = ImGuizmo::IsOver() || ImGuizmo::IsUsing();
    }

    // --- click to select ---
    if (m_state == State::Edit && m_viewportHovered && !gizmoActive && m_gizmoOp != ToolSculpt && !m_photoMode && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        glm::vec2 local(io.MousePos.x - m_viewportPos.x, io.MousePos.y - m_viewportPos.y);
        Select(Pick(local));
    }

    // --- game HUD while testing ---
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (m_state == State::Play && m_testHud) {
        if (m_viewportFocused && Input::KeyPressed(Key::M) && m_scene->hud.minimap && !m_scene->InDialog()) m_hud.mapOpen = !m_hud.mapOpen;
        if (m_viewportFocused && Input::KeyPressed(Key::J) && !m_scene->quests.empty() && !m_scene->InDialog()) m_hud.journalOpen = !m_hud.journalOpen;
        ui::HudAction act = ui::GameHud(*m_scene, m_hud, {m_viewportPos.x, m_viewportPos.y}, {m_viewportSize.x, m_viewportSize.y}, dt, m_viewportFocused);
        if (act == ui::HudAction::Restart) Restart();
        else if (act == ui::HudAction::Quit) Stop();
        static bool wasOpen = false;
        if (wasOpen && !m_hud.mapOpen && !m_hud.journalOpen) m_scene->paused = false;
        wasOpen = m_hud.mapOpen || m_hud.journalOpen;
    }

    // --- overlay text ---
    ImVec2 tp(m_viewportPos.x + 10, m_viewportPos.y + 8);
    if (m_photoMode || ptRecording) {
        int samples = Renderer::PathTraceSamples(), target = Renderer::PathTracing().maxSamples;
        char line[160];
        if (ptRecording) std::snprintf(line, sizeof(line), T("Recording with path tracing: frame %d / %d, sample %d / %d"), m_recordFrame + 1, m_recordTotal, m_recordSample, m_recordSpp);
        else if (samples >= target) std::snprintf(line, sizeof(line), T("PHOTO MODE  |  finished: %d samples"), samples);
        else std::snprintf(line, sizeof(line), T("PHOTO MODE  |  %d / %d samples (hold the camera still)"), samples, target);
        ImVec2 ts = ImGui::CalcTextSize(line);
        dl->AddRectFilled({tp.x - 4, tp.y - 3}, {tp.x + ts.x + 8, tp.y + ts.y + 6}, IM_COL32(0, 0, 0, 160), 5.0f);
        dl->AddText(tp, IM_COL32(255, 220, 170, 240), line);
        float frac = ptRecording ? (m_recordFrame + (float)m_recordSample / std::max(1, m_recordSpp)) / std::max(1, m_recordTotal)
                                 : (float)samples / std::max(1, target);
        dl->AddRectFilled({tp.x - 4, tp.y + ts.y + 4}, {tp.x - 4 + (ts.x + 12) * std::min(frac, 1.0f), tp.y + ts.y + 6}, IM_COL32(255, 160, 60, 255));
        if (!ptRecording) {
            ImGui::SetCursorScreenPos({tp.x, tp.y + ts.y + 12});
            if (ImGui::Button((std::string(ICON_FLOPPY_DISK "  ") + T("Save picture")).c_str())) SavePhoto();
            ImGui::SameLine();
            if (ImGui::Button((std::string(ICON_XMARK "  ") + T("Leave photo mode")).c_str())) m_photoMode = false;
            const std::string& st = Renderer::PathTraceStatus();
            if (!st.empty()) dl->AddText({tp.x, tp.y + ts.y + 42}, IM_COL32(255, 255, 255, 140), st.c_str());
        }
    } else if (m_state == State::Play) {
        dl->AddRectFilled({m_viewportPos.x, m_viewportPos.y}, {m_viewportPos.x + m_viewportSize.x, m_viewportPos.y + 3}, IM_COL32(60, 200, 90, 255));
        if (!m_viewportFocused) {
            const char* msg = T("Click here to control the game");
            ImVec2 ts = ImGui::CalcTextSize(msg);
            ImVec2 c(m_viewportPos.x + m_viewportSize.x * 0.5f, m_viewportPos.y + m_viewportSize.y * 0.5f);
            dl->AddRectFilled({c.x - ts.x * 0.5f - 14, c.y - 18}, {c.x + ts.x * 0.5f + 14, c.y + 18}, IM_COL32(0, 0, 0, 170), 8.0f);
            dl->AddText({c.x - ts.x * 0.5f, c.y - ts.y * 0.5f}, IM_COL32(255, 255, 255, 230), msg);
        }
    } else if (m_gizmoOp == ToolSculpt) {
        dl->AddText(tp, IM_COL32(255, 220, 160, 220), T("SCULPT  |  Left mouse: paint   Shift: opposite   Ctrl + wheel: brush size   W: back to moving"));
    } else {
        dl->AddText(tp, IM_COL32(255, 255, 255, 140),
                    m_camera.mode2D ? T("2D  |  Right drag: pan   Wheel: zoom   W/E/R: move/rotate/size   Drag items from the Library")
                                    : T("3D  |  Right mouse + WASD/QE: fly   Middle: pan   Wheel: zoom   F: show selection   Drag items from the Library"));
    }
    ImGui::End();
}

void Editor::DrawEditorOverlays() {
    if (m_showColliders) m_scene->DrawColliders();
    if (m_brushHit) {   // sculpt brush follows the ground
        const int seg = 48;
        glm::vec4 col = m_brushActive ? glm::vec4(1.0f, 0.75f, 0.3f, 1.0f) : glm::vec4(1.0f, 0.55f, 0.18f, 1.0f);
        for (float rr : {m_brushRadius, m_brushRadius * 0.5f}) {
            glm::vec3 prev;
            for (int i = 0; i <= seg; ++i) {
                float a = i / (float)seg * glm::two_pi<float>();
                glm::vec3 p = m_brushPoint + glm::vec3(std::cos(a) * rr, 0.0f, std::sin(a) * rr);
                float g;
                if (m_scene->TerrainHeight(p.x, p.z, g)) p.y = g + 0.15f;
                if (i > 0) Renderer::DrawLine(prev, p, col);
                prev = p;
            }
        }
    }
    // Gizmo-like markers for cameras and lights
    auto& reg = m_scene->Registry();
    for (auto [h, cam, tf] : reg.view<CameraComponent, TransformComponent>().each()) {
        glm::mat4 m = glm::translate(glm::mat4(1.0f), tf.position) * glm::toMat4(glm::quat(glm::radians(tf.rotation)));
        glm::vec3 o = tf.position;
        glm::vec3 c[4] = {{-0.5f, -0.3f, -1}, {0.5f, -0.3f, -1}, {0.5f, 0.3f, -1}, {-0.5f, 0.3f, -1}};
        glm::vec4 col{0.8f, 0.8f, 0.9f, 1};
        for (int i = 0; i < 4; ++i) {
            glm::vec3 a = glm::vec3(m * glm::vec4(c[i], 1)), b = glm::vec3(m * glm::vec4(c[(i + 1) % 4], 1));
            Renderer::DrawLine(o, a, col);
            Renderer::DrawLine(a, b, col);
        }
    }
    for (auto [h, pl, tf] : reg.view<PointLightComponent, TransformComponent>().each())
        Renderer::DrawWireSphere(tf.position, 0.25f, glm::vec4(pl.color, 1.0f));
    if (Entity sel = Selected()) {
        glm::vec3 mn, mx;
        if (LocalBounds(sel, mn, mx)) {
            glm::mat4 m = sel.Transform().Matrix() * glm::translate(glm::mat4(1.0f), (mn + mx) * 0.5f);
            Renderer::DrawWireBox(m, (mx - mn) * 0.5f + 0.01f, {1.0f, 0.55f, 0.15f, 1.0f});
        }
    }
}

bool Editor::LocalBounds(Entity e, glm::vec3& mn, glm::vec3& mx) {
    if (auto* mr = e.TryGet<MeshRendererComponent>()) {
        Model* m = Assets::GetModel(mr->mesh);
        if (!m) return false;
        mn = m->boundsMin; mx = m->boundsMax;
        if (mx.y - mn.y < 0.02f) { mn.y -= 0.01f; mx.y += 0.01f; }
        return true;
    }
    if (e.Has<SpriteRendererComponent>()) { mn = {-0.5f, -0.5f, -0.02f}; mx = {0.5f, 0.5f, 0.02f}; return true; }
    // Non-visual entities get a small clickable box
    glm::vec3 s = glm::max(glm::abs(e.Transform().scale), glm::vec3(1e-3f));
    mn = -0.3f / s; mx = 0.3f / s;
    return true;
}

Entity Editor::Pick(const glm::vec2& mouse) {
    RenderCamera cam = m_camera.Build(m_viewportSize.x / m_viewportSize.y);
    glm::vec2 ndc(mouse.x / m_viewportSize.x * 2.0f - 1.0f, 1.0f - mouse.y / m_viewportSize.y * 2.0f);
    glm::mat4 inv = glm::inverse(cam.projection * cam.view);
    glm::vec4 a = inv * glm::vec4(ndc, -1, 1), b = inv * glm::vec4(ndc, 1, 1);
    glm::vec3 ro = glm::vec3(a) / a.w, rd = glm::vec3(b) / b.w - ro;
    Entity best;
    float bestT = 1e30f;
    int bestOrder = -1000000;
    m_scene->Each([&](Entity e) {
        auto& tag = e.Get<TagComponent>();
        if (tag.tag == "__internal" || tag.name.rfind("__", 0) == 0) return;   // engine helpers are not selectable
        glm::vec3 mn, mx;
        if (!LocalBounds(e, mn, mx)) return;
        glm::mat4 invModel = glm::inverse(e.Transform().Matrix());
        glm::vec3 o = glm::vec3(invModel * glm::vec4(ro, 1)), d = glm::vec3(invModel * glm::vec4(rd, 0));
        float t0 = 0.0f, t1 = 1.0f;
        for (int i = 0; i < 3; ++i) {
            if (std::abs(d[i]) < 1e-9f) { if (o[i] < mn[i] || o[i] > mx[i]) return; continue; }
            float ta = (mn[i] - o[i]) / d[i], tb = (mx[i] - o[i]) / d[i];
            if (ta > tb) std::swap(ta, tb);
            t0 = std::max(t0, ta); t1 = std::min(t1, tb);
            if (t0 > t1) return;
        }
        // In 2D, prefer the sprite drawn on top; otherwise the nearest hit.
        int order = 0;
        if (auto* sr = e.TryGet<SpriteRendererComponent>(); sr && cam.orthographic) order = sr->order;
        if (order > bestOrder || (order == bestOrder && t0 < bestT)) { best = e; bestT = t0; bestOrder = order; }
    });
    return best;
}

// -------------------------------------------------------------- hierarchy ---
void Editor::DrawHierarchy() {
    ImGui::Begin(WinName("Scene").c_str());
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##filter", T("Search objects..."), m_filter, sizeof(m_filter));
    ImGui::Separator();
    ImGui::BeginChild("##list");
    Entity toDelete, toDuplicate, toSave;
    std::string filter = m_filter;
    std::transform(filter.begin(), filter.end(), filter.begin(), ::tolower);
    m_scene->Each([&](Entity e) {
        auto& tag = e.Get<TagComponent>();
        if (tag.tag == "__internal" || tag.name.rfind("__", 0) == 0) return;   // engine helpers (fire, gear, rain...)
        std::string lower = tag.name;
        std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
        if (!filter.empty() && lower.find(filter) == std::string::npos) return;
        const char* icon = e.Has<CameraComponent>() ? ICON_CAMERA : e.Has<TerrainComponent>() ? ICON_MOUNTAIN_SUN : e.Has<WaterComponent>() ? ICON_WATER :
                           e.Has<ShapeComponent>() ? ICON_BUILDING : tag.tag == "Player" ? ICON_PERSON : tag.tag == "Enemy" ? ICON_SKULL :
                           e.Has<PointLightComponent>() ? ICON_LIGHTBULB : e.Has<ParticleEmitterComponent>() ? ICON_FIRE :
                           e.Has<SpriteRendererComponent>() ? ICON_IMAGE : e.Has<CinematicComponent>() ? ICON_CLAPPERBOARD :
                           e.Has<RulesComponent>() ? ICON_LIST_CHECK : e.Has<MeshRendererComponent>() ? ICON_CUBE : ICON_CIRCLE;
        ImGui::PushID((int)(e.ID() & 0x7fffffff));
        if (!tag.active) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        if (ImGui::Selectable((std::string(icon) + "  " + tag.name).c_str(), e.ID() == m_selectedId)) Select(e);
        if (!tag.active) ImGui::PopStyleColor();
        if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) { Select(e); FocusSelected(); }
        if (ImGui::BeginPopupContextItem()) {
            Select(e);
            if (ImGui::MenuItem(T("Show it"), "F")) FocusSelected();
            if (ImGui::MenuItem(T("Duplicate"), "Ctrl+D")) toDuplicate = e;
            if (ImGui::MenuItem(T("Save to my library"))) toSave = e;
            if (ImGui::MenuItem(T("Delete"), "Del")) toDelete = e;
            ImGui::EndPopup();
        }
        ImGui::PopID();
    });
    if (ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::IsAnyItemHovered()) Select({});
    ImGui::EndChild();
    ImGui::End();
    if (toDuplicate) DuplicateSelected();
    if (toSave) SaveToLibrary(toSave);
    if (toDelete) DeleteSelected();
}

// -------------------------------------------------------------- inspector ---






// ------------------------------------------------------- content browser ---
void Editor::DrawContentBrowser() {
    ImGui::Begin(WinName("Content").c_str());
    static float refresh = 0.0f;
    static std::vector<std::string> files;
    if ((refresh -= ImGui::GetIO().DeltaTime) <= 0.0f) {
        files = ListAssets("", {".scene.json", ".png", ".jpg", ".wav", ".mp3", ".ogg", ".obj", ".glb", ".gltf", ".fbx"});
        refresh = 2.0f;
    }
    ImGui::TextDisabled("%s", fs::absolute(AssetRoot()).string().c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("  %s", T("(double-click: open a level / add a model. Drag models into the world and pictures onto texture fields)"));
    ImGui::Separator();
    float cell = 92.0f;
    int cols = std::max(1, (int)(ImGui::GetContentRegionAvail().x / cell));
    if (ImGui::BeginTable("##assets", cols)) {
        for (auto& f : files) {
            ImGui::TableNextColumn();
            ImGui::PushID(f.c_str());
            bool isTex = f.find(".png") != std::string::npos || f.find(".jpg") != std::string::npos;
            bool isScene = f.find(".scene.json") != std::string::npos;
            ImVec2 size(cell - 16, cell - 16);
            if (isTex) {
                auto tex = Assets::GetTexture(f, true);
                if (tex) ImGui::ImageButton("##b", (ImTextureID)(intptr_t)tex->Id(), size, {0, 1}, {1, 0});
                else ImGui::Button(ICON_IMAGE, size);
            } else {
                ImGui::PushStyleColor(ImGuiCol_Button, isScene ? ImVec4(0.45f, 0.25f, 0.1f, 1) : ImVec4(0.18f, 0.25f, 0.35f, 1));
                bool mdl = f.find(".obj") != std::string::npos || f.find(".gl") != std::string::npos || f.find(".fbx") != std::string::npos;
                ImGui::Button(isScene ? ICON_FILE : mdl ? ICON_CUBE : ICON_VOLUME_HIGH, {size.x + 8, size.y + 6});
                ImGui::PopStyleColor();
            }
            if (ImGui::BeginDragDropSource()) {
                ImGui::SetDragDropPayload("EMBER_ASSET", f.c_str(), f.size() + 1);
                ImGui::TextUnformatted(f.c_str());
                ImGui::EndDragDropSource();
            }
            if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                bool isModel = f.find(".glb") != std::string::npos || f.find(".gltf") != std::string::npos ||
                               f.find(".fbx") != std::string::npos || f.find(".obj") != std::string::npos;
                if (isScene && m_state == State::Edit) OpenScene(f);
                else if (isModel && m_state == State::Edit) SpawnModel(f);
                else if (!isTex && !isScene) Audio::Play(f);
            }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", f.c_str());
            std::string label = fs::path(f).filename().string();
            if (label.size() > 13) label = label.substr(0, 12) + "~";
            ImGui::TextUnformatted(label.c_str());
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::End();
}

void Editor::DrawConsole() {
    ImGui::Begin(WinName("Console").c_str());
    if (ImGui::SmallButton(T("Clear the log"))) Log::Clear();
    ImGui::Separator();
    ImGui::BeginChild("##log");
    for (auto& entry : Log::Entries()) {
        ImVec4 col = entry.level == LogLevel::Error ? ImVec4(1, 0.4f, 0.4f, 1) :
                     entry.level == LogLevel::Warn ? ImVec4(1, 0.8f, 0.3f, 1) : ImVec4(0.8f, 0.8f, 0.85f, 1);
        ImGui::TextColored(col, "%s", entry.text.c_str());
    }
    if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 5.0f) ImGui::SetScrollHereY(1.0f);
    ImGui::EndChild();
    ImGui::End();
}

void Editor::DrawStats() {
    ImGui::Begin(WinName("Stats").c_str());
    double mem = ProcessMemoryMB();
    ImGui::TextWrapped("GPU: %s", GpuName().c_str());
    ImGui::Text("FPS          %.0f", m_fps);
    ImGui::Text("Frame        %.2f ms", m_frameMs);
    ImGui::Text("Draw calls   %u", m_lastStats.drawCalls);
    ImGui::Text("Triangles    %u", m_lastStats.triangles);
    ImGui::Text("Sprites      %u", m_lastStats.sprites);
    ImGui::Text("Entities     %zu", m_scene->EntityCount());
    ImGui::Text("Instances    %u (%u batches)", Renderer::LastStats().instances, Renderer::LastStats().batches);
    ImGui::Text("Culled       %u", Renderer::LastStats().culled);
    if (auto* t = m_scene->Terrain()) ImGui::Text("Terrain      %d chunks, %zu plants", t->ChunksLoaded(), t->FoliageInstances());
    ImGui::Spacing();
    ImGui::Text("RAM %.0f MB / 1024 MB", mem);
    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, mem < 700 ? ImVec4(0.3f, 0.75f, 0.4f, 1) : ImVec4(0.9f, 0.4f, 0.2f, 1));
    ImGui::ProgressBar((float)(mem / 1024.0), {-1, 0}, "");
    ImGui::PopStyleColor();
    ImGui::Text("Audio        %s", Audio::Available() ? T("on") : T("no device"));
    const RenderStats& rs = Renderer::LastStats();
    if (rs.gpuTimers && ImGui::CollapsingHeader(T("GPU time per pass"), ImGuiTreeNodeFlags_DefaultOpen)) {
        for (int i = 0; i < GP_Count; ++i)
            if (rs.gpuMs[i] >= 0.02f) ImGui::Text("%-20s %6.2f ms", RenderStats::PassName(i), rs.gpuMs[i]);
        ImGui::Text("%-20s %6.2f ms", "Total", rs.gpuTotalMs);
    }
    ImGui::End();
}

void Editor::DrawPopups() {
    if (m_openScenePopup) { ImGui::OpenPopup(WinName("Open").c_str()); m_openScenePopup = false; }
    if (m_saveAsPopup) { ImGui::OpenPopup(WinName("Save as").c_str()); m_saveAsPopup = false; }
    if (m_helpPopup) { ImGui::OpenPopup(WinName("Controls").c_str()); m_helpPopup = false; }
    if (m_aboutPopup) { ImGui::OpenPopup(WinName("About Ember").c_str()); m_aboutPopup = false; }
    ImVec2 center = ImGui::GetMainViewport()->GetCenter();

    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, {0.5f, 0.5f});
    if (ImGui::BeginPopupModal(WinName("Open").c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::SeparatorText(T("Your levels"));
        if (!m_projectDir.empty())
            for (auto& sc : ListAssets("levels", {".scene.json"}))
                if (ImGui::Selectable((std::string(ICON_FILE "  ") + sc).c_str(), false, 0, {420, 0})) { OpenScene(sc); ImGui::CloseCurrentPopup(); }
        for (auto& sc : ListAssets("scenes", {".scene.json"}))
            if (ImGui::Selectable((std::string(ICON_FILE "  ") + sc).c_str(), false, 0, {420, 0})) { OpenScene(sc); ImGui::CloseCurrentPopup(); }
        ImGui::SeparatorText(T("Templates"));
        for (auto& t : m_templates)
            if (ImGui::Selectable((std::string(ICON_WAND_MAGIC_SPARKLES "  ") + Loc(t.name, t.nameEs)).c_str(), false, 0, {420, 0})) {
                OpenTemplate(t);
                ImGui::CloseCurrentPopup();
            }
        ImGui::Separator();
        if (ImGui::Button(T("Cancel"), {120, 0})) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, {0.5f, 0.5f});
    if (ImGui::BeginPopupModal(WinName("Save as").c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted(m_projectDir.empty() ? T("File name (inside the assets folder):") : T("Level file (inside your game's folder):"));
        ImGui::SetNextItemWidth(400);
        ImGui::InputText("##path", m_pathBuf, sizeof(m_pathBuf));
        if (ImGui::Button((std::string(ICON_FLOPPY_DISK "  ") + T("Save")).c_str(), {140, 0})) { SaveSceneAs(m_pathBuf); ImGui::CloseCurrentPopup(); }
        ImGui::SameLine();
        if (ImGui::Button(T("Cancel"), {120, 0})) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, {0.5f, 0.5f});
    if (ImGui::BeginPopupModal(WinName("Controls").c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::SeparatorText(T("Making your game"));
        ImGui::BulletText("%s", T("Drag objects from the Library into the world (or double-click them)."));
        ImGui::BulletText("%s", T("Click an object to select it; change everything in Details."));
        ImGui::BulletText("%s", T("W / E / R: move / rotate / size    Ctrl: snap    B: sculpt the terrain"));
        ImGui::BulletText("%s", T("Ctrl+D duplicate   Del delete   Ctrl+Z / Ctrl+Y undo / redo   F show selection"));
        ImGui::SeparatorText(T("Camera (3D)"));
        ImGui::BulletText("%s", T("Right mouse + WASD / Q E: fly   (Shift = faster, wheel while flying = speed)"));
        ImGui::BulletText("%s", T("Middle mouse: pan    Wheel: move forward / back"));
        ImGui::SeparatorText(T("Testing"));
        ImGui::BulletText("%s", T("Ctrl+P or the Play button: play the game inside the editor; Stop undoes what happened."));
        ImGui::BulletText("%s", T("Test panel: god mode, slow motion, weak-PC mode and automatic checks."));
        ImGui::BulletText("%s", T("Ctrl+S save   Ctrl+O open   File > Export game: make a game folder to share."));
        if (ImGui::Button(T("Close"), {120, 0})) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, {0.5f, 0.5f});
    if (ImGui::BeginPopupModal(WinName("About Ember").c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::PushFont(m_fontBig, 26.0f);
        ImGui::TextColored(kAccent, "Ember Engine %s", kVersion);
        ImGui::PopFont();
        ImGui::TextUnformatted(T("A small engine for any kind of game, made to run on modest PCs."));
        ImGui::TextDisabled("GPU: %s", GpuName().c_str());
        ImGui::TextDisabled("%s", T("Fonts: Roboto, Montserrat (OFL), Font Awesome Free (OFL / CC BY 4.0)."));
        if (ImGui::Button(T("Close"), {120, 0})) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

void Editor::DrawGraphics() {
    ImGui::Begin(WinName("Graphics").c_str());
    // Same options screen every Ember game gets (ember/ui/SettingsMenu.h); the editor keeps its own window mode.
    ui::SettingsMenu(&m_window, ui::MenuNoDisplay);
    ImGui::End();
}

void Editor::DrawAnimation() {
    ImGui::Begin(WinName("Animation").c_str());
    Entity e = Selected();
    MeshRendererComponent* mr = e ? e.TryGet<MeshRendererComponent>() : nullptr;
    Model* model = mr ? Assets::GetModel(mr->mesh) : nullptr;
    if (!model || model->clips.empty()) {
        ImGui::TextDisabled("%s", T("Select a character or animated model (glTF / GLB / FBX from Blender or Mixamo)."));
        ImGui::End();
        return;
    }
    auto& an = e.GetOrAdd<AnimatorComponent>();
    ImGui::Checkbox(T("Preview in the editor"), &m_previewAnimation);
    ImGui::SameLine();
    ImGui::TextDisabled(T("%s  |  %zu bones  |  %zu clips"), fs::path(model->path).filename().string().c_str(), model->nodes.size(), model->clips.size());
    ImGui::Columns(2, "anim", true);
    ImGui::SetColumnWidth(0, 220);
    ImGui::BeginChild("##clips");
    for (auto& clip : model->clips) {
        bool sel = (an.clip.empty() && &clip == &model->clips[0]) || clip.name == an.clip;
        char label[256];
        std::snprintf(label, sizeof(label), "%s  (%.2fs)", clip.name.c_str(), clip.duration);
        if (ImGui::Selectable(label, sel)) { an.clip = clip.name; an.playing = true; }
    }
    ImGui::EndChild();
    ImGui::NextColumn();
    auto info = m_scene->Animation(e);
    if (ImGui::Button(an.playing ? T("Pause") : T("Play"), {80, 0})) an.playing = !an.playing;
    ImGui::SameLine();
    if (ImGui::Button(T("Restart"), {80, 0})) an.time = 0.0f;
    ImGui::SameLine();
    ImGui::SetNextItemWidth(160);
    ImGui::SliderFloat(T("Speed"), &an.speed, 0.0f, 3.0f);
    float t = info.time;
    ImGui::SetNextItemWidth(-1);
    if (ImGui::SliderFloat("##time", &t, 0.0f, std::max(info.duration, 0.01f), "%.2f s")) { an.time = t; an.playing = false; }
    ImGui::Checkbox(T("Loop"), &an.loop); ImGui::SameLine();
    ImGui::Checkbox(T("In place (no root motion)"), &an.inPlace);
    ImGui::SliderFloat(T("Blend time"), &an.blendTime, 0.0f, 1.0f);
    DrawAnimationTester(e, model);
    ImGui::Columns(1);
    ImGui::End();
}

void Editor::DrawCinematics() {
    ImGui::Begin(WinName("Cinematics").c_str());
    // pick / create a sequence
    std::vector<Entity> seqs;
    m_scene->Each([&](Entity e) { if (e.Has<CinematicComponent>()) seqs.push_back(e); });
    Entity cur = m_cinematicId ? m_scene->FindByID(m_cinematicId) : Entity();
    if (!cur || !cur.Has<CinematicComponent>()) { cur = seqs.empty() ? Entity() : seqs[0]; m_cinematicId = cur ? cur.ID() : 0; }
    ImGui::SetNextItemWidth(220);
    if (ImGui::BeginCombo(T("Sequence"), cur ? cur.Name().c_str() : T("(none)"))) {
        for (auto& e : seqs) if (ImGui::Selectable(e.Name().c_str(), e == cur)) { m_cinematicId = e.ID(); m_selectedKey = -1; }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (ImGui::Button((std::string(ICON_PLUS "  ") + T("New sequence")).c_str())) { Entity e = CreatePrimitive("Cinematic"); e.Get<TagComponent>().name = "Cinematic"; cur = e; }
    if (!cur) { ImGui::TextDisabled("%s", T("Create a sequence, fly the camera to a shot and press 'Add key'.")); ImGui::End(); return; }
    auto& c = cur.Get<CinematicComponent>();
    ImGui::SameLine();
    ImGui::Checkbox(T("Preview through the camera"), &m_cinePreview);
    // timeline
    ImGui::SetNextItemWidth(-1);
    if (ImGui::SliderFloat("##cinetime", &m_cineTime, 0.0f, c.duration, "%.2f s")) m_cinePreview = true;
    ImVec2 tl = ImGui::GetItemRectMin(), tr = ImGui::GetItemRectMax();
    for (size_t i = 0; i < c.keys.size(); ++i) {   // key markers on the timeline
        float x = tl.x + (tr.x - tl.x) * (c.keys[i].time / std::max(c.duration, 0.01f));
        ImGui::GetWindowDrawList()->AddTriangleFilled({x - 5, tl.y - 1}, {x + 5, tl.y - 1}, {x, tl.y + 7},
                                                     (int)i == m_selectedKey ? IM_COL32(255, 200, 80, 255) : IM_COL32(255, 140, 40, 220));
    }
    if (ImGui::Button(m_cinePlaying ? ICON_PAUSE : ICON_PLAY)) { m_cinePlaying = !m_cinePlaying; m_cinePreview = true; if (m_cineTime >= c.duration) m_cineTime = 0; }
    ImGui::SameLine();
    if (ImGui::Button(ICON_BACKWARD_STEP)) m_cineTime = 0;
    ImGui::SameLine();
    if (ImGui::Button((std::string(ICON_CAMERA "  ") + T("Add key (current view)")).c_str())) {
        CameraKey k;
        k.time = m_cineTime;
        k.position = m_camera.position;
        k.rotation = {m_camera.pitch, -m_camera.yaw, 0};
        k.fov = m_camera.fov;
        if (!c.keys.empty()) { k.aperture = c.keys.back().aperture; k.focusDistance = c.keys.back().focusDistance; }
        c.keys.push_back(k);
        std::sort(c.keys.begin(), c.keys.end(), [](const CameraKey& a, const CameraKey& b) { return a.time < b.time; });
        if (m_cineTime + 0.01f >= c.duration) c.duration = m_cineTime + 2.0f;
        m_cineTime = std::min(m_cineTime + 2.0f, c.duration);
        Snapshot();
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(m_selectedKey < 0 || m_selectedKey >= (int)c.keys.size());
    if (ImGui::Button(T("Update key")) && m_selectedKey >= 0) {
        auto& k = c.keys[m_selectedKey];
        k.position = m_camera.position; k.rotation = {m_camera.pitch, -m_camera.yaw, 0};
        Snapshot();
    }
    ImGui::SameLine();
    if (ImGui::Button(T("Delete key")) && m_selectedKey >= 0) { c.keys.erase(c.keys.begin() + m_selectedKey); m_selectedKey = -1; Snapshot(); }
    ImGui::EndDisabled();

    ImGui::Columns(3, "cine", true);
    ImGui::SetColumnWidth(0, 230);
    ImGui::BeginChild("##keys", {0, 0});
    for (size_t i = 0; i < c.keys.size(); ++i) {
        char label[64];
        std::snprintf(label, sizeof(label), T("Key %zu   %.2f s"), i + 1, c.keys[i].time);
        if (ImGui::Selectable(label, (int)i == m_selectedKey)) {
            m_selectedKey = (int)i;
            m_cineTime = c.keys[i].time;
            m_camera.position = c.keys[i].position;
            m_camera.pitch = c.keys[i].rotation.x;
            m_camera.yaw = -c.keys[i].rotation.y;
            m_camera.fov = c.keys[i].fov;
        }
    }
    ImGui::EndChild();
    ImGui::NextColumn();
    ImGui::PushItemWidth(-110);
    if (m_selectedKey >= 0 && m_selectedKey < (int)c.keys.size()) {
        auto& k = c.keys[m_selectedKey];
        ImGui::DragFloat(T("Time"), &k.time, 0.05f, 0.0f, c.duration);
        ImGui::SliderFloat(T("Field of view"), &k.fov, 10.0f, 120.0f);
        ImGui::SliderFloat(T("Depth of field"), &k.aperture, 0.0f, 3.0f);
        ImGui::DragFloat(T("Focus distance (0 = auto)"), &k.focusDistance, 0.1f, 0.0f, 500.0f);
    } else {
        ImGui::TextDisabled("%s", T("Select a key to edit its lens."));
    }
    ImGui::DragFloat(T("Duration"), &c.duration, 0.1f, 0.5f, 600.0f);
    ImGui::Checkbox(T("Plays at the start"), &c.playOnStart); ImGui::SameLine();
    ImGui::Checkbox(T("Loop"), &c.loop); ImGui::SameLine();
    ImGui::Checkbox(T("Black bars"), &c.letterbox);
    char sub[256];
    std::snprintf(sub, sizeof(sub), "%s", c.subtitle.c_str());
    if (ImGui::InputText(T("Subtitle"), sub, sizeof(sub))) c.subtitle = sub;
    ImGui::PopItemWidth();
    ImGui::NextColumn();
    // recording
    ImGui::TextColored(kAccent, "%s", T("Record video"));
    const char* res[] = {"1280 x 720", "1920 x 1080", "2560 x 1440", "3840 x 2160"};
    static int resIdx = 1, fpsIdx = 0;
    ImGui::SetNextItemWidth(-1);
    ImGui::Combo("##res", &resIdx, res, 4);
    ImGui::SetNextItemWidth(-1);
    ImGui::Combo("##fps", &fpsIdx, "30 fps\00060 fps\0");
    ImGui::BeginDisabled((bool)m_recorder);
    ImGui::Checkbox(T("Path traced (best light, slow)"), &m_recordPT);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Every frame is path traced like the photo mode. Minutes per second of video, but cinema-like light."));
    if (m_recordPT) {
        ImGui::SetNextItemWidth(-1);
        ImGui::SliderInt("##spp", &m_recordSpp, 8, 1024, T("%d samples per frame"));
    }
    ImGui::EndDisabled();
    if (!m_recorder) {
        if (ImGui::Button((std::string(ICON_VIDEO "  ") + T("Record the cinematic")).c_str(), {-1, 30})) {
            const int sizes[4][2] = {{1280, 720}, {1920, 1080}, {2560, 1440}, {3840, 2160}};
            m_recordW = sizes[resIdx][0]; m_recordH = sizes[resIdx][1];
            m_recordFps = fpsIdx ? 60 : 30;
            m_recordTotal = std::max(1, (int)(c.duration * m_recordFps));
            m_recordFrame = 0;
            auto stamp = std::to_string((long long)std::chrono::system_clock::now().time_since_epoch().count() / 1000000);
            m_recorder = std::make_unique<FrameRecorder>();
            m_recorder->Start((fs::current_path() / "recordings" / (cur.Name() + "_" + stamp)).string(), m_recordFps);
            m_recordFb = std::make_unique<Framebuffer>(m_recordW, m_recordH);
            m_recordSample = 0;
            m_cineTime = 0.0f;
            m_cinePreview = true;
        }
        ImGui::TextDisabled("%s", FrameRecorder::FfmpegAvailable() ? T("ffmpeg found: an MP4 will be created.") : T("Saves a JPG sequence (install ffmpeg for MP4)."));
        if (!m_lastVideo.empty()) ImGui::TextWrapped("%s %s", T("Last:"), m_lastVideo.c_str());
    } else {
        ImGui::ProgressBar((float)m_recordFrame / m_recordTotal, {-1, 0});
        if (ImGui::Button(T("Cancel"), {-1, 0})) m_recordTotal = m_recordFrame;
    }
    ImGui::Columns(1);
    if (m_cinePlaying && !m_recorder) {
        m_cineTime += ImGui::GetIO().DeltaTime;
        if (m_cineTime >= c.duration) { m_cineTime = c.loop ? 0.0f : c.duration; m_cinePlaying = c.loop; }
    }
    ImGui::End();
}

// Renders one frame of the cinematic per editor frame at the recording resolution (offline, so any
// quality setting records smoothly at the target fps).
void Editor::RecordStep() {
    if (!m_recorder) return;
    Entity cur = m_cinematicId ? m_scene->FindByID(m_cinematicId) : Entity();
    if (!cur || !cur.Has<CinematicComponent>() || m_recordFrame >= m_recordTotal) {
        std::string video = m_recorder->Stop();
        m_lastVideo = video.empty() ? m_recorder->Folder() : video;
        EMBER_INFO("Cinematic saved to %s", m_lastVideo.c_str());
        m_recorder.reset();
        m_recordFb.reset();
        m_recordSample = 0;
        return;
    }
    float dt = 1.0f / m_recordFps;
    if (m_recordPT) {
        // Path traced: several samples per editor frame (the editor stays responsive), one video frame when done.
        auto start = std::chrono::steady_clock::now();
        if (m_recordSample == 0) {
            m_cineTime = m_recordFrame * dt;
            if (m_state == State::Play) m_scene->Update(dt); else m_scene->AnimatePreview(dt);
            Renderer::ResetPathTrace();   // things moved since the last frame
        }
        RenderCamera cam = Scene::EvaluateCinematic(cur.Get<CinematicComponent>(), m_cineTime, m_recordW, m_recordH);
        auto& pt = Renderer::PathTracing();
        int keepMax = pt.maxSamples;
        pt.enabled = true;
        pt.maxSamples = m_recordSpp;
        do {
            m_recordFb->Bind();
            m_scene->Render(cam, m_recordW, m_recordH);
            Renderer::EndScene();
            ++m_recordSample;
        } while (m_recordSample < m_recordSpp && std::chrono::steady_clock::now() - start < std::chrono::milliseconds(150));
        pt.enabled = false;
        pt.maxSamples = keepMax;
        if (m_recordSample >= m_recordSpp) {
            m_recordFb->Bind();
            m_recorder->Capture(m_recordW, m_recordH);
            m_recordSample = 0;
            ++m_recordFrame;
        }
        Framebuffer::BindDefault(m_window.Width(), m_window.Height());
        return;
    }
    m_cineTime = m_recordFrame * dt;
    if (m_state == State::Play) m_scene->Update(dt); else m_scene->AnimatePreview(dt);
    RenderCamera cam = Scene::EvaluateCinematic(cur.Get<CinematicComponent>(), m_cineTime, m_recordW, m_recordH);
    m_recordFb->Bind();
    m_scene->Render(cam, m_recordW, m_recordH);
    Renderer::EndScene();
    m_recordFb->Bind();
    m_recorder->Capture(m_recordW, m_recordH);
    Framebuffer::BindDefault(m_window.Width(), m_window.Height());
    ++m_recordFrame;
}

Entity Editor::SpawnModel(const std::string& path) {
    Model* m = Assets::GetModel(path);
    if (!m) { EMBER_ERROR("Could not import '%s'", path.c_str()); return {}; }
    Entity e = m_scene->CreateEntity(fs::path(path).stem().string());
    e.Add<MeshRendererComponent>().mesh = path;
    glm::vec3 size = m->boundsMax - m->boundsMin;
    float biggest = std::max(size.x, std::max(size.y, size.z));
    if (biggest > 20.0f) e.Transform().scale = glm::vec3(2.0f / biggest);   // e.g. centimetre-scale exports
    glm::vec3 p = m_camera.position + m_camera.Forward() * 6.0f;
    float ground = 0.0f;
    if (m_scene->TerrainHeight(p.x, p.z, ground)) p.y = ground; else p.y = 0.0f;
    e.Transform().position = p;
    if (!m->clips.empty()) e.Add<AnimatorComponent>();
    Select(e);
    Snapshot();
    EMBER_INFO("Added '%s' (%zu animations)", path.c_str(), m->clips.size());
    return e;
}

// ---------------------------------------------------------------- actions ---
void Editor::NewScene() {
    if (m_state == State::Play) Stop();
    m_scene = std::make_unique<Scene>();
    m_scene->name = "New Scene";
    Entity cam = m_scene->CreateEntity("Main Camera");
    cam.Add<CameraComponent>();
    cam.Transform().position = {0, 4, 10};
    cam.Transform().rotation = {-15, 0, 0};
    Entity ground = m_scene->CreateEntity("Ground");
    ground.Transform().position = {0, -0.5f, 0};
    ground.Transform().scale = {20, 1, 20};
    auto& mr = ground.Add<MeshRendererComponent>();
    mr.texture = "textures/grid.png";
    mr.tiling = {5, 5};
    ground.Add<RigidBodyComponent>().type = BodyType::Static;
    ground.Add<BoxColliderComponent>();
    m_scenePath.clear();
    m_selectedId = 0;
    m_undo.clear(); m_redo.clear();
    Snapshot();
    m_dirty = false;
    SetTitle();
}

void Editor::OpenScene(const std::string& path) {
    if (m_state == State::Play) Stop();
    auto s = std::make_unique<Scene>();
    if (!SceneSerializer::Load(*s, path)) return;
    m_scene = std::move(s);
    m_scenePath = path;
    m_selectedId = 0;
    CameraFromScene();
    m_undo.clear(); m_redo.clear();
    Snapshot();
    m_dirty = false;
    SetTitle();
}

void Editor::SaveScene() {
    if (m_state == State::Play) { EMBER_WARN("Stop the game before saving"); return; }
    if (m_scenePath.empty()) { m_saveAsPopup = true; return; }
    m_gsSaved = true;
    fs::path root = m_projectDir.empty() ? fs::path(AssetRoot()) : fs::path(m_projectDir);   // a game saves into its own folder
    std::error_code ec;
    fs::create_directories((root / m_scenePath).parent_path(), ec);
    if (SceneSerializer::Save(*m_scene, (root / m_scenePath).string())) {
        m_dirty = false;
        SaveProjectFiles();
        SetTitle();
    }
}

void Editor::SaveSceneAs(const std::string& path) {
    m_scenePath = path;
    if (m_scenePath.find(".scene.json") == std::string::npos) m_scenePath += ".scene.json";
    SaveScene();
}

void Editor::Play() {
    if (m_state == State::Play) return;
    StopTestDrive();
    m_gsPlayed = true;
    m_playSnapshot = SceneSerializer::ToString(*m_scene);
    m_state = State::Play;
    m_scene->paused = false;
    m_scene->timeScale = m_timeScale;
    m_hud.mapOpen = false;
    m_hud.journalOpen = false;
    m_hud.elapsed = 0.0f;
    m_hud.map.Invalidate();
    if (m_playFromCamera && !m_camera.mode2D) {
        if (Entity p = m_scene->Player()) {
            glm::vec3 at = m_camera.position + m_camera.Forward() * 3.0f;
            float g;
            if (m_scene->TerrainHeight(at.x, at.z, g)) at.y = std::max(at.y, g + 0.1f);
            p.Transform().position = at;
            p.Transform().rotation.y = -m_camera.yaw;
        }
    }
    m_scene->Start();
    m_scene->game.godMode = m_godMode;
    ImGui::SetWindowFocus(WinName("Viewport").c_str());
    EMBER_INFO("%s", T("Testing the game - press Stop (or Ctrl+P) to go back to editing"));
    SetTitle();
}

void Editor::Stop() {
    if (m_state != State::Play) return;
    m_scene->Stop();
    auto restored = std::make_unique<Scene>();
    SceneSerializer::FromString(*restored, m_playSnapshot);
    m_scene = std::move(restored);
    m_state = State::Edit;
    Input::SetEnabled(true);
    Input::SetCursorLocked(false);
    m_hud.mapOpen = false;
    EMBER_INFO("%s", T("Back to editing (changes made while playing were undone)"));
    SetTitle();
}

void Editor::Restart() {
    if (m_state != State::Play) return;
    Stop();
    Play();
}

Entity Editor::CreatePrimitive(const std::string& kind) {
    if (m_state == State::Play) return {};
    Entity e = m_scene->CreateEntity(kind);
    // Place new objects in front of the camera
    if (m_camera.mode2D) e.Transform().position = glm::vec3(glm::round(m_camera.center2D), 0.0f);
    else e.Transform().position = glm::round(m_camera.position + m_camera.Forward() * 8.0f);
    if (kind == "Cube" || kind == "Sphere" || kind == "Cylinder" || kind == "Plane") {
        e.Add<MeshRendererComponent>().mesh = kind;
        if (kind == "Sphere") e.Add<SphereColliderComponent>();
        else if (kind == "Plane") { e.Add<BoxColliderComponent>().halfExtents = {0.5f, 0.01f, 0.5f}; e.Transform().scale = {10, 1, 10}; }
        else e.Add<BoxColliderComponent>();
    } else if (kind == "Arch" || kind == "Stairs") {
        auto& mr = e.Add<MeshRendererComponent>();
        mr.mesh = kind;
        mr.texture = "textures/nature/stone_albedo.png";
        mr.normalMap = "textures/nature/stone_normal.png";
        mr.ormMap = "textures/nature/stone_orm.png";
        mr.triplanar = true;
        mr.triplanarScale = 0.35f;
        mr.moss = 0.4f;
        e.Transform().scale = {4, 4, 1.2f};
        e.Add<BoxColliderComponent>();
    } else if (kind == "Tree" || kind == "Bush" || kind == "Rock" || kind == "Fern" || kind == "Vines") {
        static int counter = 0;
        int variants = kind == "Tree" || kind == "Rock" ? 6 : 3;
        e.Add<MeshRendererComponent>().mesh = kind + " " + std::to_string(1 + (counter++ % variants));
        if (kind == "Rock") e.Add<BoxColliderComponent>().halfExtents = {0.45f, 0.3f, 0.45f};
        if (kind == "Tree") { auto& b = e.Add<BoxColliderComponent>(); b.halfExtents = {0.5f, 4.0f, 0.5f}; b.offset = {0, 4, 0}; }
    } else if (kind == "Terrain") {
        e.Add<TerrainComponent>();
        e.Transform().position = glm::vec3(0);
        m_camera.position = {0, 30, 40};
    } else if (kind == "Water") {
        e.Add<WaterComponent>();
        e.Transform().scale = {20, 1, 20};
    } else if (kind == "Decal") {
        auto& d = e.Add<DecalComponent>();
        d.texture = "textures/nature/decal_moss.png";
        e.Transform().scale = {3, 1, 3};
    } else if (kind == "Fire" || kind == "Smoke" || kind == "Dust" || kind == "Fireflies" || kind == "Falling Leaves" ||
               kind == "Rain" || kind == "Mist") {
        ApplyParticlePreset(e.Add<ParticleEmitterComponent>(), kind);
        if (kind == "Rain" || kind == "Falling Leaves") e.Transform().position.y += 10.0f;
        if (kind == "Fire") { auto& l = e.Add<PointLightComponent>(); l.color = {1, 0.6f, 0.3f}; l.intensity = 3; l.range = 8; }
    } else if (kind == "Cinematic") {
        auto& c = e.Add<CinematicComponent>();
        CameraKey k;
        k.position = m_camera.position;
        k.rotation = {m_camera.pitch, -m_camera.yaw, 0};
        k.fov = m_camera.fov;
        c.keys.push_back(k);
        m_cinematicId = e.ID();
    } else if (kind == "Breakable Wall") {
        auto& mr = e.Add<MeshRendererComponent>();
        mr.texture = "textures/nature/stone_albedo.png";
        mr.normalMap = "textures/nature/stone_normal.png";
        mr.ormMap = "textures/nature/stone_orm.png";
        mr.triplanar = true;
        mr.triplanarScale = 0.35f;
        mr.moss = 0.5f;
        e.Transform().scale = {4, 3, 0.8f};
        e.Transform().position.y += 1.5f;
        e.Add<BoxColliderComponent>();
        e.Add<DestructibleComponent>();
    } else if (kind == "Sprite") {
        e.Add<SpriteRendererComponent>();
    } else if (kind == "Camera") {
        auto& c = e.Add<CameraComponent>();
        c.primary = false;
        c.orthographic = m_camera.mode2D;
    } else if (kind == "Point Light") {
        e.Add<PointLightComponent>();
    }
    Select(e);
    Snapshot();
    return e;
}

void Editor::DuplicateSelected() {
    Entity e = Selected();
    if (!e || m_state == State::Play) return;
    Entity d = m_scene->Duplicate(e);
    d.Get<TagComponent>().name = e.Name() + " (copy)";
    d.Transform().position += m_camera.mode2D ? glm::vec3(1, 0, 0) : glm::vec3(1, 0, 1);
    Select(d);
    Snapshot();
}

void Editor::DeleteSelected() {
    Entity e = Selected();
    if (!e || m_state == State::Play) return;
    m_scene->DestroyEntity(e);
    m_selectedId = 0;
    Snapshot();
}

void Editor::FocusSelected() {
    Entity e = Selected();
    if (!e) return;
    glm::vec3 p = e.Transform().position;
    if (m_camera.mode2D) { m_camera.center2D = glm::vec2(p); return; }
    float dist = 4.0f + glm::length(e.Transform().scale) * 1.5f;
    m_camera.position = p - m_camera.Forward() * dist;
}

// ------------------------------------------------------------------- undo ---
void Editor::Snapshot() {
    std::string s = SceneSerializer::ToString(*m_scene);
    if (!m_undo.empty() && m_undo.back() == s) return;
    m_undo.push_back(std::move(s));
    if (m_undo.size() > 100) m_undo.pop_front();
    m_redo.clear();
    Renderer::ResetPathTrace();
    if (m_undo.size() > 1) { m_dirty = true; SetTitle(); }
}

void Editor::TrackEdits() {
    if (m_state != State::Edit) { m_wasEditing = false; return; }
    bool editing = ImGui::IsAnyItemActive() || ImGuizmo::IsUsing();
    if (m_wasEditing && !editing) Snapshot();   // an edit just finished
    m_wasEditing = editing;
}

void Editor::Undo() {
    if (m_state != State::Edit || m_undo.size() < 2) return;
    m_redo.push_back(m_undo.back());
    m_undo.pop_back();
    uint64_t sel = m_selectedId;
    SceneSerializer::FromString(*m_scene, m_undo.back());
    m_selectedId = m_scene->FindByID(sel) ? sel : 0;
    m_dirty = true;
    Renderer::ResetPathTrace();
    SetTitle();
}

void Editor::Redo() {
    if (m_state != State::Edit || m_redo.empty()) return;
    m_undo.push_back(m_redo.back());
    m_redo.pop_back();
    uint64_t sel = m_selectedId;
    SceneSerializer::FromString(*m_scene, m_undo.back());
    m_selectedId = m_scene->FindByID(sel) ? sel : 0;
    m_dirty = true;
    Renderer::ResetPathTrace();
    SetTitle();
}

void Editor::SavePhoto() {
    auto stamp = std::to_string((long long)std::chrono::system_clock::now().time_since_epoch().count() / 1000000);
    std::string path = (fs::current_path() / "screenshots" / ("photo_" + stamp + ".png")).string();
    m_viewportFb->Bind();
    if (FrameRecorder::SaveScreenshot(path, m_viewportFb->Width(), m_viewportFb->Height())) EMBER_INFO("%s %s", T("Picture saved:"), path.c_str());
    Framebuffer::BindDefault(m_window.Width(), m_window.Height());
}

// ------------------------------------------------------------- world picking ---
// Point in the world under the mouse: objects, shapes and terrain (or the ground plane).
bool Editor::MouseToWorld(const glm::vec2& mouse, glm::vec3& out, Entity ignore) {
    RenderCamera cam = m_camera.Build(m_viewportSize.x / m_viewportSize.y);
    glm::vec2 ndc(mouse.x / m_viewportSize.x * 2.0f - 1.0f, 1.0f - mouse.y / m_viewportSize.y * 2.0f);
    glm::mat4 inv = glm::inverse(cam.projection * cam.view);
    glm::vec4 a = inv * glm::vec4(ndc, -1, 1), b = inv * glm::vec4(ndc, 1, 1);
    glm::vec3 ro = glm::vec3(a) / a.w, rd = glm::normalize(glm::vec3(b) / b.w - ro);
    if (m_camera.mode2D) { out = glm::vec3(ro.x, ro.y, 0.0f); return true; }
    Scene::RayHit hit;
    if (m_scene->Raycast(ro, rd, 3000.0f, hit, ignore)) { out = hit.point; return true; }
    if (std::abs(rd.y) > 1e-4f) {
        float t = -ro.y / rd.y;
        if (t > 0.0f && t < 5000.0f) { out = ro + rd * t; return true; }
    }
    return false;
}

void Editor::SculptStep(float dt) {
    ImGuiIO& io = ImGui::GetIO();
    if (!m_viewportHovered && !m_brushActive) return;
    glm::vec2 local(io.MousePos.x - m_viewportPos.x, io.MousePos.y - m_viewportPos.y);
    RenderCamera cam = m_camera.Build(m_viewportSize.x / m_viewportSize.y);
    glm::vec2 ndc(local.x / m_viewportSize.x * 2.0f - 1.0f, 1.0f - local.y / m_viewportSize.y * 2.0f);
    glm::mat4 inv = glm::inverse(cam.projection * cam.view);
    glm::vec4 a = inv * glm::vec4(ndc, -1, 1), b = inv * glm::vec4(ndc, 1, 1);
    glm::vec3 ro = glm::vec3(a) / a.w, rd = glm::normalize(glm::vec3(b) / b.w - ro);
    // march the terrain only (objects do not block the brush)
    float prev = 0.0f, g;
    bool found = false;
    for (float t = 0.5f; t < 2500.0f; t *= 1.03f) {
        glm::vec3 p = ro + rd * t;
        if (!m_scene->TerrainHeight(p.x, p.z, g)) return;
        if (p.y < g) {
            float lo = prev, hi = t;
            for (int i = 0; i < 10; ++i) {
                float mid = (lo + hi) * 0.5f;
                glm::vec3 q = ro + rd * mid;
                float gq;
                m_scene->TerrainHeight(q.x, q.z, gq);
                if (q.y < gq) hi = mid; else lo = mid;
            }
            m_brushPoint = ro + rd * hi;
            found = true;
            break;
        }
        prev = t;
    }
    if (!found) { if (!ImGui::IsMouseDown(ImGuiMouseButton_Left) && m_brushActive) { m_brushActive = false; Snapshot(); } return; }
    m_brushHit = true;
    bool down = ImGui::IsMouseDown(ImGuiMouseButton_Left) && !ImGui::IsMouseDown(ImGuiMouseButton_Right);
    if (down && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        m_brushActive = true;
        m_brushTarget = m_brushPoint.y;   // flatten levels to where the stroke started
    }
    if (m_brushActive && down) {
        int mode = m_brushMode;
        if (io.KeyShift && mode <= 1) mode = 1 - mode;   // Shift: opposite (raise <-> lower)
        float rate = mode <= 1 ? m_brushStrength * 6.0f * dt : mode == 4 ? m_brushStrength * 4.0f * dt : std::min(1.0f, m_brushStrength * 4.0f * dt);
        m_scene->SculptTerrain({m_brushPoint.x, m_brushPoint.z}, m_brushRadius, rate, mode, m_brushTarget);
        m_dirty = true;
    }
    if (m_brushActive && !down) { m_brushActive = false; Snapshot(); }
}

} // namespace editor
