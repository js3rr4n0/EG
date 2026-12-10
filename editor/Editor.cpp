#include "Editor.h"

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

namespace fs = std::filesystem;

namespace editor {

// ======================================================== helpers ===========
static const ImVec4 kAccent{1.0f, 0.55f, 0.18f, 1.0f};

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
static bool Vec3Control(const char* label, glm::vec3& v, float reset = 0.0f, float speed = 0.05f) {
    bool changed = false;
    ImGui::PushID(label);
    ImGui::Columns(2, nullptr, false);
    ImGui::SetColumnWidth(0, 90.0f);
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

static std::vector<std::string> ListAssets(const std::string& sub, std::initializer_list<const char*> exts) {
    std::vector<std::string> out;
    fs::path dir = fs::path(AssetRoot()) / sub;
    if (!fs::exists(dir)) return out;
    for (auto& e : fs::recursive_directory_iterator(dir)) {
        if (!e.is_regular_file()) continue;
        std::string name = e.path().filename().string();
        for (auto* ext : exts)
            if (name.size() >= std::strlen(ext) && name.compare(name.size() - std::strlen(ext), std::strlen(ext), ext) == 0)
                out.push_back(fs::relative(e.path(), AssetRoot()).generic_string());
    }
    std::sort(out.begin(), out.end());
    return out;
}

// Combo listing asset files, also accepts drag & drop from the Content Browser.
static bool AssetCombo(const char* label, std::string& value, const std::vector<std::string>& options) {
    bool changed = false;
    if (ImGui::BeginCombo(label, value.empty() ? "(none)" : value.c_str())) {
        if (ImGui::Selectable("(none)", value.empty())) { value.clear(); changed = true; }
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
        rc.projection = glm::perspective(glm::radians(fov), aspect, 0.05f, 1000.0f);
    }
    return rc;
}

// =========================================================== Editor =========
Editor::Editor(Window& window, std::string startScene) : m_window(window) {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable | ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = "ember_editor.ini";
    float xs = 1.0f, ys = 1.0f;
    glfwGetWindowContentScale(window.Native(), &xs, &ys);
    ApplyTheme();
    ImGui::GetStyle().FontSizeBase = 15.0f;
    ImGui::GetStyle().FontScaleDpi = xs;
    ImGui::GetStyle().ScaleAllSizes(xs);
    m_firstLayout = !fs::exists(io.IniFilename);
    ImGui_ImplGlfw_InitForOpenGL(window.Native(), true);
    ImGui_ImplOpenGL3_Init("#version 330");

    m_viewportFb = std::make_unique<Framebuffer>(1280, 720);
    m_scene = std::make_unique<Scene>();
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
    while (!m_window.ShouldClose()) {
        m_window.PollEvents();
        Input::NewFrame();
        float now = m_window.Time();
        float dt = autoFrames > 0 ? 1.0f / 60.0f : now - last;
        last = now;
        if (autoPlay && frame == 2) Play();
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
    m_lastStats = Stats();
    Stats() = {};
    m_fpsAccum += dt; ++m_fpsFrames;
    if (m_fpsAccum >= 0.5f) { m_fps = m_fpsFrames / m_fpsAccum; m_frameMs = 1000.0f * m_fpsAccum / m_fpsFrames; m_fpsAccum = 0; m_fpsFrames = 0; }

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    ImGuizmo::BeginFrame();

    HandleShortcuts();
    DrawDockspace();
    DrawViewport(dt);
    DrawHierarchy();
    DrawInspector();
    DrawEnvironment();
    DrawContentBrowser();
    DrawConsole();
    DrawStats();
    DrawGraphics();
    DrawAnimation();
    DrawCinematics();
    DrawPopups();
    RecordStep();
    TrackEdits();

    ImGui::Render();
    Framebuffer::BindDefault(m_window.Width(), m_window.Height());
    glClearColor(0.08f, 0.08f, 0.09f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

void Editor::SetTitle() {
    std::string name = m_scenePath.empty() ? "Untitled" : fs::path(m_scenePath).filename().string();
    m_window.SetTitle("Ember Editor - " + name + (m_dirty ? " *" : "") + (m_state == State::Play ? "  [PLAYING]" : ""));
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
        if (ImGui::IsKeyPressed(ImGuiKey_W, false)) m_gizmoOp = 0;
        if (ImGui::IsKeyPressed(ImGuiKey_E, false)) m_gizmoOp = 1;
        if (ImGui::IsKeyPressed(ImGuiKey_R, false)) m_gizmoOp = 2;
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
        ImGuiID left = ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, 0.18f, nullptr, &center);
        ImGuiID right = ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, 0.27f, nullptr, &center);
        ImGuiID bottom = ImGui::DockBuilderSplitNode(center, ImGuiDir_Down, 0.28f, nullptr, &center);
        ImGuiID leftBottom = ImGui::DockBuilderSplitNode(left, ImGuiDir_Down, 0.35f, nullptr, &left);
        ImGui::DockBuilderDockWindow("Viewport", center);
        ImGui::DockBuilderDockWindow("Hierarchy", left);
        ImGui::DockBuilderDockWindow("Stats", leftBottom);
        ImGui::DockBuilderDockWindow("Inspector", right);
        ImGui::DockBuilderDockWindow("World", right);
        ImGui::DockBuilderDockWindow("Graphics", right);
        ImGui::DockBuilderDockWindow("Content", bottom);
        ImGui::DockBuilderDockWindow("Console", bottom);
        ImGui::DockBuilderDockWindow("Animation", bottom);
        ImGui::DockBuilderDockWindow("Cinematics", bottom);
        ImGui::DockBuilderFinish(id);
    }
    ImGui::DockSpace(id, {0, 0}, ImGuiDockNodeFlags_None);
    ImGui::End();
}

void Editor::DrawCreateItems() {
    const char* groups[][9] = {
        {"Basic", "Empty", "Cube", "Sphere", "Cylinder", "Plane", "Arch", "Stairs", nullptr},
        {"Nature", "Terrain", "Water", "Tree", "Bush", "Rock", "Fern", "Vines", nullptr},
        {"Effects", "Fire", "Smoke", "Dust", "Fireflies", "Falling Leaves", "Rain", "Mist", nullptr},
        {"Other", "Sprite", "Camera", "Point Light", "Decal", "Cinematic", "Breakable Wall", nullptr},
    };
    for (auto& g : groups) {
        ImGui::SeparatorText(g[0]);
        for (int i = 1; i < 9 && g[i]; ++i) if (ImGui::MenuItem(g[i])) CreatePrimitive(g[i]);
    }
}

void Editor::DrawMenuBar() {
    if (!ImGui::BeginMainMenuBar()) return;
    ImGui::TextColored(kAccent, "EMBER");
    if (ImGui::BeginMenu("File")) {
        if (ImGui::MenuItem("New Scene", "Ctrl+N")) NewScene();
        if (ImGui::MenuItem("Open Scene...", "Ctrl+O")) m_openScenePopup = true;
        if (ImGui::MenuItem("Save", "Ctrl+S")) SaveScene();
        if (ImGui::MenuItem("Save As...")) m_saveAsPopup = true;
        ImGui::Separator();
        if (ImGui::MenuItem("Exit")) m_window.Close();
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Edit")) {
        if (ImGui::MenuItem("Undo", "Ctrl+Z", false, m_undo.size() > 1)) Undo();
        if (ImGui::MenuItem("Redo", "Ctrl+Y", false, !m_redo.empty())) Redo();
        ImGui::Separator();
        if (ImGui::MenuItem("Duplicate", "Ctrl+D", false, (bool)Selected())) DuplicateSelected();
        if (ImGui::MenuItem("Delete", "Del", false, (bool)Selected())) DeleteSelected();
        if (ImGui::MenuItem("Focus Selection", "F", false, (bool)Selected())) FocusSelected();
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Create")) {
        DrawCreateItems();
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("View")) {
        ImGui::MenuItem("Show Colliders", nullptr, &m_showColliders);
        ImGui::MenuItem("Show Grid", nullptr, &m_showGrid);
        ImGui::MenuItem("2D Mode", nullptr, &m_camera.mode2D);
        ImGui::MenuItem("Preview Animations", nullptr, &m_previewAnimation);
        if (ImGui::MenuItem("Screenshot (viewport)")) {
            m_viewportFb->Bind();
            auto stamp = std::to_string((long long)std::chrono::system_clock::now().time_since_epoch().count() / 1000000);
            FrameRecorder::SaveScreenshot((fs::current_path() / "screenshots" / ("viewport_" + stamp + ".png")).string(), m_viewportFb->Width(), m_viewportFb->Height());
            Framebuffer::BindDefault(m_window.Width(), m_window.Height());
        }
        if (ImGui::MenuItem("Reset Layout")) m_firstLayout = true;
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Help")) {
        if (ImGui::MenuItem("Controls", "F1")) m_helpPopup = true;
        ImGui::EndMenu();
    }
    ImGui::EndMainMenuBar();
}

void Editor::DrawToolbar() {
    auto toggle = [](const char* label, bool on, const char* tip) {
        if (on) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.85f, 0.45f, 0.15f, 1.0f));
        bool pressed = ImGui::Button(label);
        if (on) ImGui::PopStyleColor();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tip);
        ImGui::SameLine();
        return pressed;
    };
    if (toggle("Move", m_gizmoOp == 0, "Move tool (W)")) m_gizmoOp = 0;
    if (toggle("Rotate", m_gizmoOp == 1, "Rotate tool (E)")) m_gizmoOp = 1;
    if (toggle("Scale", m_gizmoOp == 2, "Scale tool (R)")) m_gizmoOp = 2;
    if (toggle(m_gizmoLocal ? "Local" : "World", false, "Gizmo space")) m_gizmoLocal = !m_gizmoLocal;
    ImGui::SameLine(0, 16);
    if (toggle(m_camera.mode2D ? "2D" : "3D", m_camera.mode2D, "Switch the editor camera between 2D and 3D")) m_camera.mode2D = !m_camera.mode2D;

    // Centered play controls
    float w = 190.0f;
    ImGui::SetCursorPosX((ImGui::GetWindowWidth() - w) * 0.5f);
    bool playing = m_state == State::Play;
    ImGui::PushStyleColor(ImGuiCol_Button, playing ? ImVec4(0.75f, 0.2f, 0.2f, 1) : ImVec4(0.2f, 0.6f, 0.3f, 1));
    if (ImGui::Button(playing ? "  Stop  " : "  Play  ")) { if (playing) Stop(); else Play(); }
    ImGui::PopStyleColor();
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Play / Stop (Ctrl+P)");
    ImGui::SameLine();
    ImGui::BeginDisabled(!playing);
    if (toggle(m_scene->paused ? "Resume" : "Pause", m_scene->paused, "Pause the game")) m_scene->paused = !m_scene->paused;
    ImGui::EndDisabled();

    ImGui::SameLine(ImGui::GetWindowWidth() - 230.0f);
    ImGui::TextDisabled("%.0f FPS  |  %.0f MB RAM", m_fps, ProcessMemoryMB());
}

