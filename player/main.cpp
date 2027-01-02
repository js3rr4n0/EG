// Ember Player - runs a scene as a standalone game, with HUD and an in-game graphics menu.
//   ember_player [scene.json] [--preset 0..3] [--fullscreen] [--width W --height H]
//   headless capture: --frames N --screenshot out.ppm [--camera x y z yaw pitch] [--dt seconds] [--record folder]
//   --photo: after 30 frames switch to the path traced photo mode (each later frame adds one sample)
//   --talk <conversation> <person>: start a conversation from the Story window after 30 frames (testing)
//   --pick 1,0,2: with --talk, every 30 frames pick that answer (0 = continue to the next line)
//   --journal: open the quest log just before the last frame (screenshots)
//   --input "30 tap F; 40 click 640 360; 50 down W; 80 up W": scripted keys and mouse by frame (tests)
//   In game: P = photo mode (path traced still picture), F12 = screenshot, F9 = record video
#include <ember/Ember.h>
#include <ember/GpuSelect.h>
#include <ember/ui/SettingsMenu.h>
#include <ember/ui/GameHud.h>
#include <ember/ui/GameMenu.h>
#include <glad/gl.h>
#include <GLFW/glfw3.h>
#include <imgui.h>
#include <sstream>
#include <cctype>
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
    std::vector<unsigned char> px(w * h * 4);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px.data());   // the one format that OpenGL ES also reads
    for (int i = 0; i < w * h; ++i) for (int c = 0; c < 3; ++c) px[i * 3 + c] = px[i * 4 + c];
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

// ---------------------------------------------------------------------- HUD ---
struct Hud {
    ImFont* text = nullptr;
    ImFont* title = nullptr;
    int overlay = 1;   // F3: 0 off, 1 FPS + GPU, 2 + GPU time per pass
};

