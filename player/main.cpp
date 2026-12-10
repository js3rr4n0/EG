// Ember Player - runs a scene as a standalone game, with HUD and an in-game graphics menu.
//   ember_player [scene.json] [--preset 0..3] [--fullscreen] [--width W --height H]
//   headless capture: --frames N --screenshot out.ppm [--camera x y z yaw pitch] [--dt seconds] [--record folder]
#include <ember/Ember.h>
#include <ember/GpuSelect.h>
#include <glad/gl.h>
#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <nlohmann/json.hpp>

#include <cfloat>
#include <chrono>
#include <cmath>
#include <ctime>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <thread>
#include <vector>

using namespace ember;
using json = nlohmann::json;

static void SaveScreenshot(const char* path, int w, int h) {
    std::vector<unsigned char> px(w * h * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    std::ofstream f(path, std::ios::binary);
    f << "P6\n" << w << " " << h << "\n255\n";
    for (int y = h - 1; y >= 0; --y) f.write((const char*)&px[y * w * 3], w * 3);
}

static std::string Stamp() {
    std::time_t t = std::time(nullptr);
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y%m%d_%H%M%S", std::localtime(&t));
    return buf;
}

static const char* kSettingsFile = "settings.json";

static void LoadSettings(GraphicsSettings& s, bool& fullscreen) {
    std::string text;
    if (!ReadTextFile(kSettingsFile, text)) return;
    json j = json::parse(text, nullptr, false);
    if (j.is_discarded()) return;
    s = GraphicsSettings::Preset(j.value("preset", 2));
    s.preset = j.value("preset", 2);
    s.renderScale = j.value("renderScale", s.renderScale);
    s.upscaler = j.value("upscaler", s.upscaler);
    s.sharpness = j.value("sharpness", s.sharpness);
    s.fxaa = j.value("fxaa", s.fxaa);
    s.taa = j.value("taa", s.taa);
    s.ssao = j.value("ssao", s.ssao);
    s.dof = j.value("dof", s.dof);
    s.bloom = j.value("bloom", s.bloom);
    s.godRays = j.value("godRays", s.godRays);
    s.ssr = j.value("ssr", s.ssr);
    s.shadows = j.value("shadows", s.shadows);
    s.shadowResolution = j.value("shadowResolution", s.shadowResolution);
    s.shadowCascades = j.value("shadowCascades", s.shadowCascades);
    s.softShadows = j.value("softShadows", s.softShadows);
    s.grassDensity = j.value("grassDensity", s.grassDensity);
    s.grassDistance = j.value("grassDistance", s.grassDistance);
    s.drawDistance = j.value("drawDistance", s.drawDistance);
    s.lodBias = j.value("lodBias", s.lodBias);
    s.vsync = j.value("vsync", s.vsync);
    s.fpsLimit = j.value("fpsLimit", s.fpsLimit);
    fullscreen = j.value("fullscreen", false);
}

static void SaveSettings(const GraphicsSettings& s, bool fullscreen) {
    json j = {{"preset", s.preset}, {"renderScale", s.renderScale}, {"upscaler", s.upscaler}, {"sharpness", s.sharpness},
              {"fxaa", s.fxaa}, {"taa", s.taa}, {"ssao", s.ssao}, {"dof", s.dof}, {"bloom", s.bloom}, {"godRays", s.godRays}, {"ssr", s.ssr}, {"shadows", s.shadows},
              {"shadowResolution", s.shadowResolution}, {"shadowCascades", s.shadowCascades}, {"softShadows", s.softShadows},
              {"grassDensity", s.grassDensity}, {"grassDistance", s.grassDistance}, {"drawDistance", s.drawDistance},
              {"lodBias", s.lodBias}, {"vsync", s.vsync}, {"fpsLimit", s.fpsLimit}, {"fullscreen", fullscreen}};
    WriteTextFile(kSettingsFile, j.dump(2));
}

// ---------------------------------------------------------------------- HUD ---
struct Hud {
    ImFont* text = nullptr;
    ImFont* title = nullptr;
    bool showFps = true;
};

static void DrawCompass(ImDrawList* dl, Hud& hud, float heading, ImVec2 center, float width) {
    const char* names[8] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    float pxPerDeg = width / 180.0f;
    dl->AddLine({center.x - width * 0.5f, center.y + 12}, {center.x + width * 0.5f, center.y + 12}, IM_COL32(255, 255, 255, 120), 1.5f);
    for (int b = 0; b < 360; b += 15) {
        float d = (float)b - heading;
        while (d > 180) d -= 360;
        while (d < -180) d += 360;
        if (std::abs(d) > 90) continue;
        float x = center.x + d * pxPerDeg;
        float fade = 1.0f - std::abs(d) / 90.0f;
        ImU32 col = IM_COL32(255, 255, 255, (int)(230 * fade));
        if (b % 45 == 0) {
            const char* n = names[b / 45];
            ImVec2 ts = hud.text->CalcTextSizeA(20.0f, FLT_MAX, 0.0f, n);
            dl->AddText(hud.text, 20.0f, {x - ts.x * 0.5f, center.y - 14}, col, n);
        } else {
            dl->AddLine({x, center.y + 6}, {x, center.y + 12}, col, 1.5f);
        }
    }
    dl->AddTriangleFilled({center.x - 6, center.y + 22}, {center.x + 6, center.y + 22}, {center.x, center.y + 14}, IM_COL32(255, 190, 90, 230));
}

static void DrawCinematicOverlay(Hud& hud, Scene& scene, int w, int h) {
    Entity e = scene.ActiveCinematic();
    if (!e) return;
    auto& c = e.Get<CinematicComponent>();
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    float t = c.time, fadeIn = std::min(1.0f, t / 0.8f), fadeOut = std::min(1.0f, std::max(0.0f, (c.duration - t) / 0.8f));
    if (c.letterbox) {
        float bar = h * 0.11f * std::min(fadeIn, fadeOut);
        dl->AddRectFilled({0, 0}, {(float)w, bar}, IM_COL32(0, 0, 0, 255));
        dl->AddRectFilled({0, h - bar}, {(float)w, (float)h}, IM_COL32(0, 0, 0, 255));
    }
    if (t < 0.6f) dl->AddRectFilled({0, 0}, {(float)w, (float)h}, IM_COL32(0, 0, 0, (int)(255 * (1.0f - t / 0.6f))));
    if (!c.subtitle.empty() && t > 1.0f) {
        int a = (int)(240 * std::min(1.0f, (t - 1.0f) / 0.8f) * fadeOut);
        ImVec2 ts = hud.title->CalcTextSizeA(34.0f, FLT_MAX, 0.0f, c.subtitle.c_str());
        dl->AddText(hud.title, 34.0f, {(w - ts.x) * 0.5f, h * 0.89f - ts.y - 10}, IM_COL32(240, 215, 160, a), c.subtitle.c_str());
    }
    if (c.skippable) {
        const char* skip = "Space  Skip";
        ImVec2 ts = hud.text->CalcTextSizeA(17.0f, FLT_MAX, 0.0f, skip);
        dl->AddText(hud.text, 17.0f, {w - ts.x - 30, h - 34.0f}, IM_COL32(255, 255, 255, 150), skip);
    }
}

static void DrawHud(Hud& hud, Scene& scene, int w, int h, float fps, float elapsed) {
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    if (scene.ActiveCinematic()) { DrawCinematicOverlay(hud, scene, w, h); return; }
    if (!scene.hudPrompt.empty()) {
        const char* txt = scene.hudPrompt.c_str();
        ImVec2 ts = hud.text->CalcTextSizeA(22.0f, FLT_MAX, 0.0f, txt);
        ImVec2 c(w * 0.5f, h * 0.68f);
        dl->AddRectFilled({c.x - ts.x * 0.5f - 18, c.y - 8}, {c.x + ts.x * 0.5f + 18, c.y + ts.y + 8}, IM_COL32(0, 0, 0, 140), 6.0f);
        dl->AddText(hud.text, 22.0f, {c.x - ts.x * 0.5f, c.y}, IM_COL32(245, 225, 175, 255), txt);
    }
    if (!scene.hudTitle.empty()) {
        ImVec2 p(40, 70);
        dl->AddRectFilledMultiColor({0, p.y - 18}, {560, p.y + 66}, IM_COL32(0, 0, 0, 150), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 150));
        ImVec2 d(p.x + 12, p.y + 14);
        dl->AddQuad({d.x, d.y - 12}, {d.x + 12, d.y}, {d.x, d.y + 12}, {d.x - 12, d.y}, IM_COL32(230, 190, 110, 255), 2.0f);
        dl->AddQuadFilled({d.x, d.y - 5}, {d.x + 5, d.y}, {d.x, d.y + 5}, {d.x - 5, d.y}, IM_COL32(230, 190, 110, 255));
        dl->AddText(hud.title, 30.0f, {p.x + 36, p.y - 2}, IM_COL32(240, 205, 130, 255), scene.hudTitle.c_str());
        if (!scene.hudObjective.empty()) {
            dl->AddCircleFilled({p.x + 42, p.y + 48}, 3.0f, IM_COL32(240, 240, 240, 230));
            dl->AddText(hud.text, 21.0f, {p.x + 54, p.y + 36}, IM_COL32(240, 240, 240, 240), scene.hudObjective.c_str());
        }
        dl->AddCircle({80, (float)h - 70}, 34, IM_COL32(255, 255, 255, 90), 48, 3.0f);
        dl->PathArcTo({80, (float)h - 70}, 34, -1.57f, -1.57f + 4.5f, 48);
        dl->PathStroke(IM_COL32(240, 205, 130, 230), 0, 4.0f);
        dl->AddRectFilled({130, (float)h - 82}, {420, (float)h - 76}, IM_COL32(235, 235, 235, 210), 3.0f);
        dl->AddRectFilled({130, (float)h - 66}, {360, (float)h - 61}, IM_COL32(230, 170, 90, 220), 3.0f);
    }
    if (Entity cam = scene.PrimaryCamera()) {
        float heading = std::fmod(-cam.Transform().rotation.y + 3600.0f, 360.0f);
        DrawCompass(dl, hud, heading, {w * 0.5f, 36.0f}, std::min(700.0f, w * 0.45f));
    }
    if (hud.showFps) {
        char buf[256];
        std::snprintf(buf, sizeof(buf), "%.0f FPS  |  %.0f MB", fps, ProcessMemoryMB());
        dl->AddText(hud.text, 18.0f, {(float)w - 190, 14}, IM_COL32(255, 255, 255, 170), buf);
        std::snprintf(buf, sizeof(buf), "GPU: %s", GpuName().c_str());
        ImVec2 gs = hud.text->CalcTextSizeA(15.0f, FLT_MAX, 0.0f, buf);
        dl->AddText(hud.text, 15.0f, {(float)w - gs.x - 14, 38}, IM_COL32(255, 255, 255, 140), buf);
    }
    if (elapsed < 12.0f) {
        int a = (int)(200 * std::min(1.0f, (12.0f - elapsed) / 2.0f));
        const char* help = "WASD move  |  Shift run  |  Space jump  |  E break  |  Esc menu  |  F9 record  |  F12 screenshot";
        ImVec2 ts = hud.text->CalcTextSizeA(18.0f, FLT_MAX, 0.0f, help);
        dl->AddText(hud.text, 18.0f, {(w - ts.x) * 0.5f, (float)h - 40}, IM_COL32(255, 255, 255, a), help);
    }
}