// --------------------------------------------------------------- viewport ---
void Editor::DrawViewport(float dt) {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
    ImGui::Begin("Viewport");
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

    // --- camera controls (edit mode) ---
    if (m_state == State::Edit && m_viewportHovered) {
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
                if (io.MouseWheel != 0.0f) m_camera.speed = glm::clamp(m_camera.speed * (1.0f + io.MouseWheel * 0.15f), 1.0f, 100.0f);
            } else if (io.MouseWheel != 0.0f) {
                m_camera.position += m_camera.Forward() * io.MouseWheel * 1.5f;
            }
            if (ImGui::IsMouseDown(ImGuiMouseButton_Middle)) {
                glm::vec3 f = m_camera.Forward();
                glm::vec3 r = glm::normalize(glm::cross(f, glm::vec3(0, 1, 0)));
                glm::vec3 u = glm::cross(r, f);
                m_camera.position += (-r * io.MouseDelta.x + u * io.MouseDelta.y) * 0.02f;
            }
        }
    }

    // --- update + render ---
    Input::SetEnabled(m_state == State::Play && m_viewportFocused);
    if (m_state == State::Play) m_scene->Update(dt);
    else if (m_previewAnimation) m_scene->AnimatePreview(dt);

    RenderCamera cam;
    Entity cineEnt = m_cinematicId ? m_scene->FindByID(m_cinematicId) : Entity();
    bool cineView = cineEnt && cineEnt.Has<CinematicComponent>() && (m_cinePreview || m_recorder);
    if (m_state == State::Play && m_scene->ActiveCinematic()) {
        auto c = m_scene->ActiveCinematic();
        cam = Scene::EvaluateCinematic(c.Get<CinematicComponent>(), c.Get<CinematicComponent>().time, fbw, fbh);
    } else if (cineView) cam = Scene::EvaluateCinematic(cineEnt.Get<CinematicComponent>(), m_cineTime, fbw, fbh);
    else if (m_state == State::Play) cam = m_scene->CameraFor(m_scene->PrimaryCamera(), fbw, fbh);
    else cam = m_camera.Build(aspect);

    m_viewportFb->Bind();
    m_scene->Render(cam, fbw, fbh);
    if (m_state == State::Edit && !cineView) {
        Renderer::SetGrid(m_showGrid, m_camera.mode2D);
        DrawEditorOverlays();
    } else {
        Renderer::SetGrid(false);
    }
    Renderer::EndScene();
    Framebuffer::BindDefault(m_window.Width(), m_window.Height());

    ImGui::Image((ImTextureID)(intptr_t)m_viewportFb->ColorTexture(), avail, {0, 1}, {1, 0});
    if (cineView || (m_state == State::Play && m_scene->ActiveCinematic())) {   // letterbox preview
        float bar = m_viewportSize.y * 0.1f;
        ImDrawList* dlb = ImGui::GetWindowDrawList();
        dlb->AddRectFilled({m_viewportPos.x, m_viewportPos.y}, {m_viewportPos.x + m_viewportSize.x, m_viewportPos.y + bar}, IM_COL32(0, 0, 0, 255));
        dlb->AddRectFilled({m_viewportPos.x, m_viewportPos.y + m_viewportSize.y - bar}, {m_viewportPos.x + m_viewportSize.x, m_viewportPos.y + m_viewportSize.y}, IM_COL32(0, 0, 0, 255));
    }

    // Drop a scene file from the content browser to open it
    if (ImGui::BeginDragDropTarget()) {
        if (auto* p = ImGui::AcceptDragDropPayload("EMBER_ASSET")) {
            std::string path = (const char*)p->Data;
            if (path.find(".scene.json") != std::string::npos && m_state == State::Edit) OpenScene(path);
            else if (m_state == State::Edit && (path.find(".glb") != std::string::npos || path.find(".gltf") != std::string::npos ||
                                                path.find(".fbx") != std::string::npos || path.find(".obj") != std::string::npos)) SpawnModel(path);
        }
        ImGui::EndDragDropTarget();
    }

    // --- gizmo ---
    Entity sel = Selected();
    bool gizmoActive = false;
    if (m_state == State::Edit && sel) {
        ImGuizmo::SetOrthographic(cam.orthographic);
        ImGuizmo::SetDrawlist();
        ImGuizmo::SetRect(m_viewportPos.x, m_viewportPos.y, m_viewportSize.x, m_viewportSize.y);
        auto& tf = sel.Transform();
        glm::mat4 model = tf.Matrix();
        ImGuizmo::OPERATION op = m_gizmoOp == 0 ? ImGuizmo::TRANSLATE : m_gizmoOp == 1 ? ImGuizmo::ROTATE : ImGuizmo::SCALE;
        if (m_camera.mode2D && m_gizmoOp == 0) op = (ImGuizmo::OPERATION)(ImGuizmo::TRANSLATE_X | ImGuizmo::TRANSLATE_Y);
        if (m_camera.mode2D && m_gizmoOp == 1) op = ImGuizmo::ROTATE_Z;
        bool snap = io.KeyCtrl;
        float snapVal = m_gizmoOp == 1 ? 15.0f : 0.5f;
        float snaps[3] = {snapVal, snapVal, snapVal};
        if (ImGuizmo::Manipulate(glm::value_ptr(cam.view), glm::value_ptr(cam.projection), op,
                                 m_gizmoLocal ? ImGuizmo::LOCAL : ImGuizmo::WORLD, glm::value_ptr(model),
                                 nullptr, snap ? snaps : nullptr)) {
            glm::vec3 scale, translation, skew;
            glm::vec4 persp;
            glm::quat rot;
            glm::decompose(model, scale, rot, translation, skew, persp);
            tf.position = translation;
            if (m_gizmoOp == 1) tf.rotation = glm::degrees(glm::eulerAngles(rot));
            if (m_gizmoOp == 2) tf.scale = scale;
        }
        gizmoActive = ImGuizmo::IsOver() || ImGuizmo::IsUsing();
    }

    // --- click to select ---
    if (m_state == State::Edit && m_viewportHovered && !gizmoActive && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        glm::vec2 local(io.MousePos.x - m_viewportPos.x, io.MousePos.y - m_viewportPos.y);
        Select(Pick(local));
    }

    // --- overlay text ---
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 tp(m_viewportPos.x + 10, m_viewportPos.y + 8);
    if (m_state == State::Play) {
        dl->AddRectFilled({m_viewportPos.x, m_viewportPos.y}, {m_viewportPos.x + m_viewportSize.x, m_viewportPos.y + 3}, IM_COL32(60, 200, 90, 255));
        dl->AddText(tp, IM_COL32(255, 255, 255, 200), m_viewportFocused ? "PLAYING - click Stop or Ctrl+P to return to editing"
                                                                       : "PLAYING - click the viewport to give the game keyboard focus");
    } else {
        dl->AddText(tp, IM_COL32(255, 255, 255, 140),
                    m_camera.mode2D ? "2D  |  RMB drag: pan   Wheel: zoom   W/E/R: move/rotate/scale"
                                    : "3D  |  RMB + WASD/QE: fly   MMB: pan   Wheel: zoom   F: focus   W/E/R: tools");
    }
    ImGui::End();
}