static void DrawCinematicOverlay(Hud& hud, Scene& scene, int w, int h) {
    Entity e = scene.ActiveCinematic();
    if (!e) return;
    auto& c = e.Get<CinematicComponent>();
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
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

// --input "30 tap F; 40 click 640 360; 50 down W; 80 up W; 90 move 300 200; 95 rclick 10 10"
static int KeyFromName(const std::string& n) {
    if (n.size() == 1 && std::isalnum((unsigned char)n[0])) return std::toupper((unsigned char)n[0]);
    static const std::pair<const char*, int> names[] = {{"Space", 32}, {"Escape", 256}, {"Enter", 257}, {"Tab", 258}, {"Backspace", 259}, {"Right", 262},
                                                        {"Left", 263}, {"Down", 264}, {"Up", 265}, {"Shift", 340}, {"Ctrl", 341}};
    for (auto& [k, v] : names) if (n == k) return v;
    if (n.size() >= 2 && n[0] == 'F' && std::isdigit((unsigned char)n[1])) return 289 + std::atoi(n.c_str() + 1);   // F1..F12
    return -1;
}
static void RunInputScript(const std::string& script, int frame) {
    static std::vector<std::pair<int, int>> releases;   // frame, key (mouse buttons as -1 - button)
    for (auto it = releases.begin(); it != releases.end();) {
        if (it->first <= frame) {
            if (it->second >= 0) ember::Input::Simulate(it->second, false);
            else ember::Input::SimulateMouse(-1 - it->second, false);
            it = releases.erase(it);
        } else ++it;
    }
    if (script.empty()) return;
    std::stringstream all(script);
    std::string ev;
    while (std::getline(all, ev, ';')) {
        std::stringstream ss(ev);
        int f = -1;
        std::string what, a;
        ss >> f >> what;
        if (f != frame) continue;
        if (what == "tap" || what == "down" || what == "up") {
            ss >> a;
            int k = KeyFromName(a);
            if (k < 0) continue;
            ember::Input::Simulate(k, what != "up");
            if (what == "tap") releases.push_back({frame + 2, k});
        } else if (what == "finger") {   // "30 finger 1 down 300 800; 60 finger 1 move 400 700; 90 finger 1 up 400 700" (with --touch)
            int id = 0;
            float x = 0, y = 0;
            ss >> id >> a >> x >> y;
            ember::Input::Finger(id, a == "down" ? 0 : a == "up" ? 2 : 1, {x, y});
        } else if (what == "click" || what == "rclick" || what == "move") {
            float x = 0, y = 0;
            ss >> x >> y;
            ember::Input::SimulateMouseMove({x, y});
            if (what == "move") continue;
            int b = what == "click" ? 0 : 1;
            ember::Input::SimulateMouse(b, true);
            releases.push_back({frame + 2, -1 - b});
        }
    }
}


// A phone: a small ring under the thumb that walks, and buttons for games that do not draw their own.
static void DrawTouch(Hud& hud, int w, int h, bool playing) {
    auto* dl = ImGui::GetForegroundDrawList();
    glm::vec2 base, knob;
    float r = 0.0f, u = h / 1080.0f;
    if (!playing) return;
    if (Input::TouchStick(base, knob, r)) {
        glm::vec2 d = knob - base;
        if (glm::length(d) > r) d *= r / glm::length(d);
        bool run = Input::TouchHeld(Key::LeftShift);
        dl->AddCircleFilled({base.x, base.y}, r, IM_COL32(0, 0, 0, 50), 48);
        dl->AddCircle({base.x, base.y}, r, IM_COL32(255, 245, 220, run ? 170 : 80), 48, 3 * u);
        dl->AddCircleFilled({base.x + d.x, base.y + d.y}, r * 0.42f, IM_COL32(255, 245, 220, run ? 190 : 120), 32);
    }
    static int silent = 0;   // frames in which the game declared no buttons
    static bool own = false; // the ones below are ours
    silent = Input::TouchZonesLastFrame() > 0 && !own ? 0 : silent + 1;
    own = silent > 5;
    if (!own) return;
    static const struct { int key; const char* name; float x, y, r; } buttons[] = {
        {Key::Space, "Jump", 150, 170, 84}, {Key::E, "E", 330, 130, 64}, {-2, "Use", 210, 370, 72}, {Key::F, "F", 390, 300, 54}, {Key::Escape, "II", 90, 990, 46}};
    for (auto& b : buttons) {
        ImVec2 c{w - b.x * u, h - b.y * u};
        float br = b.r * u;
        Input::TouchZone(b.key, {c.x - br, c.y - br}, {c.x + br, c.y + br});
        dl->AddCircleFilled(c, br, Input::TouchHeld(b.key) ? IM_COL32(255, 245, 220, 110) : IM_COL32(0, 0, 0, 90), 40);
        dl->AddCircle(c, br, IM_COL32(255, 245, 220, 130), 40, 3 * u);
        ImVec2 ts = hud.text->CalcTextSizeA(34 * u, FLT_MAX, 0.0f, b.name);
        dl->AddText(hud.text, 34 * u, {c.x - ts.x * 0.5f, c.y - ts.y * 0.5f}, IM_COL32(255, 245, 220, 220), b.name);
    }
}

#ifdef __ANDROID__
int EmberMain(int argc, char** argv) {   // called by engine/android/AndroidMain.cpp
#else
int main(int argc, char** argv) {
#endif
    std::string scenePath = "scenes/lost_sanctuary.scene.json", gameName;
    bool sceneGiven = false;
    int width = 1600, height = 900, maxFrames = -1, preset = -1;
    std::vector<std::string> overrides;
    std::string dumpTexts, settingsTab, give;
    bool openBag = false, asPhone = false;
    float fixedDt = 1.0f / 60.0f;
    const char* recordTo = nullptr;
    int skipDraw = 0, drawEvery = 1;
    bool recordHud = false;   // --record-hud: the recording also shows the texts on the screen
    bool startPaused = false;
    int startOverlay = -1;   // offline capture: every frame is recorded at 1/dt fps
    const char* screenshot = nullptr;
    bool useCam = false, fullscreen = false, forceFull = false, noHud = false, photo = false;
    int photoAt = -1;
    std::string talkId, talkWith, picks, inputScript, projectDir, atObject;
    int openJournalAt = -1;
    float camArgs[5] = {0, 0, 0, 0, 0};
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--width") && i + 1 < argc) width = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--height") && i + 1 < argc) height = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--frames") && i + 1 < argc) maxFrames = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--dt") && i + 1 < argc) fixedDt = (float)std::atof(argv[++i]);
        else if (!std::strcmp(argv[i], "--record-hud")) recordHud = true;
        else if (!std::strcmp(argv[i], "--skip") && i + 1 < argc) skipDraw = std::atoi(argv[++i]);     // testing: the first frames are played but not drawn
        else if (!std::strcmp(argv[i], "--every") && i + 1 < argc) drawEvery = std::max(1, std::atoi(argv[++i]));   // and then one of every so many
        else if (!std::strcmp(argv[i], "--record") && i + 1 < argc) recordTo = argv[++i];
        else if (!std::strcmp(argv[i], "--paused")) startPaused = true;
        else if (!std::strcmp(argv[i], "--give") && i + 1 < argc) give = argv[++i];   // testing: "Sword,Potion,Potion"
        else if (!std::strcmp(argv[i], "--bag")) openBag = true;
        else if (!std::strcmp(argv[i], "--overlay") && i + 1 < argc) startOverlay = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--screenshot") && i + 1 < argc) screenshot = argv[++i];
        else if (!std::strcmp(argv[i], "--preset") && i + 1 < argc) preset = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--set") && i + 1 < argc) overrides.push_back(argv[++i]);
        else if (!std::strcmp(argv[i], "--fullscreen")) forceFull = true;
        else if (!std::strcmp(argv[i], "--touch")) Input::SetTouchDevice(true);   // phone controls; the mouse is a finger
        else if (!std::strcmp(argv[i], "--phone")) { Input::SetTouchDevice(true); asPhone = true; }   // and its graphics settings
        else if (!std::strcmp(argv[i], "--nohud")) noHud = true;
        else if (!std::strcmp(argv[i], "--dump-texts") && i + 1 < argc) dumpTexts = argv[++i];
        else if (!std::strcmp(argv[i], "--settings") && i + 1 < argc) settingsTab = argv[++i];
        else if (!std::strcmp(argv[i], "--photo")) photoAt = 30;
        else if (!std::strcmp(argv[i], "--talk") && i + 2 < argc) { talkId = argv[++i]; talkWith = argv[++i]; }
        else if (!std::strcmp(argv[i], "--pick") && i + 1 < argc) picks = argv[++i];
        else if (!std::strcmp(argv[i], "--journal")) openJournalAt = 1;
        else if (!std::strcmp(argv[i], "--input") && i + 1 < argc) inputScript = argv[++i];
        else if (!std::strcmp(argv[i], "--project") && i + 1 < argc) projectDir = argv[++i];   // a project folder (its levels and files)
        else if (!std::strcmp(argv[i], "--at") && i + 1 < argc) atObject = argv[++i];   // testing: start next to this object
        else if (!std::strcmp(argv[i], "--camera") && i + 5 < argc) {
            useCam = true;
            for (int k = 0; k < 5; ++k) camArgs[k] = (float)std::atof(argv[++i]);
        }
        else { scenePath = argv[i]; sceneGiven = true; }
    }
    bool headless = maxFrames > 0;
    if (!projectDir.empty()) {
        projectDir = std::filesystem::absolute(projectDir).string();
        if (!sceneGiven) {   // its start level
            std::ifstream pf(std::filesystem::path(projectDir) / "project.json");
            json pj = pf ? json::parse(pf, nullptr, false) : json();
            scenePath = pj.is_object() ? pj.value("startLevel", "levels/main.scene.json") : "levels/main.scene.json";
            sceneGiven = true;
            gameName = pj.is_object() ? pj.value("name", "") : "";
        }
        SetProjectRoot(projectDir);
    }
    // resolve a scene passed as an absolute/relative path before changing directory
    if (std::filesystem::exists(scenePath)) scenePath = std::filesystem::absolute(scenePath).string();
    UseExecutableDirectory();
    if (!sceneGiven) {   // an exported game: game.json next to the program names the first level
        std::ifstream gf("game.json");
        json gj = gf ? json::parse(gf, nullptr, false) : json();
        if (gj.is_object()) {
            scenePath = gj.value("scene", scenePath);
            gameName = gj.value("name", "");
            if (startOverlay < 0) startOverlay = 0;   // players don't need the FPS counter
        }
    }

    Window window({gameName.empty() ? "Ember" : gameName, width, height, true, false});
    Assets::Init();
    Renderer::Init(2048);
    Audio::Init();
    if (!headless && !LoadUserSettings(Renderer::Settings()))