static void GraphicsMenu(Window& window, bool& fullscreen) {
    auto& gs = Renderer::Settings();
    bool changed = false;
    const char* presets[] = {"Low (1 GB RAM / integrated GPU)", "Medium", "High", "Ultra", "Custom"};
    int p = gs.preset;
    if (ImGui::Combo("Quality", &p, presets, 5) && p < 4) {
        bool v = gs.vsync; int fl = gs.fpsLimit;
        gs = GraphicsSettings::Preset(p);
        gs.vsync = v; gs.fpsLimit = fl;
        Renderer::ApplySettings();
        return;
    }
    ImGui::SeparatorText("Resolution & upscaling");
    changed |= ImGui::SliderFloat("Render Scale", &gs.renderScale, 0.25f, 2.0f, "%.2fx");
    changed |= ImGui::Combo("Upscaler", &gs.upscaler, "Bilinear\0Sharpened (FSR-style)\0Nearest (retro pixels)\0");
    if (gs.upscaler == 1) changed |= ImGui::SliderFloat("Sharpness", &gs.sharpness, 0.0f, 1.0f);
    changed |= ImGui::Checkbox("Temporal AA + upscaling (TAA)", &gs.taa);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Accumulates frames: smooth edges and rebuilds detail when Render Scale < 1.\nThe recommended way to gain FPS on integrated GPUs.");
    if (!gs.taa) changed |= ImGui::Checkbox("Anti-aliasing (FXAA)", &gs.fxaa);
    ImGui::SeparatorText("Effects");
    changed |= ImGui::Checkbox("Ambient Occlusion (SSAO)", &gs.ssao);
    changed |= ImGui::Checkbox("Depth of Field", &gs.dof);
    ImGui::SeparatorText("Lighting");
    changed |= ImGui::Checkbox("Shadows", &gs.shadows);
    int res = gs.shadowResolution <= 512 ? 0 : gs.shadowResolution <= 1024 ? 1 : gs.shadowResolution <= 2048 ? 2 : 3;
    if (ImGui::Combo("Shadow Quality", &res, "Low (512)\0Medium (1024)\0High (2048)\0Ultra (4096)\0")) { gs.shadowResolution = 512 << res; changed = true; }
    changed |= ImGui::SliderInt("Shadow Cascades", &gs.shadowCascades, 1, 4);
    changed |= ImGui::Checkbox("Soft Shadows", &gs.softShadows);
    changed |= ImGui::Checkbox("Bloom", &gs.bloom);
    changed |= ImGui::Checkbox("Light Shafts", &gs.godRays);
    changed |= ImGui::Checkbox("Water Reflections", &gs.ssr);
    ImGui::SeparatorText("World detail");
    changed |= ImGui::SliderFloat("Grass Density", &gs.grassDensity, 0.0f, 3.0f);
    changed |= ImGui::SliderFloat("Grass Distance", &gs.grassDistance, 10.0f, 150.0f, "%.0f m");
    changed |= ImGui::SliderFloat("Draw Distance", &gs.drawDistance, 50.0f, 1500.0f, "%.0f m");
    changed |= ImGui::SliderFloat("Level of Detail", &gs.lodBias, 0.3f, 3.0f);
    ImGui::SeparatorText("Display");
    if (ImGui::Checkbox("Fullscreen", &fullscreen)) window.SetFullscreen(fullscreen);
    if (ImGui::Checkbox("VSync", &gs.vsync)) window.SetVSync(gs.vsync);
    ImGui::SliderInt("FPS Limit (0 = off)", &gs.fpsLimit, 0, 360);
    if (changed) { gs.preset = 4; Renderer::ApplySettings(); }
}