void Editor::DrawEditorOverlays() {
    if (m_showColliders) m_scene->DrawColliders();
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
    ImGui::Begin("Hierarchy");
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##filter", "Search...", m_filter, sizeof(m_filter));
    ImGui::Separator();
    ImGui::BeginChild("##list");
    Entity toDelete, toDuplicate;
    std::string filter = m_filter;
    std::transform(filter.begin(), filter.end(), filter.begin(), ::tolower);
    m_scene->Each([&](Entity e) {
        auto& tag = e.Get<TagComponent>();
        std::string lower = tag.name;
        std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
        if (!filter.empty() && lower.find(filter) == std::string::npos) return;
        const char* icon = e.Has<CameraComponent>() ? "[C] " : e.Has<PointLightComponent>() ? "[L] " :
                           e.Has<SpriteRendererComponent>() ? "[2D] " : e.Has<MeshRendererComponent>() ? "[M] " : "[ ] ";
        ImGui::PushID((int)(e.ID() & 0x7fffffff));
        if (!tag.active) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        if (ImGui::Selectable((std::string(icon) + tag.name).c_str(), e.ID() == m_selectedId)) Select(e);
        if (!tag.active) ImGui::PopStyleColor();
        if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) { Select(e); FocusSelected(); }
        if (ImGui::BeginPopupContextItem()) {
            Select(e);
            if (ImGui::MenuItem("Duplicate", "Ctrl+D")) toDuplicate = e;
            if (ImGui::MenuItem("Delete", "Del")) toDelete = e;
            ImGui::EndPopup();
        }
        ImGui::PopID();
    });
    if (ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::IsAnyItemHovered()) Select({});
    if (ImGui::BeginPopupContextWindow("##create", ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems)) {
        ImGui::TextDisabled("Create");
        DrawCreateItems();
        ImGui::EndPopup();
    }
    ImGui::EndChild();
    ImGui::End();
    if (toDuplicate) DuplicateSelected();
    if (toDelete) DeleteSelected();
}

// -------------------------------------------------------------- inspector ---
template <typename T, typename Fn>
static void ComponentSection(Entity e, const char* name, Fn&& body, bool removable = true) {
    T* c = e.TryGet<T>();
    if (!c) return;
    ImGui::PushID(name);
    ImGui::Spacing();
    bool open = ImGui::CollapsingHeader(name, ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_AllowOverlap);
    bool remove = false;
    if (removable) {
        ImGui::SameLine(ImGui::GetContentRegionAvail().x - 14.0f);
        if (ImGui::SmallButton("x")) remove = true;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Remove component");
    }
    if (open) {
        ImGui::Indent(4.0f);
        body(*c);
        ImGui::Unindent(4.0f);
    }
    ImGui::PopID();
    if (remove) e.Remove<T>();
}