#ifdef __ANDROID__
        Renderer::Settings() = GraphicsSettings::Phone(window.Height());
#else
        Renderer::Settings() = GraphicsSettings::Preset(ui::RecommendedPreset());   // first run: pick for this GPU
#endif
    if (asPhone) Renderer::Settings() = GraphicsSettings::Phone(window.Height());
    if (preset >= 0) Renderer::Settings() = GraphicsSettings::Preset(preset);
    for (auto& o : overrides) {   // --set key=value (any graphics setting, for testing)
        size_t eq = o.find('=');
        if (eq == std::string::npos || !ApplySetting(Renderer::Settings(), o.substr(0, eq), o.substr(eq + 1)))
            EMBER_WARN("--set %s: unknown setting or bad value", o.c_str());
    }
    if (forceFull) Renderer::Settings().displayMode = 1;
    Renderer::ApplySettings();
    if (headless) window.SetVSync(false);
    else ui::ApplyDisplay(window, Renderer::Settings());
    fullscreen = window.Fullscreen();

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;   // menus and settings with a controller
    ImGui::StyleColorsDark();
    ImGuiStyle& st = ImGui::GetStyle();
    st.WindowRounding = 8; st.FrameRounding = 4; st.WindowPadding = {18, 16};
    st.Colors[ImGuiCol_WindowBg] = {0.06f, 0.07f, 0.06f, 0.92f};
    st.Colors[ImGuiCol_SliderGrab] = st.Colors[ImGuiCol_CheckMark] = {0.95f, 0.75f, 0.42f, 1.0f};
    st.Colors[ImGuiCol_FrameBg] = {0.16f, 0.17f, 0.15f, 1.0f};
    st.Colors[ImGuiCol_Button] = {0.2f, 0.21f, 0.18f, 1.0f};
    st.Colors[ImGuiCol_ButtonHovered] = {0.55f, 0.42f, 0.22f, 1.0f};
    st.Colors[ImGuiCol_Tab] = {0.13f, 0.13f, 0.12f, 1.0f};
    st.Colors[ImGuiCol_TabHovered] = {0.55f, 0.42f, 0.22f, 1.0f};
    st.Colors[ImGuiCol_TabSelected] = {0.38f, 0.3f, 0.17f, 1.0f};
    st.Colors[ImGuiCol_TabSelectedOverline] = {0.95f, 0.75f, 0.42f, 1.0f};
    st.Colors[ImGuiCol_FrameBgHovered] = {0.24f, 0.23f, 0.19f, 1.0f};
    st.Colors[ImGuiCol_FrameBgActive] = {0.3f, 0.27f, 0.2f, 1.0f};
    st.Colors[ImGuiCol_ButtonActive] = {0.7f, 0.52f, 0.26f, 1.0f};
    st.Colors[ImGuiCol_Header] = st.Colors[ImGuiCol_HeaderHovered] = {0.4f, 0.32f, 0.18f, 1.0f};
    if (Input::TouchDevice()) {   // windows and letters for a screen that is held in the hands
        float big = std::max(1.0f, window.Height() / 560.0f);
        st.ScaleAllSizes(big);
        st.FontScaleMain = big;
        st.ScrollbarSize = 26.0f * big;
    }
    Hud hud;
    std::string fontPath = AssetPath("fonts/Roboto.ttf"), titlePath = AssetPath("fonts/Roboto.ttf");
    hud.text = std::filesystem::exists(fontPath) ? io.Fonts->AddFontFromFileTTF(fontPath.c_str(), 18.0f) : io.Fonts->AddFontDefault();
    hud.title = std::filesystem::exists(titlePath) ? io.Fonts->AddFontFromFileTTF(titlePath.c_str(), 30.0f) : hud.text;
    ImGui_ImplGlfw_InitForOpenGL(window.Native(), true);
#ifdef EMBER_GLES
    ImGui_ImplOpenGL3_Init("#version 300 es");
#else
    ImGui_ImplOpenGL3_Init("#version 330");