int main(int argc, char** argv) {
    std::string scenePath = "scenes/lost_sanctuary.scene.json";
    int width = 1600, height = 900, maxFrames = -1, preset = -1;
    float fixedDt = 1.0f / 60.0f;
    const char* recordTo = nullptr;   // offline capture: every frame is recorded at 1/dt fps
    const char* screenshot = nullptr;
    bool useCam = false, fullscreen = false, forceFull = false, noHud = false;
    float camArgs[5] = {0, 0, 0, 0, 0};
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--width") && i + 1 < argc) width = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--height") && i + 1 < argc) height = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--frames") && i + 1 < argc) maxFrames = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--dt") && i + 1 < argc) fixedDt = (float)std::atof(argv[++i]);
        else if (!std::strcmp(argv[i], "--record") && i + 1 < argc) recordTo = argv[++i];
        else if (!std::strcmp(argv[i], "--screenshot") && i + 1 < argc) screenshot = argv[++i];
        else if (!std::strcmp(argv[i], "--preset") && i + 1 < argc) preset = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--fullscreen")) forceFull = true;
        else if (!std::strcmp(argv[i], "--nohud")) noHud = true;
        else if (!std::strcmp(argv[i], "--camera") && i + 5 < argc) {
            useCam = true;
            for (int k = 0; k < 5; ++k) camArgs[k] = (float)std::atof(argv[++i]);
        }
        else scenePath = argv[i];
    }
    bool headless = maxFrames > 0;
    // resolve a scene passed as an absolute/relative path before changing directory
    if (std::filesystem::exists(scenePath)) scenePath = std::filesystem::absolute(scenePath).string();
    UseExecutableDirectory();

    Window window({"Ember", width, height, true, false});
    Assets::Init();
    Renderer::Init(2048);
    Audio::Init();
    if (!headless) LoadSettings(Renderer::Settings(), fullscreen);
    if (preset >= 0) Renderer::Settings() = GraphicsSettings::Preset(preset);
    Renderer::ApplySettings();
    window.SetVSync(Renderer::Settings().vsync && !headless);
    if ((fullscreen || forceFull) && !headless) { fullscreen = true; window.SetFullscreen(true); }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    ImGui::StyleColorsDark();
    ImGuiStyle& st = ImGui::GetStyle();
    st.WindowRounding = 8; st.FrameRounding = 4; st.WindowPadding = {18, 16};
    st.Colors[ImGuiCol_WindowBg] = {0.06f, 0.07f, 0.06f, 0.92f};
    st.Colors[ImGuiCol_SliderGrab] = st.Colors[ImGuiCol_CheckMark] = {0.95f, 0.75f, 0.42f, 1.0f};
    st.Colors[ImGuiCol_FrameBg] = {0.16f, 0.17f, 0.15f, 1.0f};
    st.Colors[ImGuiCol_Button] = {0.2f, 0.21f, 0.18f, 1.0f};
    st.Colors[ImGuiCol_ButtonHovered] = {0.55f, 0.42f, 0.22f, 1.0f};
    st.Colors[ImGuiCol_Header] = st.Colors[ImGuiCol_HeaderHovered] = {0.4f, 0.32f, 0.18f, 1.0f};
    Hud hud;
    std::string fontPath = AssetPath("fonts/Roboto.ttf"), titlePath = AssetPath("fonts/Roboto.ttf");
    hud.text = std::filesystem::exists(fontPath) ? io.Fonts->AddFontFromFileTTF(fontPath.c_str(), 18.0f) : io.Fonts->AddFontDefault();
    hud.title = std::filesystem::exists(titlePath) ? io.Fonts->AddFontFromFileTTF(titlePath.c_str(), 30.0f) : hud.text;
    ImGui_ImplGlfw_InitForOpenGL(window.Native(), true);
    ImGui_ImplOpenGL3_Init("#version 330");

    Scene scene;
    if (!SceneSerializer::Load(scene, scenePath)) return 1;
    window.SetTitle(scene.name + " - Ember");
    scene.Start();

    bool paused = false;
    FrameRecorder recorder;
    float recordAccum = 0.0f, toastTime = 0.0f;
    bool wantScreenshot = false;
    std::string toast;
    if (recordTo) recorder.Start(recordTo, std::max(1, (int)std::lround(1.0f / fixedDt)));
    if (!headless) Input::SetCursorLocked(true);
    auto last = std::chrono::steady_clock::now();
    float fpsTimer = 0.0f, fps = 0.0f, elapsed = 0.0f;
    int frames = 0, frameCount = 0;
    while (!window.ShouldClose()) {
        auto frameStart = std::chrono::steady_clock::now();
        window.PollEvents();
        Input::NewFrame();
        Input::SetEnabled(true);   // system keys always work; gameplay input is gated below
        float dt = headless ? fixedDt : std::min(std::chrono::duration<float>(frameStart - last).count(), 0.1f);
        last = frameStart;
        elapsed += dt;
        Stats() = {};

        {
            // Esc toggles the pause menu (read directly: game input is disabled while paused)
            static bool escWas = false;
            bool escNow = glfwGetKey(window.Native(), GLFW_KEY_ESCAPE) == GLFW_PRESS;
            if (escNow && !escWas) { paused = !paused; Input::SetCursorLocked(!paused && !headless); }
            escWas = escNow;
        }
        if (Input::KeyPressed(Key::F11)) { fullscreen = !fullscreen; window.SetFullscreen(fullscreen); }
        if (Input::KeyPressed(Key::F3)) hud.showFps = !hud.showFps;
        bool inCinematic = (bool)scene.ActiveCinematic();
        if (inCinematic && !paused && (Input::KeyPressed(Key::Space) || Input::KeyPressed(Key::Enter))) {
            if (scene.ActiveCinematic().Get<CinematicComponent>().skippable) scene.StopCinematic();
        }
        if (Input::KeyPressed(Key::F12)) wantScreenshot = true;
        if (Input::KeyPressed(Key::F9)) {
            if (recorder.Recording()) {
                std::string video = recorder.Stop();
                toast = "Saved " + (video.empty() ? recorder.Folder() : video);
                toastTime = 4.0f;
            } else {
                recorder.Start((std::filesystem::current_path() / "recordings" / ("gameplay_" + Stamp())).string(), 30);
                toast = "Recording... (F9 to stop)";
                toastTime = 2.0f;
            }
        }
        if (!paused && !headless && !Input::CursorLocked() && Input::MousePressed(Mouse::Left)) Input::SetCursorLocked(true);

        Input::SetEnabled(!paused && !inCinematic && !scene.ActiveCinematic());
        scene.paused = paused;
        scene.Update(dt);
        int w = window.Width(), h = window.Height();
        Framebuffer::BindDefault(w, h);
        if (useCam) {
            RenderCamera rc;
            rc.position = {camArgs[0], camArgs[1], camArgs[2]};
            glm::quat q(glm::radians(glm::vec3(camArgs[4], camArgs[3], 0.0f)));
            rc.view = glm::inverse(glm::translate(glm::mat4(1.0f), rc.position) * glm::toMat4(q));
            rc.projection = glm::perspective(glm::radians(62.0f), (float)w / std::max(h, 1), 0.1f, 900.0f);
            rc.farClip = 900.0f;
            scene.Render(rc, w, h);
        } else {
            scene.Render(w, h);
        }
        Renderer::EndScene();
        // capture before the HUD is drawn: videos and screenshots are clean
        if (recorder.Recording() && recordTo) recorder.Capture(w, h);
        else if (recorder.Recording()) {
            recordAccum += dt;
            while (recordAccum >= 1.0f / 30.0f) { recorder.Capture(w, h); recordAccum -= 1.0f / 30.0f; }
        }
        if (wantScreenshot) {
            wantScreenshot = false;
            std::string path = (std::filesystem::current_path() / "screenshots" / ("shot_" + Stamp() + ".png")).string();
            if (FrameRecorder::SaveScreenshot(path, w, h)) { toast = "Screenshot saved: " + path; toastTime = 3.0f; }
        }

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();
        if (!noHud) DrawHud(hud, scene, w, h, fps, elapsed);
        else DrawCinematicOverlay(hud, scene, w, h);
        if (recorder.Recording()) {
            auto* dl = ImGui::GetForegroundDrawList();
            if (std::fmod(elapsed, 1.0f) < 0.6f) dl->AddCircleFilled({30, (float)h - 30}, 8, IM_COL32(230, 40, 40, 255));
            dl->AddText(hud.text, 17.0f, {46, (float)h - 40}, IM_COL32(255, 255, 255, 200), "REC");
        }
        if (toastTime > 0.0f) {
            toastTime -= dt;
            ImGui::GetForegroundDrawList()->AddText(hud.text, 17.0f, {20, 120}, IM_COL32(255, 255, 255, (int)(230 * std::min(1.0f, toastTime))), toast.c_str());
        }
        if (paused) {
            ImGui::GetBackgroundDrawList()->AddRectFilled({0, 0}, {(float)w, (float)h}, IM_COL32(0, 0, 0, 120));
            ImGui::SetNextWindowPos({w * 0.5f, h * 0.5f}, ImGuiCond_Always, {0.5f, 0.5f});
            ImGui::SetNextWindowSize({560, 0});
            ImGui::Begin("Paused", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove);
            ImGui::PushFont(hud.title, 30.0f);
            ImGui::TextColored({0.95f, 0.8f, 0.5f, 1}, "PAUSED");
            ImGui::PopFont();
            ImGui::Spacing();
            if (ImGui::Button("Resume", {-1, 38})) { paused = false; Input::SetCursorLocked(true); }
            ImGui::Spacing();
            if (ImGui::CollapsingHeader("Graphics", ImGuiTreeNodeFlags_DefaultOpen)) GraphicsMenu(window, fullscreen);
            ImGui::Spacing();
            if (ImGui::Button("Save settings", {260, 34})) SaveSettings(Renderer::Settings(), fullscreen);
            ImGui::SameLine();
            if (ImGui::Button("Quit game", {-1, 34})) window.Close();
            ImGui::End();
        }
        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        ++frameCount;
        if (headless && frameCount >= maxFrames) {
            if (screenshot) SaveScreenshot(screenshot, w, h);
            EMBER_INFO("Frames: %d | Memory: %.1f MB | Draw calls: %u | Instances: %u", frameCount, ProcessMemoryMB(), Stats().drawCalls,
                       Renderer::LastStats().instances);
            break;
        }
        window.SwapBuffers();
        fpsTimer += dt; ++frames;
        if (fpsTimer >= 0.5f) { fps = frames / fpsTimer; fpsTimer = 0.0f; frames = 0; }
        int limit = Renderer::Settings().fpsLimit;
        if (limit > 0 && !headless) std::this_thread::sleep_until(frameStart + std::chrono::microseconds(1000000 / limit));
    }
    if (recorder.Recording()) recorder.Stop();
    if (!headless) SaveSettings(Renderer::Settings(), fullscreen);
    scene.Stop();
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    Audio::Shutdown();
    Renderer::Shutdown();
    Assets::Shutdown();
    return 0;
}