void Editor::DrawInspector() {
    ImGui::Begin("Inspector");
    Entity e = Selected();
    if (!e) {
        ImGui::TextDisabled("Select an entity in the Hierarchy or click it in the Viewport.");
        ImGui::End();
        return;
    }
    ImGui::PushItemWidth(-115.0f);   // leave room for labels
    auto& tag = e.Get<TagComponent>();
    char buf[128];
    std::snprintf(buf, sizeof(buf), "%s", tag.name.c_str());
    ImGui::Checkbox("##active", &tag.active);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Active");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1);
    if (ImGui::InputText("##name", buf, sizeof(buf))) tag.name = buf;
    std::snprintf(buf, sizeof(buf), "%s", tag.tag.c_str());
    ImGui::SetNextItemWidth(-1);
    if (ImGui::InputTextWithHint("##tag", "Tag (e.g. Player, Coin, Enemy)", buf, sizeof(buf))) tag.tag = buf;

    ComponentSection<TransformComponent>(e, "Transform", [](TransformComponent& t) {
        Vec3Control("Position", t.position);
        Vec3Control("Rotation", t.rotation, 0.0f, 0.5f);
        Vec3Control("Scale", t.scale, 1.0f);
    }, false);

    static std::vector<std::string> textures, sounds, meshes;
    static float refresh = 0.0f;
    if ((refresh -= ImGui::GetIO().DeltaTime) <= 0.0f) {
        textures = ListAssets("textures", {".png", ".jpg", ".jpeg", ".tga", ".bmp"});
        sounds = ListAssets("sounds", {".wav", ".mp3", ".ogg", ".flac"});
        meshes = Assets::MeshNames();
        for (auto& m : ListAssets("models", {".obj", ".gltf", ".glb", ".fbx"})) if (std::find(meshes.begin(), meshes.end(), m) == meshes.end()) meshes.push_back(m);
        refresh = 2.0f;
    }

    ComponentSection<MeshRendererComponent>(e, "Mesh Renderer", [&](MeshRendererComponent& c) {
        if (ImGui::BeginCombo("Mesh", c.mesh.c_str(), ImGuiComboFlags_HeightLarge)) {
            for (auto& m : meshes) if (ImGui::Selectable(m.c_str(), m == c.mesh)) c.mesh = m;
            ImGui::EndCombo();
        }
        if (ImGui::BeginDragDropTarget()) {
            if (auto* p = ImGui::AcceptDragDropPayload("EMBER_ASSET")) c.mesh = (const char*)p->Data;
            ImGui::EndDragDropTarget();
        }
        Model* model = Assets::GetModel(c.mesh);
        bool hasOwn = model && model->materials.size() > 0 && c.mesh != "Cube" && c.mesh != "Sphere" && c.mesh != "Plane" &&
                      c.mesh != "Quad" && c.mesh != "Cylinder" && c.mesh != "Arch" && c.mesh != "Stairs";
        if (hasOwn) ImGui::Checkbox("Use Model Materials", &c.useModelMaterials);
        ImGui::ColorEdit4("Color", glm::value_ptr(c.color));
        if (!hasOwn || !c.useModelMaterials) {
            AssetCombo("Albedo", c.texture, textures);
            AssetCombo("Normal Map", c.normalMap, textures);
            AssetCombo("ORM Map", c.ormMap, textures);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("R = ambient occlusion, G = roughness, B = metallic");
            ImGui::DragFloat2("Tiling", glm::value_ptr(c.tiling), 0.05f, 0.01f, 1000.0f);
            ImGui::SliderFloat("Metallic", &c.metallic, 0.0f, 1.0f);
            ImGui::SliderFloat("Roughness", &c.roughness, 0.02f, 1.0f);
            ImGui::SliderFloat("Normal Strength", &c.normalStrength, 0.0f, 2.0f);
            ImGui::Checkbox("World-space (triplanar)", &c.triplanar);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Textures follow the world: scaled blocks never look stretched.");
            if (c.triplanar) ImGui::DragFloat("Texture Scale", &c.triplanarScale, 0.005f, 0.01f, 10.0f);
            ImGui::SliderFloat("Moss", &c.moss, 0.0f, 1.0f);
            ImGui::SliderFloat("Alpha Cutoff", &c.alphaCutoff, 0.0f, 1.0f);
            ImGui::SliderFloat("Wind Sway", &c.wind, 0.0f, 1.0f);
            ImGui::SliderFloat("Translucency", &c.translucency, 0.0f, 1.0f);
            ImGui::Checkbox("Double Sided", &c.doubleSided);
        }
        ImGui::ColorEdit3("Emissive", glm::value_ptr(c.emissive), ImGuiColorEditFlags_HDR | ImGuiColorEditFlags_Float);
        ImGui::Checkbox("Unlit", &c.unlit);
        ImGui::SameLine();
        ImGui::Checkbox("Cast Shadows", &c.castShadows);
        if (model && !model->clips.empty() && !e.Has<AnimatorComponent>()) {
            ImGui::TextColored(ImVec4(1, 0.7f, 0.3f, 1), "This model has %zu animations.", model->clips.size());
            if (ImGui::Button("Add Animator")) e.Add<AnimatorComponent>();
        }
    });
    ComponentSection<AnimatorComponent>(e, "Animator", [&](AnimatorComponent& c) {
        Model* model = e.Has<MeshRendererComponent>() ? Assets::GetModel(e.Get<MeshRendererComponent>().mesh) : nullptr;
        if (!model || model->clips.empty()) { ImGui::TextDisabled("The mesh has no animations."); return; }
        if (ImGui::BeginCombo("Clip", c.clip.empty() ? model->clips[0].name.c_str() : c.clip.c_str())) {
            for (auto& clip : model->clips) if (ImGui::Selectable(clip.name.c_str(), clip.name == c.clip)) c.clip = clip.name;
            ImGui::EndCombo();
        }
        ImGui::SliderFloat("Speed", &c.speed, 0.0f, 3.0f);
        ImGui::SliderFloat("Blend Time", &c.blendTime, 0.0f, 1.0f);
        ImGui::Checkbox("Loop", &c.loop); ImGui::SameLine();
        ImGui::Checkbox("Playing", &c.playing); ImGui::SameLine();
        ImGui::Checkbox("In Place", &c.inPlace);
        ImGui::TextDisabled("Open Window > Animation to preview and scrub.");
    });
    ComponentSection<TerrainComponent>(e, "Terrain (procedural, infinite)", [&](TerrainComponent& c) {
        int seed = (int)c.seed;
        if (ImGui::DragInt("Seed", &seed, 1.0f, 0, 1000000)) c.seed = (uint32_t)seed;
        ImGui::SameLine();
        if (ImGui::SmallButton("Random")) c.seed = (uint32_t)(rand() % 100000);
        ImGui::DragFloat("Height", &c.heightScale, 0.1f, 0.0f, 300.0f);
        ImGui::DragFloat("Frequency", &c.frequency, 0.0001f, 0.0005f, 0.05f, "%.4f");
        ImGui::SliderInt("Detail (octaves)", &c.octaves, 1, 8);
        ImGui::SliderInt("View Distance (chunks)", &c.viewChunks, 1, 16);
        ImGui::SeparatorText("Flat area (buildings)");
        ImGui::DragFloat2("Flat Center", glm::value_ptr(c.flatCenter), 0.1f);
        ImGui::DragFloat("Flat Radius", &c.flatRadius, 0.1f, 0.0f, 500.0f);
        ImGui::DragFloat("Flat Height", &c.flatHeight, 0.05f);
        ImGui::SeparatorText("Pond");
        ImGui::DragFloat2("Pond Center", glm::value_ptr(c.pondCenter), 0.1f);
        ImGui::DragFloat("Pond Radius", &c.pondRadius, 0.1f, 0.0f, 200.0f);
        ImGui::DragFloat("Pond Depth", &c.pondDepth, 0.05f, 0.0f, 30.0f);
        ImGui::SeparatorText("Vegetation");
        ImGui::SliderFloat("Grass", &c.grassDensity, 0.0f, 1.0f);
        ImGui::SliderFloat("Trees", &c.treeDensity, 0.0f, 1.0f);
        ImGui::SliderFloat("Rocks", &c.rockDensity, 0.0f, 1.0f);
        ImGui::SliderFloat("Ferns", &c.fernDensity, 0.0f, 1.0f);
        ImGui::SliderFloat("Bushes", &c.bushDensity, 0.0f, 1.0f);
        ImGui::ColorEdit3("Grass Base", glm::value_ptr(c.grassColorBase));
        ImGui::ColorEdit3("Grass Tip", glm::value_ptr(c.grassColorTip));
        ImGui::SliderFloat("Grass Height", &c.grassHeight, 0.1f, 2.0f);
        ImGui::ColorEdit3("Tint", glm::value_ptr(c.tint));
        if (auto* t = m_scene->Terrain()) ImGui::TextDisabled("%d chunks loaded, %zu plants/rocks", t->ChunksLoaded(), t->FoliageInstances());
    });
    ComponentSection<ParticleEmitterComponent>(e, "Particles", [&](ParticleEmitterComponent& c) {
        if (ImGui::BeginCombo("Preset", c.preset.c_str())) {
            for (auto& p : ParticlePresets()) if (ImGui::Selectable(p.c_str(), p == c.preset)) ApplyParticlePreset(c, p);
            ImGui::EndCombo();
        }
        AssetCombo("Texture", c.texture, textures);
        ImGui::Checkbox("Emitting", &c.emitting); ImGui::SameLine();
        ImGui::Checkbox("Loop", &c.loop); ImGui::SameLine();
        ImGui::Checkbox("Glow (additive)", &c.additive);
        ImGui::DragFloat("Rate / s", &c.rate, 0.5f, 0.0f, 5000.0f);
        ImGui::DragInt("Burst", &c.burst, 1.0f, 0, 2000);
        ImGui::DragFloat("Lifetime", &c.lifetime, 0.05f, 0.05f, 60.0f);
        ImGui::DragFloat("Speed", &c.speed, 0.05f, 0.0f, 100.0f);
        ImGui::DragFloat3("Direction", glm::value_ptr(c.direction), 0.01f, -1.0f, 1.0f);
        ImGui::SliderFloat("Spread", &c.spread, 0.0f, 180.0f);
        ImGui::DragFloat3("Spawn Area", glm::value_ptr(c.spawnBox), 0.05f, 0.0f, 100.0f);
        ImGui::DragFloat("Gravity", &c.gravity, 0.01f, -2.0f, 2.0f);
        ImGui::DragFloat("Drag", &c.drag, 0.01f, 0.0f, 10.0f);
        ImGui::DragFloat("Start Size", &c.startSize, 0.01f, 0.0f, 50.0f);
        ImGui::DragFloat("End Size", &c.endSize, 0.01f, 0.0f, 50.0f);
        ImGui::ColorEdit4("Start Color", glm::value_ptr(c.startColor));
        ImGui::ColorEdit4("End Color", glm::value_ptr(c.endColor));
        ImGui::DragFloat("Spin", &c.spin, 1.0f, 0.0f, 720.0f);
        ImGui::Checkbox("Lit by sun", &c.lit);
        ImGui::DragInt("Max Particles", &c.maxParticles, 5.0f, 1, 20000);
    });
    ComponentSection<DestructibleComponent>(e, "Destructible", [&](DestructibleComponent& c) {
        ImGui::SliderInt("Pieces per axis", &c.pieces, 1, 6);
        ImGui::DragFloat("Break Force", &c.force, 0.1f, 0.0f, 50.0f);
        ImGui::DragFloat("Debris Lifetime", &c.debrisLifetime, 0.5f, 1.0f, 120.0f);
        ImGui::Checkbox("Dust", &c.dust); ImGui::SameLine();
        ImGui::Checkbox("Break on Impact", &c.breakOnImpact);
        if (c.breakOnImpact) ImGui::DragFloat("Impact Speed", &c.impactSpeed, 0.1f, 0.5f, 100.0f);
        AssetCombo("Sound", c.sound, sounds);
        ImGui::TextDisabled("Players break it with E; scripts call World().Break(entity, point).");
        if (m_state == State::Play && ImGui::Button("Break now")) m_scene->Break(e, e.Transform().position + glm::vec3(0, 0.5f, 1), c.force);
    });
    ComponentSection<CinematicComponent>(e, "Cinematic", [&](CinematicComponent& c) {
        ImGui::Text("%zu camera keys, %.1f s", c.keys.size(), c.duration);
        ImGui::Checkbox("Play On Start", &c.playOnStart);
        if (ImGui::Button("Edit in Cinematics panel")) { m_cinematicId = e.ID(); ImGui::SetWindowFocus("Cinematics"); }
    });
    ComponentSection<WaterComponent>(e, "Water", [](WaterComponent& c) {
        ImGui::ColorEdit3("Shallow", glm::value_ptr(c.shallowColor));
        ImGui::ColorEdit3("Deep", glm::value_ptr(c.deepColor));
        ImGui::DragFloat("Clarity (m)", &c.clarity, 0.05f, 0.05f, 50.0f);
        ImGui::SliderFloat("Waves", &c.waveStrength, 0.0f, 3.0f);
    });
    ComponentSection<DecalComponent>(e, "Decal", [&](DecalComponent& c) {
        AssetCombo("Texture", c.texture, textures);
        ImGui::ColorEdit4("Color", glm::value_ptr(c.color));
        ImGui::SliderFloat("Roughness", &c.roughness, 0.0f, 1.0f);
        ImGui::SliderFloat("Wetness (puddle)", &c.wetness, 0.0f, 1.0f);
        ImGui::TextDisabled("Projects down the box's local Y axis.");
    });
    ComponentSection<SpriteRendererComponent>(e, "Sprite Renderer", [&](SpriteRendererComponent& c) {
        ImGui::ColorEdit4("Color", glm::value_ptr(c.color));
        AssetCombo("Texture", c.texture, textures);
        ImGui::DragInt("Order", &c.order, 0.1f);
        ImGui::Checkbox("Flip X", &c.flipX);
        ImGui::SameLine();
        ImGui::Checkbox("Pixel Art", &c.pixelArt);
        ImGui::DragFloat4("UV Rect", glm::value_ptr(c.uvRect), 0.01f);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("u0, v0, u1, v1 - use >1 to tile, or a sub-rect for sprite sheets");
    });
    ComponentSection<CameraComponent>(e, "Camera", [](CameraComponent& c) {
        ImGui::Checkbox("Primary", &c.primary);
        ImGui::SameLine();
        ImGui::Checkbox("Orthographic (2D)", &c.orthographic);
        if (c.orthographic) ImGui::DragFloat("Size", &c.orthoSize, 0.1f, 0.1f, 1000.0f);
        else ImGui::SliderFloat("Field of View", &c.fov, 10.0f, 120.0f);
        ImGui::SliderFloat("Depth of Field", &c.aperture, 0.0f, 3.0f);
        if (c.aperture > 0.0f) ImGui::DragFloat("Focus Distance (0 = auto)", &c.focusDistance, 0.1f, 0.0f, 500.0f);
        ImGui::DragFloat("Near", &c.nearClip, 0.01f, 0.001f, 10.0f);
        ImGui::DragFloat("Far", &c.farClip, 1.0f, 1.0f, 10000.0f);
    });
    ComponentSection<PointLightComponent>(e, "Point Light", [](PointLightComponent& c) {
        ImGui::ColorEdit3("Color", glm::value_ptr(c.color));
        ImGui::DragFloat("Intensity", &c.intensity, 0.05f, 0.0f, 50.0f);
        ImGui::DragFloat("Range", &c.range, 0.1f, 0.1f, 200.0f);
    });
    ComponentSection<RigidBodyComponent>(e, "Rigid Body", [](RigidBodyComponent& c) {
        int type = (int)c.type;
        if (ImGui::Combo("Type", &type, "Static\0Dynamic\0Kinematic\0")) c.type = (BodyType)type;
        ImGui::DragFloat("Mass", &c.mass, 0.05f, 0.01f, 1000.0f);
        ImGui::DragFloat("Gravity Scale", &c.gravityScale, 0.05f);
        ImGui::SliderFloat("Bounciness", &c.restitution, 0.0f, 1.0f);
        ImGui::SliderFloat("Friction", &c.friction, 0.0f, 1.0f);
        ImGui::DragFloat("Drag", &c.linearDrag, 0.01f, 0.0f, 50.0f);
        ImGui::Checkbox("Lock Z (2D)", &c.lockZ);
        ImGui::DragFloat("Step Height", &c.stepHeight, 0.01f, 0.0f, 1.0f);
        ImGui::DragFloat("Buoyancy", &c.buoyancy, 0.01f, 0.0f, 3.0f);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("In water: above 1 floats, below 1 sinks, 0 ignores water");
        bool tumble = !c.freezeRotation;
        if (ImGui::Checkbox("Tumble (rotate on impacts)", &tumble)) c.freezeRotation = !tumble;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Characters climb ledges/stairs up to this height automatically.");
    });
    ComponentSection<BoxColliderComponent>(e, "Box Collider", [](BoxColliderComponent& c) {
        ImGui::DragFloat3("Half Size", glm::value_ptr(c.halfExtents), 0.01f, 0.0f, 1000.0f);
        ImGui::DragFloat3("Offset", glm::value_ptr(c.offset), 0.01f);
        ImGui::Checkbox("Is Trigger", &c.isTrigger);
    });
    ComponentSection<SphereColliderComponent>(e, "Sphere Collider", [](SphereColliderComponent& c) {
        ImGui::DragFloat("Radius", &c.radius, 0.01f, 0.0f, 1000.0f);
        ImGui::DragFloat3("Offset", glm::value_ptr(c.offset), 0.01f);
        ImGui::Checkbox("Is Trigger", &c.isTrigger);
    });
    ComponentSection<ScriptComponent>(e, "Script", [](ScriptComponent& c) {
        if (ImGui::BeginCombo("Class", c.className.empty() ? "(none)" : c.className.c_str())) {
            for (auto& [name, f] : ScriptRegistry::All())
                if (ImGui::Selectable(name.c_str(), name == c.className)) c.className = name;
            ImGui::EndCombo();
        }
        ImGui::TextDisabled("Scripts are C++ classes in game/ (EMBER_SCRIPT).");
    });
    ComponentSection<AudioSourceComponent>(e, "Audio Source", [&](AudioSourceComponent& c) {
        AssetCombo("Clip", c.clip, sounds);
        ImGui::SliderFloat("Volume", &c.volume, 0.0f, 1.0f);
        ImGui::Checkbox("Loop", &c.loop);
        ImGui::SameLine();
        ImGui::Checkbox("Play On Start", &c.playOnStart);
        if (ImGui::Button("Preview")) Audio::Play(c.clip, c.volume);
    });

    ImGui::Spacing();
    ImGui::Separator();
    float bw = 200.0f;
    ImGui::SetCursorPosX((ImGui::GetContentRegionAvail().x - bw) * 0.5f);
    if (ImGui::Button("Add Component", {bw, 0})) ImGui::OpenPopup("AddComponent");
    if (ImGui::BeginPopup("AddComponent")) {
        auto item = [&](const char* label, bool has, auto add) { if (!has && ImGui::MenuItem(label)) add(); };
        item("Mesh Renderer", e.Has<MeshRendererComponent>(), [&] { e.Add<MeshRendererComponent>(); });
        item("Sprite Renderer", e.Has<SpriteRendererComponent>(), [&] { e.Add<SpriteRendererComponent>(); });
        item("Camera", e.Has<CameraComponent>(), [&] { e.Add<CameraComponent>(); });
        item("Point Light", e.Has<PointLightComponent>(), [&] { e.Add<PointLightComponent>(); });
        item("Rigid Body", e.Has<RigidBodyComponent>(), [&] {
            auto& rb = e.Add<RigidBodyComponent>();
            rb.lockZ = m_camera.mode2D;
        });
        item("Box Collider", e.Has<BoxColliderComponent>(), [&] { e.Add<BoxColliderComponent>(); });
        item("Sphere Collider", e.Has<SphereColliderComponent>(), [&] { e.Add<SphereColliderComponent>(); });
        item("Script", e.Has<ScriptComponent>(), [&] { e.Add<ScriptComponent>(); });
        item("Audio Source", e.Has<AudioSourceComponent>(), [&] { e.Add<AudioSourceComponent>(); });
        item("Animator", e.Has<AnimatorComponent>(), [&] { e.Add<AnimatorComponent>(); });
        item("Terrain", e.Has<TerrainComponent>(), [&] { e.Add<TerrainComponent>(); });
        item("Water", e.Has<WaterComponent>(), [&] { e.Add<WaterComponent>(); });
        item("Decal", e.Has<DecalComponent>(), [&] { e.Add<DecalComponent>(); });
        item("Particles", e.Has<ParticleEmitterComponent>(), [&] { e.Add<ParticleEmitterComponent>(); });
        item("Destructible", e.Has<DestructibleComponent>(), [&] { e.Add<DestructibleComponent>(); });
        item("Cinematic", e.Has<CinematicComponent>(), [&] { e.Add<CinematicComponent>(); m_cinematicId = e.ID(); });
        ImGui::EndPopup();
    }
    ImGui::PopItemWidth();
    ImGui::End();
}