#endif

    Scene scene;
    ui::HudContext gameHud;
    gameHud.text = hud.text;
    gameHud.title = hud.title;
    ImFont* engineText = hud.text, *engineTitle = hud.title;   // the game's own fonts replace these (3.7)
    std::string currentScene = scenePath;

    // ---- loading screen: models, textures and the ground around the player are ready before play ----
    nlohmann::json loadLook;
    bool simpleSettings = false;        // project.json "settings": "simple"
    bool fixedCamera = false;           // project.json "fixedCamera": true: the player cannot change the field of view, and nothing is out of focus
    std::vector<std::string> preload;   // project.json "preload": files the scripts will ask for later
    {
        std::string text;
        if (ReadTextFile(AssetPath("project.json"), text)) {
            auto pj = nlohmann::json::parse(text, nullptr, false);
            if (pj.is_object()) {
                if (pj.contains("loading")) loadLook = pj["loading"];
                simpleSettings = pj.value("settings", nlohmann::json()) == "simple";
                fixedCamera = pj.value("fixedCamera", false);
                if (pj.contains("preload") && pj["preload"].is_array()) for (auto& v : pj["preload"]) if (v.is_string()) preload.push_back(v.get<std::string>());
            }
        }
    }
    auto loadingFrame = [&](float progress, const std::string& title, const char* what) {
        window.PollEvents();
        int w = window.Width(), h = window.Height();
        Framebuffer::BindDefault(w, h);
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();
        auto* dl = ImGui::GetForegroundDrawList();
        if (loadLook.is_object()) {   // the game's own loading screen: project.json "loading" (4.1)
            float u = h / 1080.0f;
            static float shown = 0.0f;
            shown = progress < shown ? progress : shown + (progress - shown) * 0.5f;
            auto col = [&](const char* k, ImU32 d) {
                if (!loadLook.contains(k) || !loadLook[k].is_array() || loadLook[k].size() < 3) return d;
                auto& c = loadLook[k];
                return (ImU32)IM_COL32((int)(c[0].get<float>() * 255), (int)(c[1].get<float>() * 255), (int)(c[2].get<float>() * 255), c.size() > 3 ? (int)(c[3].get<float>() * 255) : 255);
            };
            std::string lang = GameLanguage().substr(0, 2);
            auto word = [&](const char* k) {
                if (!loadLook.contains(k)) return std::string();
                auto& v = loadLook[k];
                if (v.is_string()) return v.get<std::string>();
                return v.is_object() ? v.value(lang, v.value("en", std::string())) : std::string();
            };
            ImFont* f = ui::GameFont(loadLook.value("font", std::string()), hud.title);
            dl->AddRectFilled({0, 0}, {(float)w, (float)h}, col("background", IM_COL32(8, 8, 8, 255)));
            if (std::string pic = loadLook.value("image", std::string()); !pic.empty())
                if (auto t = Assets::GetTexture(pic)) dl->AddImage((ImTextureID)(intptr_t)t->Id(), {0, 0}, {(float)w, (float)h}, {0, 1}, {1, 0});
            ImU32 ink = col("color", IM_COL32(220, 214, 196, 255)), dim = (ink & 0x00FFFFFF) | (130u << 24);
            float x = 120 * u, y = h - 250 * u;
            dl->AddText(f, 84 * u, {x, y - 60 * u}, ink, word("title").c_str());
            dl->AddText(f, 26 * u, {x + 4 * u, y + 44 * u}, dim, word("subtitle").c_str());
            dl->AddLine({x, y + 110 * u}, {w - x, y + 110 * u}, (ink & 0x00FFFFFF) | (50u << 24), std::max(1.0f, 2 * u));
            dl->AddLine({x, y + 110 * u}, {x + (w - 2 * x) * shown, y + 110 * u}, ink, std::max(1.0f, 3 * u));
            dl->AddText(f, 22 * u, {x, y + 126 * u}, dim, word("text").c_str());
            (void)what; (void)title;
        } else {
        dl->AddRectFilledMultiColor({0, 0}, {(float)w, (float)h}, IM_COL32(18, 14, 12, 255), IM_COL32(18, 14, 12, 255),
                                    IM_COL32(40, 26, 16, 255), IM_COL32(40, 26, 16, 255));
        ImVec2 ts = hud.title->CalcTextSizeA(44.0f, FLT_MAX, 0.0f, title.c_str());
        dl->AddText(hud.title, 44.0f, {(w - ts.x) * 0.5f, h * 0.38f}, IM_COL32(245, 215, 160, 255), title.c_str());
        float bw = std::min(560.0f, w * 0.6f), bx = (w - bw) * 0.5f, by = h * 0.38f + 84.0f;
        dl->AddRectFilled({bx, by}, {bx + bw, by + 6}, IM_COL32(255, 255, 255, 40), 3.0f);
        dl->AddRectFilled({bx, by}, {bx + bw * glm::clamp(progress, 0.02f, 1.0f), by + 6}, IM_COL32(255, 150, 50, 255), 3.0f);
        ImVec2 ws = hud.text->CalcTextSizeA(17.0f, FLT_MAX, 0.0f, what);
        dl->AddText(hud.text, 17.0f, {(w - ws.x) * 0.5f, by + 18}, IM_COL32(255, 255, 255, 150), what);
        }
        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        window.SwapBuffers();
    };
    bool inTitle = false, showSettings = false;   // title screen (Game > Menus in the editor), settings page of the menus
    ui::MenuState titleMenu, pauseMenu;
    auto loadScene = [&](const std::string& path) {
        scene.Stop();
        std::string title = gameName.empty() ? "Ember" : gameName;
        loadingFrame(0.03f, title, GT("Loading the level..."));
        if (!SceneSerializer::Load(scene, path)) { EMBER_ERROR("Could not load %s", path.c_str()); return false; }
        if (gameName.empty() && !scene.name.empty()) title = scene.name;
        // every model and picture the level uses
        std::vector<std::string> models, textures;
        for (auto [e, mr] : scene.Registry().view<MeshRendererComponent>().each())
            if (std::find(models.begin(), models.end(), mr.mesh) == models.end()) models.push_back(mr.mesh);
        for (auto [e, sr] : scene.Registry().view<SpriteRendererComponent>().each())
            if (!sr.texture.empty() && std::find(textures.begin(), textures.end(), sr.texture) == textures.end()) textures.push_back(sr.texture);
        for (auto& m : preload) if (std::find(models.begin(), models.end(), m) == models.end()) models.push_back(m);
        size_t total = std::max<size_t>(1, models.size() + textures.size()), done = 0;
        auto tick = std::chrono::steady_clock::now();
        auto progress = [&](const char* what) {
            ++done;
            if (std::chrono::steady_clock::now() - tick > std::chrono::milliseconds(30)) {
                loadingFrame(0.05f + 0.6f * done / total, title, what);
                tick = std::chrono::steady_clock::now();
            }
        };
        for (auto& m : models) { Assets::GetModel(m); progress(GT("Loading models...")); }
        for (auto& t : textures) { Assets::GetTexture(t); progress(GT("Loading textures...")); }
        for (int all = std::max(1, Texture::Pending()), left; (left = Texture::Pending()) > 0;) {   // the threads are still at it
            Texture::Pump(0.05f);
            loadingFrame(0.65f + 0.3f * (1.0f - left / (float)all), title, GT("Loading textures..."));
        }
        currentScene = path;
        window.SetTitle(gameName.empty() ? scene.name + " - Ember" : gameName);
        gameHud.mapOpen = false;
        gameHud.journalOpen = false;
        inTitle = scene.menus.titleScreen;
        titleMenu = ui::MenuState();
        gameHud.elapsed = 0.0f;
        gameHud.map.Invalidate();
        scene.Start();
        for (size_t a = 0, b; a < give.size(); a = b + 1) {   // --give
            b = give.find(',', a);
            if (b == std::string::npos) b = give.size();
            if (b > a) scene.GiveItem(give.substr(a, b - a));
        }
        if (openBag) scene.OpenBag();
        // the ground streams in around the camera: render (hidden) until it settles
        bool terrain = false;
        for (auto [e, tc] : scene.Registry().view<TerrainComponent>().each()) { (void)tc; terrain = true; }
        if (terrain) {
            auto start = std::chrono::steady_clock::now();
            int lastChunks = -1, stable = 0;
            for (int f = 0; f < 600; ++f) {
                int w = window.Width(), h = window.Height();
                Framebuffer::BindDefault(w, h);
                scene.Render(w, h);
                Renderer::EndScene();
                int chunks = scene.Terrain() ? scene.Terrain()->ChunksLoaded() : 0;
                stable = chunks == lastChunks ? stable + 1 : 0;
                lastChunks = chunks;
                float secs = std::chrono::duration<float>(std::chrono::steady_clock::now() - start).count();
                loadingFrame(0.65f + 0.35f * std::min(1.0f, secs / 4.0f), title, GT("Building the world..."));
                if ((stable > 12 && f > 20) || secs > (headless ? 2.0f : 6.0f)) break;
            }
        }
        return true;
    };
    SetGameLanguage(Renderer::Settings().language);   // the loading screen, before the level says its own
    if (!dumpTexts.empty()) {   // --dump-texts out.txt: every text a player can read in the level (to translate it)
        if (!SceneSerializer::Load(scene, scenePath)) return 1;
        std::string all;
        for (auto& t : scene.PlayerTexts()) all += t + "\n";
        bool ok = WriteTextFile(dumpTexts, all);
        std::fflush(stdout);
        std::_Exit(ok ? 0 : 1);   // a tool run: skip tearing down the window and audio
    }
    if (!loadScene(scenePath)) return 1;

    bool paused = startPaused || !settingsTab.empty();
    if (!settingsTab.empty()) { showSettings = true; ui::SelectSettingsTab(settingsTab.c_str()); }   // --settings Controls (screenshots)
    if (startOverlay >= 0) hud.overlay = startOverlay;
    FrameRecorder recorder;
    float recordAccum = 0.0f, toastTime = 0.0f;
    bool wantScreenshot = false;
    std::string toast;
    if (recordTo) recorder.Start(recordTo, std::max(1, (int)std::lround(1.0f / fixedDt)));
    if (!headless) Input::SetCursorLocked(true);
    auto last = std::chrono::steady_clock::now();
    float fpsTimer = 0.0f, fps = 0.0f, elapsed = 0.0f, cpuMs = 0.0f;
    int frames = 0, frameCount = 0;
    while (!window.ShouldClose()) {
        ui::ApplyControls(Renderer::Settings());
        if (fixedCamera) { Renderer::Settings().fov = 0.0f; Renderer::Settings().dof = false; }
        hud.text = gameHud.text = ui::GameFont(scene.hud.font, engineText);
        hud.title = gameHud.title = ui::GameFont(scene.hud.titleFont, engineTitle);
        ImGui::GetIO().FontDefault = hud.text;   // the options speak with the letters of the game
        scene.UseLanguage(Renderer::Settings().language.empty() ? scene.gameLanguage : Renderer::Settings().language);
        auto frameStart = std::chrono::steady_clock::now();
        window.PollEvents();
        RunInputScript(inputScript, frameCount);
        Input::NewFrame();
        Input::SetEnabled(true);   // system keys always work; gameplay input is gated below
        float dt = headless ? fixedDt : std::min(std::chrono::duration<float>(frameStart - last).count(), 0.1f);
        last = frameStart;
        elapsed += dt;
        Stats() = {};

        {
            // Esc toggles the pause menu (read directly: game input is disabled while paused)
            static bool escWas = false;
            bool escNow = glfwGetKey(window.Native(), GLFW_KEY_ESCAPE) == GLFW_PRESS || Input::TouchHeld(Key::Escape) || Input::PadButton(GLFW_GAMEPAD_BUTTON_START) ||
                          (paused && Input::PadButton(GLFW_GAMEPAD_BUTTON_B));   // Start pauses, B goes back
            if (escNow && !escWas) {
                if (showSettings) showSettings = false;
                else if (scene.game.choice.open) scene.CloseChoiceMenu();
                else if (scene.game.bag.open) scene.game.bag.open = false;
                else if (scene.game.scriptMenus) {}   // the game's own script answers Esc
                else if (inTitle) {}
                else if (gameHud.mapOpen || gameHud.journalOpen) { gameHud.mapOpen = false; gameHud.journalOpen = false; }
                else { paused = !paused; pauseMenu = ui::MenuState(); Input::SetCursorLocked(!paused && !headless); }
            }
            escWas = escNow;
        }
        if (Input::KeyPressed(Key::F11)) {
            fullscreen = !window.Fullscreen();
            Renderer::Settings().displayMode = fullscreen ? 1 : 0;
            ui::ApplyDisplay(window, Renderer::Settings());
        }
        if (Input::KeyPressed(Key::F3)) hud.overlay = (hud.overlay + 1) % 3;
        const bool ownMenus = scene.game.scriptMenus;   // typing in a terminal must not open the map or photo mode
        if (scene.game.quit) window.Close();
        if (scene.game.openSettings) { scene.game.openSettings = false; showSettings = true; }
        if (!ownMenus && Input::KeyPressed(Key::M) && !paused && scene.hud.minimap && !scene.InDialog()) gameHud.mapOpen = !gameHud.mapOpen;
        if (!ownMenus && Input::KeyPressed(Key::J) && !paused && !scene.quests.empty() && !scene.InDialog()) gameHud.journalOpen = !gameHud.journalOpen;
        bool wantMouse = inTitle || (ownMenus && showSettings) || scene.game.battle.menuOpen || scene.game.choice.open || scene.game.bag.open || scene.game.freeMouse || scene.game.result != 0 || scene.game.choosingClass || (scene.InDialog() && !scene.Talk().choices.empty());
        {
            static bool menuScreen = false;   // result / class screens and answers in a conversation use the mouse
            if (wantMouse && Input::CursorLocked()) Input::SetCursorLocked(false);
            if (!wantMouse && menuScreen && !paused && !headless) Input::SetCursorLocked(true);
            menuScreen = wantMouse;
        }
        if (!scene.game.nextScene.empty()) {
            std::string next = scene.game.nextScene, spawn;
            scene.game.nextScene.clear();
            if (size_t hash = next.find('#'); hash != std::string::npos) { spawn = next.substr(hash + 1); next = next.substr(0, hash); }
            std::string path = std::filesystem::exists(next) ? next : AssetPath(next);
            std::string travel = scene.TravelState();   // the progress goes along (4.0)
            if (loadScene(path)) {
                scene.ApplyTravel(travel);
                if (!spawn.empty()) scene.PlacePlayerAt(spawn);
                inTitle = false;
            }
        }
        bool inCinematic = (bool)scene.ActiveCinematic();
        if (inCinematic && !paused && (Input::KeyPressed(Key::Space) || Input::KeyPressed(Key::Enter))) {
            if (scene.ActiveCinematic().Get<CinematicComponent>().skippable) scene.StopCinematic();
        }
        if (Input::KeyPressed(Key::F12)) wantScreenshot = true;
        if (!ownMenus && Input::KeyPressed(Key::P) && !paused && !gameHud.mapOpen && scene.game.result == 0 && !scene.game.choosingClass) {
            photo = !photo;   // photo mode: the game holds still and a path traced picture builds up
            if (photo) Renderer::ResetPathTrace();
            toast = photo ? "Photo mode: hold still... F12 saves the picture, P goes back to the game" : "";
            toastTime = photo ? 4.0f : 0.0f;
        }
        if (photoAt >= 0 && frameCount == photoAt) { photo = true; Renderer::ResetPathTrace(); }   // --photo: after the world settles
        if (!atObject.empty() && frameCount == 20) {   // test: stand 1.6 m in front of an object, facing it
            Entity who = scene.FindByName(atObject);
            if (Entity pl = scene.Player(); pl && who) {
                glm::vec3 c = who.Transform().position;
                glm::vec3 at = c + glm::vec3(0.0f, 0.0f, 1.6f);
                float g;
                if (scene.TerrainHeight(at.x, at.z, g)) at.y = g + 0.05f; else at.y = c.y + 0.3f;
                pl.Transform().position = at;
                pl.Transform().rotation.y = 0.0f;
                if (pl.Has<RigidBodyComponent>()) pl.Get<RigidBodyComponent>().velocity = glm::vec3(0.0f);
            }
        }
        if (!talkId.empty() && frameCount == 30) {   // test: walk up to the person and talk
            Entity who = scene.FindByName(talkWith);
            if (Entity pl = scene.Player(); pl && who) {
                glm::vec3 ahead = who.Transform().position + glm::vec3(1.2f, 0.0f, 1.6f);
                pl.Transform().position = ahead;
                if (pl.Has<RigidBodyComponent>()) pl.Get<RigidBodyComponent>().velocity = glm::vec3(0.0f);
            }
            scene.StartConversation(talkId, who);
        }
        if (openJournalAt > 0 && frameCount == (maxFrames > 2 ? maxFrames - 2 : 1)) gameHud.journalOpen = true;
        if (!talkId.empty() && frameCount > 30 && (frameCount - 30) % 30 == 0) {   // --pick 1,0,2: answers (0 = just continue)
            size_t k = (size_t)(frameCount - 30) / 30 - 1;
            std::vector<int> list;
            for (size_t a = 0; a < picks.size(); ++a) if (picks[a] >= '0' && picks[a] <= '9') list.push_back(picks[a] - '0');
            if (k < list.size()) { if (list[k] > 0) scene.PickChoice(list[k] - 1); else scene.ContinueTalk(); }
        }
        Renderer::PathTracing().enabled = photo;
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
        if (!paused && !headless && !wantMouse && !Input::CursorLocked() && Input::MousePressed(Mouse::Left)) Input::SetCursorLocked(true);

        Input::SetEnabled(!paused && !inTitle && !inCinematic && !scene.ActiveCinematic());
        scene.paused = paused || (ownMenus && showSettings) || inTitle || gameHud.mapOpen || gameHud.journalOpen || photo;
        scene.Update(dt);
        if (inTitle) scene.AnimatePreview(dt);   // the world stays alive behind the title (idle animations, fire, water)
        int w = window.Width(), h = window.Height();
        Framebuffer::BindDefault(w, h);
        bool drawn = frameCount >= skipDraw && (frameCount - skipDraw) % drawEvery == 0;
        if (!drawn) {
        } else if (useCam) {
            RenderCamera rc;
            rc.position = {camArgs[0], camArgs[1], camArgs[2]};
            glm::quat q(glm::radians(glm::vec3(camArgs[4], camArgs[3], 0.0f)));
            rc.view = glm::inverse(glm::translate(glm::mat4(1.0f), rc.position) * glm::toMat4(q));
            rc.projection = glm::perspective(glm::radians(62.0f), (float)w / std::max(h, 1), 0.1f, 900.0f);
            rc.farClip = 900.0f;
            scene.Render(rc, w, h);
        } else if (inTitle && scene.menus.slowCamera) {   // title screen: the camera turns slowly over the world
            RenderCamera rc = scene.CameraFor(scene.PrimaryCamera(), w, h);
            float a = std::sin(elapsed * 0.08f) * glm::radians(9.0f);
            rc.view = glm::rotate(glm::mat4(1.0f), a, glm::vec3(0, 1, 0)) * rc.view;
            scene.Render(rc, w, h);
        } else {
            scene.Render(w, h);
        }
        if (drawn) Renderer::EndScene();
        // capture before the HUD is drawn: videos and screenshots are clean
        if (recorder.Recording() && recordTo) { if (!recordHud && drawn) recorder.Capture(w, h); }
        else if (recorder.Recording()) {
            recordAccum += dt;
            while (recordAccum >= 1.0f / 30.0f) { recorder.Capture(w, h); recordAccum -= 1.0f / 30.0f; }
        }
        if (wantScreenshot) {
            wantScreenshot = false;
            std::string path = (std::filesystem::current_path() / "screenshots" / ("shot_" + Stamp() + ".png")).string();
            if (FrameRecorder::SaveScreenshot(path, w, h)) { toast = std::string(GT("Screenshot saved:")) + " " + path; toastTime = 3.0f; }
        }

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        if (Input::TouchDevice()) {   // the finger is the mouse of the menus; dragging a page scrolls it
            auto& tio = ImGui::GetIO();
            static bool backWas = false, downWas = false;
            static float dragFrom = 0.0f;
            bool back = Input::TouchHeld(Key::Escape), down = !Input::CursorLocked() && Input::TouchHeld(-2);
            glm::vec2 at = Input::MousePosition();
            tio.AddMousePosEvent(at.x, at.y);
            tio.AddMouseButtonEvent(0, down);
            if (down && downWas && !ImGui::IsAnyItemActive()) tio.AddMouseWheelEvent(0.0f, (at.y - dragFrom) / (ImGui::GetFontSize() * 5.0f));
            dragFrom = at.y; downWas = down;
            if (back != backWas) { tio.AddKeyEvent(ImGuiKey_Escape, back); backWas = back; }
        }
        ImGui::NewFrame();
        if (Input::TouchDevice() && !noHud) DrawTouch(hud, w, h, Input::CursorLocked() && !paused && !showSettings);
        if (photo && !noHud) {
            int samples = Renderer::PathTraceSamples(), target = Renderer::PathTracing().maxSamples;
            char line[200];
            std::snprintf(line, sizeof(line), samples >= target ? "PHOTO MODE  -  finished (%d samples)  -  F12 save picture  -  P back to the game"
                                                               : "PHOTO MODE  -  %d / %d samples  -  F12 save picture  -  P back to the game",
                          samples, target);
            auto* dl = ImGui::GetForegroundDrawList();
            ImVec2 ts = hud.text->CalcTextSizeA(17.0f, FLT_MAX, 0.0f, line);
            dl->AddRectFilled({w * 0.5f - ts.x * 0.5f - 16, h - 52.0f}, {w * 0.5f + ts.x * 0.5f + 16, h - 20.0f}, IM_COL32(0, 0, 0, 150), 8.0f);
            dl->AddText(hud.text, 17.0f, {w * 0.5f - ts.x * 0.5f, h - 45.0f}, IM_COL32(255, 230, 190, 235), line);
            if (samples < target)
                dl->AddRectFilled({w * 0.5f - ts.x * 0.5f - 16, h - 22.0f},
                                  {w * 0.5f - ts.x * 0.5f - 16 + (ts.x + 32) * samples / (float)target, h - 20.0f}, IM_COL32(255, 160, 60, 255));
        }
        if (!noHud && !photo && !inTitle) {
            gameHud.behindWindows = showSettings || paused;
            ui::HudAction act = ui::GameHud(scene, gameHud, {0, 0}, {(float)w, (float)h}, dt, !headless);
            if (act == ui::HudAction::Restart) loadScene(currentScene);
            if (act == ui::HudAction::Quit) window.Close();
        }
        DrawCinematicOverlay(hud, scene, w, h);
        if (!noHud && !photo && !inTitle && !scene.ActiveCinematic() && (!scene.game.fight.active || hud.overlay == 2)) ui::PerformanceOverlay(hud.overlay, fps, cpuMs);
        if (recorder.Recording() && !recordTo) {
            auto* dl = ImGui::GetForegroundDrawList();
            if (std::fmod(elapsed, 1.0f) < 0.6f) dl->AddCircleFilled({30, (float)h - 30}, 8, IM_COL32(230, 40, 40, 255));
            dl->AddText(hud.text, 17.0f, {46, (float)h - 40}, IM_COL32(255, 255, 255, 200), "REC");
        }
        if (toastTime > 0.0f) {
            toastTime -= dt;
            ImGui::GetForegroundDrawList()->AddText(hud.text, 17.0f, {20, 120}, IM_COL32(255, 255, 255, (int)(230 * std::min(1.0f, toastTime))), toast.c_str());
        }
        auto menuAction = [&](const Scene::MenuButton& btn) {
            switch (btn.action) {
                case 0: inTitle = false; paused = false; Input::SetCursorLocked(!headless); break;
                case 1: showSettings = true; break;
                case 2: window.Close(); break;
                case 3: paused = false; inTitle = false; loadScene(currentScene); break;
                case 4: {
                    std::string path = std::filesystem::exists(btn.arg) ? btn.arg : AssetPath(btn.arg);
                    paused = false;
                    loadScene(path);
                    break;
                }
                case 5: scene.SaveGame(btn.arg.empty() ? "slot1" : btn.arg); break;   // stays in the menu, "Game saved" shows
                case 6:
                    if (scene.LoadGame(btn.arg.empty() ? "slot1" : btn.arg)) { paused = false; inTitle = false; Input::SetCursorLocked(!headless); }
                    break;
                default: break;
            }
        };
        if ((paused || inTitle || ownMenus) && !noHud && showSettings) {
            ImGui::GetBackgroundDrawList()->AddRectFilled({0, 0}, {(float)w, (float)h}, IM_COL32(0, 0, 0, 140));
            ImGui::SetNextWindowPos({w * 0.5f, h * 0.5f}, ImGuiCond_Always, {0.5f, 0.5f});
            float us = ImGui::GetStyle().FontScaleMain;
            ImGui::SetNextWindowSize({std::min(820.0f * us, w * 0.9f), std::min(640.0f * us, h * 0.92f)});
            ImGui::Begin("Settings", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove);
            ImGui::PushFont(hud.title, 30.0f);
            ImGui::TextColored({0.95f, 0.8f, 0.5f, 1}, "%s", GT("SETTINGS"));
            ImGui::PopFont();
            ImGui::Spacing();
            ImGui::BeginChild("##opts", {0, -48 * us});
            ui::SettingsMenu(&window, (simpleSettings ? ui::MenuSimple : 0) | (fixedCamera ? ui::MenuFixedCamera : 0));
            ImGui::EndChild();
            if (ImGui::Button(GT("Save settings"), {260 * us, 34 * us})) { SaveUserSettings(Renderer::Settings()); toast = GT("Settings saved"); toastTime = 2.0f; }
            ImGui::SameLine();
            if (ImGui::Button(GT("Back"), {-1, 34 * us}) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false)) showSettings = false;
            ImGui::End();
        } else if (inTitle && !noHud) {
            int pick = ui::GameMenu(scene, true, titleMenu, hud.text, hud.title, {0, 0}, {(float)w, (float)h}, dt, !headless);
            if (pick >= 0 && pick < (int)scene.menus.titleButtons.size()) menuAction(scene.menus.titleButtons[pick]);
        } else if (paused && !noHud) {
            int pick = ui::GameMenu(scene, false, pauseMenu, hud.text, hud.title, {0, 0}, {(float)w, (float)h}, dt, !headless);
            if (pick >= 0 && pick < (int)scene.menus.pauseButtons.size()) menuAction(scene.menus.pauseButtons[pick]);
        }
        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        if (drawn && recordHud && recorder.Recording() && recordTo) recorder.Capture(w, h);

        ++frameCount;
        if (headless && frameCount >= maxFrames) {
            if (screenshot) SaveScreenshot(screenshot, w, h);
            EMBER_INFO("Frames: %d | Memory: %.1f MB | Draw calls: %u | Instances: %u | Lamp shadows redrawn: %u", frameCount, ProcessMemoryMB(), Stats().drawCalls,
                       Renderer::LastStats().instances, Renderer::LastStats().shadowCascadesDrawn);
            break;
        }
        auto cpuEnd = std::chrono::steady_clock::now();   // CPU work done; SwapBuffers waits for the GPU / vsync
        window.SwapBuffers();
        fpsTimer += dt; ++frames;
        if (fpsTimer >= 0.5f) { fps = frames / fpsTimer; fpsTimer = 0.0f; frames = 0; }
        cpuMs = cpuMs * 0.9f + std::chrono::duration<float, std::milli>(cpuEnd - frameStart).count() * 0.1f;
        ui::RecordFrameTime(dt * 1000.0f);
        int limit = Renderer::Settings().fpsLimit;
        if (limit > 0 && !headless) std::this_thread::sleep_until(frameStart + std::chrono::microseconds(1000000 / limit));
    }
    if (recorder.Recording()) recorder.Stop();
    if (!headless) SaveUserSettings(Renderer::Settings());
    scene.Stop();
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    Audio::Shutdown();
    Renderer::Shutdown();
    Assets::Shutdown();
    return 0;
}