void Editor::DrawEnvironment() {
    ImGui::Begin("World");
    ImGui::PushItemWidth(-120.0f);
    auto& env = m_scene->environment;
    char buf[128];
    std::snprintf(buf, sizeof(buf), "%s", m_scene->name.c_str());
    if (ImGui::InputText("Scene Name", buf, sizeof(buf))) m_scene->name = buf;
    ImGui::DragFloat3("Gravity", glm::value_ptr(m_scene->gravity), 0.1f);
    ImGui::SeparatorText("Sky");
    ImGui::Checkbox("Draw Sky", &env.drawSky);
    ImGui::ColorEdit3("Sky Top", glm::value_ptr(env.skyTop));
    ImGui::ColorEdit3("Horizon", glm::value_ptr(env.skyHorizon));
    ImGui::ColorEdit3("Background", glm::value_ptr(env.clearColor));
    ImGui::SeparatorText("Sun");
    ImGui::DragFloat3("Direction", glm::value_ptr(env.sunDirection), 0.01f, -1.0f, 1.0f);
    ImGui::ColorEdit3("Sun Color", glm::value_ptr(env.sunColor));
    ImGui::SliderFloat("Intensity", &env.sunIntensity, 0.0f, 3.0f);
    ImGui::ColorEdit3("Ambient", glm::value_ptr(env.ambient));
    ImGui::Checkbox("Shadows", &env.shadows);
    ImGui::DragFloat("Shadow Distance", &env.shadowDistance, 0.5f, 5.0f, 200.0f);
    ImGui::SliderFloat("Ambient Intensity", &env.ambientIntensity, 0.0f, 3.0f);
    ImGui::Checkbox("Clouds", &env.clouds);
    ImGui::SliderFloat("Wind", &env.windStrength, 0.0f, 3.0f);
    ImGui::SeparatorText("Fog");
    ImGui::SliderFloat("Density", &env.fogDensity, 0.0f, 0.1f, "%.3f");
    ImGui::SliderFloat("Height Falloff", &env.fogHeightFalloff, 0.0f, 1.0f);
    ImGui::ColorEdit3("Fog Color", glm::value_ptr(env.fogColor));
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Black = use the horizon colour");
    ImGui::SeparatorText("Camera look");
    ImGui::Combo("Tonemapper", &env.tonemap, "None (2D / flat colours)\0ACES Filmic\0Soft\0");
    ImGui::SliderFloat("Exposure", &env.exposure, 0.1f, 4.0f);
    ImGui::SliderFloat("Bloom", &env.bloom, 0.0f, 0.3f);
    ImGui::SliderFloat("Light Shafts", &env.godRays, 0.0f, 2.0f);
    ImGui::SliderFloat("Contrast", &env.contrast, 0.5f, 1.5f);
    ImGui::SliderFloat("Saturation", &env.saturation, 0.0f, 2.0f);
    ImGui::SliderFloat("Temperature", &env.temperature, -1.0f, 1.0f);
    ImGui::SliderFloat("Vignette", &env.vignette, 0.0f, 1.0f);
    ImGui::PopItemWidth();
    ImGui::End();
}

// ------------------------------------------------------- content browser ---
void Editor::DrawContentBrowser() {
    ImGui::Begin("Content");
    static float refresh = 0.0f;
    static std::vector<std::string> files;
    if ((refresh -= ImGui::GetIO().DeltaTime) <= 0.0f) {
        files = ListAssets("", {".scene.json", ".png", ".jpg", ".wav", ".mp3", ".ogg", ".obj", ".glb", ".gltf", ".fbx"});
        refresh = 2.0f;
    }
    ImGui::TextDisabled("%s", fs::absolute(AssetRoot()).string().c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("  (double-click: open scene / add model to the level. Drag models into the viewport, textures onto Inspector fields)");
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
                else ImGui::Button("IMG", size);
            } else {
                ImGui::PushStyleColor(ImGuiCol_Button, isScene ? ImVec4(0.45f, 0.25f, 0.1f, 1) : ImVec4(0.18f, 0.25f, 0.35f, 1));
                bool mdl = f.find(".obj") != std::string::npos || f.find(".gl") != std::string::npos || f.find(".fbx") != std::string::npos;
                ImGui::Button(isScene ? "SCENE" : mdl ? "MODEL" : "AUDIO", {size.x + 8, size.y + 6});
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
    ImGui::Begin("Console");
    if (ImGui::SmallButton("Clear")) Log::Clear();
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
    ImGui::Begin("Stats");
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
    ImGui::Text("RAM %.0f MB of 1024 MB budget", mem);
    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, mem < 700 ? ImVec4(0.3f, 0.75f, 0.4f, 1) : ImVec4(0.9f, 0.4f, 0.2f, 1));
    ImGui::ProgressBar((float)(mem / 1024.0), {-1, 0}, "");
    ImGui::PopStyleColor();
    ImGui::Text("Audio        %s", Audio::Available() ? "on" : "no device");
    ImGui::End();
}

void Editor::DrawPopups() {
    if (m_openScenePopup) { ImGui::OpenPopup("Open Scene"); m_openScenePopup = false; }
    if (m_saveAsPopup) { ImGui::OpenPopup("Save Scene As"); m_saveAsPopup = false; }
    if (m_helpPopup) { ImGui::OpenPopup("Controls"); m_helpPopup = false; }
    ImVec2 center = ImGui::GetMainViewport()->GetCenter();

    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, {0.5f, 0.5f});
    if (ImGui::BeginPopupModal("Open Scene", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        for (auto& s : ListAssets("scenes", {".scene.json"}))
            if (ImGui::Selectable(s.c_str(), false, 0, {360, 0})) { OpenScene(s); ImGui::CloseCurrentPopup(); }
        ImGui::Separator();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, {0.5f, 0.5f});
    if (ImGui::BeginPopupModal("Save Scene As", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("Path inside the assets folder:");
        ImGui::SetNextItemWidth(360);
        ImGui::InputText("##path", m_pathBuf, sizeof(m_pathBuf));
        if (ImGui::Button("Save", {120, 0})) { SaveSceneAs(m_pathBuf); ImGui::CloseCurrentPopup(); }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", {120, 0})) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, {0.5f, 0.5f});
    if (ImGui::BeginPopupModal("Controls", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::SeparatorText("Viewport (3D)");
        ImGui::BulletText("Right mouse + WASD / Q E: fly   (Shift = faster, wheel while flying = speed)");
        ImGui::BulletText("Middle mouse: pan    Wheel: move forward/back");
        ImGui::BulletText("Left click: select    F: focus selection");
        ImGui::SeparatorText("Viewport (2D)");
        ImGui::BulletText("Right/middle mouse drag: pan    Wheel: zoom");
        ImGui::SeparatorText("Tools");
        ImGui::BulletText("W / E / R: move / rotate / scale    Hold Ctrl: snap");
        ImGui::BulletText("Ctrl+D duplicate   Del delete   Ctrl+Z / Ctrl+Y undo / redo");
        ImGui::BulletText("Ctrl+S save   Ctrl+O open   Ctrl+P play / stop");
        if (ImGui::Button("Close", {120, 0})) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

void Editor::DrawGraphics() {
    ImGui::Begin("Graphics");
    auto& gs = Renderer::Settings();
    const char* presets[] = {"Low (1 GB / iGPU)", "Medium", "High", "Ultra", "Custom"};
    int p = gs.preset;
    if (ImGui::Combo("Preset", &p, presets, 5) && p < 4) { bool v = gs.vsync; gs = GraphicsSettings::Preset(p); gs.vsync = v; Renderer::ApplySettings(); }
    bool changed = false;
    ImGui::SeparatorText("Resolution");
    changed |= ImGui::SliderFloat("Render Scale", &gs.renderScale, 0.25f, 2.0f, "%.2fx");
    changed |= ImGui::Combo("Upscaler", &gs.upscaler, "Bilinear\0Sharpened (FSR-style)\0Nearest (pixel art)\0");
    if (gs.upscaler == 1) changed |= ImGui::SliderFloat("Sharpness", &gs.sharpness, 0.0f, 1.0f);
    changed |= ImGui::Checkbox("FXAA anti-aliasing", &gs.fxaa);
    ImGui::SeparatorText("Lighting");
    changed |= ImGui::Checkbox("Shadows", &gs.shadows);
    int res = gs.shadowResolution == 512 ? 0 : gs.shadowResolution == 1024 ? 1 : gs.shadowResolution == 2048 ? 2 : 3;
    if (ImGui::Combo("Shadow Quality", &res, "512\0001024\0002048\0004096\0")) { gs.shadowResolution = 512 << res; changed = true; }
    changed |= ImGui::SliderInt("Cascades", &gs.shadowCascades, 1, 4);
    changed |= ImGui::Checkbox("Soft Shadows", &gs.softShadows);
    changed |= ImGui::Checkbox("Bloom", &gs.bloom);
    changed |= ImGui::Checkbox("Light Shafts", &gs.godRays);
    changed |= ImGui::Checkbox("Water Reflections (SSR)", &gs.ssr);
    ImGui::SeparatorText("World detail");
    changed |= ImGui::SliderFloat("Grass Density", &gs.grassDensity, 0.0f, 3.0f);
    changed |= ImGui::SliderFloat("Grass Distance", &gs.grassDistance, 10.0f, 150.0f);
    changed |= ImGui::SliderFloat("Draw Distance", &gs.drawDistance, 50.0f, 1500.0f);
    changed |= ImGui::SliderFloat("Detail (LOD bias)", &gs.lodBias, 0.3f, 3.0f);
    ImGui::SeparatorText("Display");
    if (ImGui::Checkbox("VSync", &gs.vsync)) m_window.SetVSync(gs.vsync);
    if (changed) { gs.preset = 4; Renderer::ApplySettings(); }
    ImGui::End();
}

void Editor::DrawAnimation() {
    ImGui::Begin("Animation");
    Entity e = Selected();
    MeshRendererComponent* mr = e ? e.TryGet<MeshRendererComponent>() : nullptr;
    Model* model = mr ? Assets::GetModel(mr->mesh) : nullptr;
    if (!model || model->clips.empty()) {
        ImGui::TextDisabled("Select a character or animated model (glTF / GLB / FBX from Blender or Mixamo).");
        ImGui::End();
        return;
    }
    auto& an = e.GetOrAdd<AnimatorComponent>();
    ImGui::Checkbox("Preview in editor", &m_previewAnimation);
    ImGui::SameLine();
    ImGui::TextDisabled("%s  |  %zu bones  |  %zu clips", fs::path(model->path).filename().string().c_str(), model->nodes.size(), model->clips.size());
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
    if (ImGui::Button(an.playing ? "Pause" : "Play", {80, 0})) an.playing = !an.playing;
    ImGui::SameLine();
    if (ImGui::Button("Restart", {80, 0})) an.time = 0.0f;
    ImGui::SameLine();
    ImGui::SetNextItemWidth(160);
    ImGui::SliderFloat("Speed", &an.speed, 0.0f, 3.0f);
    float t = info.time;
    ImGui::SetNextItemWidth(-1);
    if (ImGui::SliderFloat("##time", &t, 0.0f, std::max(info.duration, 0.01f), "%.2f s")) { an.time = t; an.playing = false; }
    ImGui::Checkbox("Loop", &an.loop); ImGui::SameLine();
    ImGui::Checkbox("In place (no root motion)", &an.inPlace);
    ImGui::SliderFloat("Blend Time", &an.blendTime, 0.0f, 1.0f);
    ImGui::Columns(1);
    ImGui::End();
}

void Editor::DrawCinematics() {
    ImGui::Begin("Cinematics");
    // pick / create a sequence
    std::vector<Entity> seqs;
    m_scene->Each([&](Entity e) { if (e.Has<CinematicComponent>()) seqs.push_back(e); });
    Entity cur = m_cinematicId ? m_scene->FindByID(m_cinematicId) : Entity();
    if (!cur || !cur.Has<CinematicComponent>()) { cur = seqs.empty() ? Entity() : seqs[0]; m_cinematicId = cur ? cur.ID() : 0; }
    ImGui::SetNextItemWidth(220);
    if (ImGui::BeginCombo("Sequence", cur ? cur.Name().c_str() : "(none)")) {
        for (auto& e : seqs) if (ImGui::Selectable(e.Name().c_str(), e == cur)) { m_cinematicId = e.ID(); m_selectedKey = -1; }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (ImGui::Button("New Sequence")) { Entity e = CreatePrimitive("Cinematic"); e.Get<TagComponent>().name = "Cinematic"; cur = e; }
    if (!cur) { ImGui::TextDisabled("Create a sequence, fly the viewport camera to a shot and press 'Add Key'."); ImGui::End(); return; }
    auto& c = cur.Get<CinematicComponent>();
    ImGui::SameLine();
    ImGui::Checkbox("Preview through camera", &m_cinePreview);
    // timeline
    ImGui::SetNextItemWidth(-1);
    if (ImGui::SliderFloat("##cinetime", &m_cineTime, 0.0f, c.duration, "%.2f s")) m_cinePreview = true;
    ImVec2 tl = ImGui::GetItemRectMin(), tr = ImGui::GetItemRectMax();
    for (size_t i = 0; i < c.keys.size(); ++i) {   // key markers on the timeline
        float x = tl.x + (tr.x - tl.x) * (c.keys[i].time / std::max(c.duration, 0.01f));
        ImGui::GetWindowDrawList()->AddTriangleFilled({x - 5, tl.y - 1}, {x + 5, tl.y - 1}, {x, tl.y + 7},
                                                     (int)i == m_selectedKey ? IM_COL32(255, 200, 80, 255) : IM_COL32(255, 140, 40, 220));
    }
    if (ImGui::Button(m_cinePlaying ? "Pause" : "Play")) { m_cinePlaying = !m_cinePlaying; m_cinePreview = true; if (m_cineTime >= c.duration) m_cineTime = 0; }
    ImGui::SameLine();
    if (ImGui::Button("|<")) m_cineTime = 0;
    ImGui::SameLine();
    if (ImGui::Button("Add Key (viewport camera)")) {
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
    if (ImGui::Button("Update Key") && m_selectedKey >= 0) {
        auto& k = c.keys[m_selectedKey];
        k.position = m_camera.position; k.rotation = {m_camera.pitch, -m_camera.yaw, 0};
        Snapshot();
    }
    ImGui::SameLine();
    if (ImGui::Button("Delete Key") && m_selectedKey >= 0) { c.keys.erase(c.keys.begin() + m_selectedKey); m_selectedKey = -1; Snapshot(); }
    ImGui::EndDisabled();

    ImGui::Columns(3, "cine", true);
    ImGui::SetColumnWidth(0, 230);
    ImGui::BeginChild("##keys", {0, 0});
    for (size_t i = 0; i < c.keys.size(); ++i) {
        char label[64];
        std::snprintf(label, sizeof(label), "Key %zu   %.2f s", i + 1, c.keys[i].time);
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
        ImGui::DragFloat("Time", &k.time, 0.05f, 0.0f, c.duration);
        ImGui::SliderFloat("Field of View", &k.fov, 10.0f, 120.0f);
        ImGui::SliderFloat("Depth of Field", &k.aperture, 0.0f, 3.0f);
        ImGui::DragFloat("Focus (0 auto)", &k.focusDistance, 0.1f, 0.0f, 500.0f);
    } else {
        ImGui::TextDisabled("Select a key to edit its lens.");
    }
    ImGui::DragFloat("Duration", &c.duration, 0.1f, 0.5f, 600.0f);
    ImGui::Checkbox("Play On Start", &c.playOnStart); ImGui::SameLine();
    ImGui::Checkbox("Loop", &c.loop); ImGui::SameLine();
    ImGui::Checkbox("Letterbox", &c.letterbox);
    char sub[256];
    std::snprintf(sub, sizeof(sub), "%s", c.subtitle.c_str());
    if (ImGui::InputText("Subtitle", sub, sizeof(sub))) c.subtitle = sub;
    ImGui::PopItemWidth();
    ImGui::NextColumn();
    // recording
    ImGui::TextColored(kAccent, "Record video");
    const char* res[] = {"1280 x 720", "1920 x 1080", "2560 x 1440", "3840 x 2160"};
    static int resIdx = 1, fpsIdx = 0;
    ImGui::SetNextItemWidth(-1);
    ImGui::Combo("##res", &resIdx, res, 4);
    ImGui::SetNextItemWidth(-1);
    ImGui::Combo("##fps", &fpsIdx, "30 fps\00060 fps\0");
    if (!m_recorder) {
        if (ImGui::Button("Record Cinematic", {-1, 30})) {
            const int sizes[4][2] = {{1280, 720}, {1920, 1080}, {2560, 1440}, {3840, 2160}};
            m_recordW = sizes[resIdx][0]; m_recordH = sizes[resIdx][1];
            m_recordFps = fpsIdx ? 60 : 30;
            m_recordTotal = std::max(1, (int)(c.duration * m_recordFps));
            m_recordFrame = 0;
            auto stamp = std::to_string((long long)std::chrono::system_clock::now().time_since_epoch().count() / 1000000);
            m_recorder = std::make_unique<FrameRecorder>();
            m_recorder->Start((fs::current_path() / "recordings" / (cur.Name() + "_" + stamp)).string(), m_recordFps);
            m_recordFb = std::make_unique<Framebuffer>(m_recordW, m_recordH);
            m_cineTime = 0.0f;
            m_cinePreview = true;
        }
        ImGui::TextDisabled(FrameRecorder::FfmpegAvailable() ? "ffmpeg found: an MP4 will be created." : "Saves a JPG sequence (install ffmpeg for MP4).");
        if (!m_lastVideo.empty()) ImGui::TextWrapped("Last: %s", m_lastVideo.c_str());
    } else {
        ImGui::ProgressBar((float)m_recordFrame / m_recordTotal, {-1, 0});
        if (ImGui::Button("Cancel", {-1, 0})) m_recordTotal = m_recordFrame;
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
        return;
    }
    float dt = 1.0f / m_recordFps;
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
    if (SceneSerializer::Save(*m_scene, (fs::path(AssetRoot()) / m_scenePath).string())) { m_dirty = false; SetTitle(); }
}

void Editor::SaveSceneAs(const std::string& path) {
    m_scenePath = path;
    if (m_scenePath.find(".scene.json") == std::string::npos) m_scenePath += ".scene.json";
    SaveScene();
}

void Editor::Play() {
    if (m_state == State::Play) return;
    m_playSnapshot = SceneSerializer::ToString(*m_scene);
    m_state = State::Play;
    m_scene->paused = false;
    m_scene->Start();
    ImGui::SetWindowFocus("Viewport");
    EMBER_INFO("Play mode");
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
    EMBER_INFO("Back to editing (changes made while playing were discarded)");
    SetTitle();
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
    SetTitle();
}

} // namespace editor
