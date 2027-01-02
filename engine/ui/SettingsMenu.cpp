#include "ember/ui/SettingsMenu.h"
#include "ember/Core.h"
#include "ember/Window.h"
#include "ember/GameText.h"

#include <imgui.h>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <string>
#include <vector>

namespace ember::ui {

// ------------------------------------------------------------------ helpers ---
static bool g_custom = false;   // set when any individual option changed (preset becomes Custom)
static bool g_fixedCamera = false;

static void Help(const char* tip) {
    if (tip && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
        ImGui::BeginTooltip();
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 26.0f);
        ImGui::TextUnformatted(GT(tip));
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}
static bool Begin(const char* id) {
    if (!ImGui::BeginTable(id, 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_PadOuterX)) return false;
    ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthStretch, 0.44f);
    ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch, 0.56f);
    return true;
}
static void Label(const char* name, const char* tip, bool enabled = true) {
    ImGui::TableNextRow();
    ImGui::TableSetColumnIndex(0);
    ImGui::AlignTextToFramePadding();
    if (enabled) ImGui::TextUnformatted(GT(name)); else ImGui::TextDisabled("%s", GT(name));
    Help(tip);
    ImGui::TableSetColumnIndex(1);
    ImGui::SetNextItemWidth(-FLT_MIN);
}
static void Section(const char* title) {
    ImGui::TableNextRow();
    ImGui::TableSetColumnIndex(0);
    ImGui::Spacing();
    ImGui::TextColored(ImVec4(0.95f, 0.72f, 0.38f, 1.0f), "%s", GT(title));
}
static bool Check(const char* name, bool& v, const char* tip = nullptr) {
    Label(name, tip);
    ImGui::PushID(name);
    bool c = ImGui::Checkbox(GT(v ? "On" : "Off"), &v);
    ImGui::PopID();
    Help(tip);
    if (c) g_custom = true;
    return c;
}
static bool Slider(const char* name, float& v, float lo, float hi, const char* fmt, const char* tip = nullptr, bool enabled = true) {
    Label(name, tip, enabled);
    ImGui::BeginDisabled(!enabled);
    ImGui::PushID(name);
    bool c = ImGui::SliderFloat("##v", &v, lo, hi, fmt);
    ImGui::PopID();
    ImGui::EndDisabled();
    Help(tip);
    if (c) g_custom = true;
    return c;
}
static bool SliderI(const char* name, int& v, int lo, int hi, const char* fmt, const char* tip = nullptr, bool enabled = true) {
    Label(name, tip, enabled);
    ImGui::BeginDisabled(!enabled);
    ImGui::PushID(name);
    bool c = ImGui::SliderInt("##v", &v, lo, hi, fmt);
    ImGui::PopID();
    ImGui::EndDisabled();
    Help(tip);
    if (c) g_custom = true;
    return c;
}
static bool Choice(const char* name, int& v, const char* const* items, int count, const char* tip = nullptr, bool enabled = true) {
    Label(name, tip, enabled);
    ImGui::BeginDisabled(!enabled);
    ImGui::PushID(name);
    std::vector<const char*> shown(items, items + count);   // in the game's language
    for (auto& t : shown) t = GT(t);
    bool c = ImGui::Combo("##v", &v, shown.data(), count);
    ImGui::PopID();
    ImGui::EndDisabled();
    Help(tip);
    if (c) g_custom = true;
    return c;
}

// --------------------------------------------------------------- GPU guess ---
int RecommendedPreset() {
    std::string g = GpuName();
    std::transform(g.begin(), g.end(), g.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    auto has = [&](const char* k) { return g.find(k) != std::string::npos; };
    if (g.empty() || has("llvmpipe") || has("software") || has("swiftshader")) return 0;
    if (has("intel") || has("uhd") || has("iris") || has("adreno") || has("mali") || has("apple m1")) return has("arc") ? 2 : 1;
    if (has("radeon(tm) graphics") || has("vega") || has("radeon graphics")) return 1;   // AMD integrated
    if (has("rtx 40") || has("rtx 50") || has("rtx 3060") || has("rtx 3070") || has("rtx 3080") || has("rtx 3090") ||
        has("rx 6700") || has("rx 6800") || has("rx 6900") || has("rx 7")) return 3;
    return 2;
}

// ------------------------------------------------------------------ display ---
void ApplyDisplay(Window& window, const GraphicsSettings& s) {
    window.SetDisplayMode(s.displayMode, s.resolutionW, s.resolutionH, s.refreshRate);
    window.SetVSync(s.vsync);
}

// ---------------------------------------------------------- frame history ---
static float g_frames[180] = {};
static int g_frameHead = 0;
void RecordFrameTime(float ms) { g_frames[g_frameHead] = ms; g_frameHead = (g_frameHead + 1) % 180; }

static void PresetRow(GraphicsSettings& s) {
    static const char* presets[] = {"Low  (1 GB RAM / integrated GPU)", "Medium", "High", "Ultra", "Custom"};
    int p = s.preset;
    Label("Quality preset", "Sets every option below at once. Changing any single option switches to Custom.");
    ImGui::PushID("preset");
    const char* presetsT[5];
    for (int i = 0; i < 5; ++i) presetsT[i] = GT(presets[i]);
    if (ImGui::Combo("##v", &p, presetsT, 5) && p < 4) {
        GraphicsSettings keep = s;
        s = GraphicsSettings::Preset(p);
        // presets never touch display / personal preferences
        s.displayMode = keep.displayMode; s.resolutionW = keep.resolutionW; s.resolutionH = keep.resolutionH;
        s.refreshRate = keep.refreshRate; s.vsync = keep.vsync; s.fpsLimit = keep.fpsLimit; s.fov = keep.fov;
        s.brightness = keep.brightness; s.contrast = keep.contrast; s.saturation = keep.saturation;
        s.motionBlur = keep.motionBlur; s.filmGrain = keep.filmGrain; s.lensEffects = keep.lensEffects; s.chromaticAberration = keep.chromaticAberration;
        s.artStyle = keep.artStyle;
        Renderer::ApplySettings();
    }
    ImGui::PopID();
    static const char* names[] = {"Low", "Medium", "High", "Ultra"};
    int rec = RecommendedPreset();
    Label("", nullptr);
    ImGui::TextDisabled(GT("Recommended for %s: %s"), GpuName().empty() ? GT("this GPU") : GpuName().c_str(), GT(names[rec]));
    if (s.preset != rec) {
        ImGui::SameLine();
        if (ImGui::SmallButton(GT("Use"))) {
            GraphicsSettings keep = s;
            s = GraphicsSettings::Preset(rec);
            s.displayMode = keep.displayMode; s.resolutionW = keep.resolutionW; s.resolutionH = keep.resolutionH;
            s.refreshRate = keep.refreshRate; s.vsync = keep.vsync; s.fpsLimit = keep.fpsLimit; s.fov = keep.fov;
            Renderer::ApplySettings();
        }
    }
}

// --------------------------------------------------------------------- tabs ---
static bool TabDisplay(Window* window, GraphicsSettings& s) {
    bool changed = false;
    static GraphicsSettings pending;
    static bool editing = false;
    if (!editing) { pending = s; editing = true; }
    if (!Begin("display")) return false;
    Section("Screen");
    static const char* modes[] = {"Windowed", "Borderless fullscreen", "Fullscreen (exclusive)"};
    Choice("Display mode", pending.displayMode, modes, 3,
           "Borderless: instant alt-tab, uses your desktop resolution.\nFullscreen: can change the monitor resolution and refresh rate.");
    // resolution list
    std::vector<VideoMode> list = Window::VideoModes();
    VideoMode desk = Window::DesktopMode();
    if (list.empty()) list.push_back(desk);
    std::vector<std::string> labels;
    std::vector<VideoMode> sizes;
    for (auto& m : list) {
        bool dup = false;
        for (auto& z : sizes) if (z.width == m.width && z.height == m.height) dup = true;
        if (!dup) { sizes.push_back(m); labels.push_back(std::to_string(m.width) + " x " + std::to_string(m.height)); }
    }
    int cur = 0;
    int rw = pending.resolutionW > 0 ? pending.resolutionW : desk.width, rh = pending.resolutionH > 0 ? pending.resolutionH : desk.height;
    if (pending.displayMode == 0 && window && pending.resolutionW <= 0) { rw = window->Width(); rh = window->Height(); }
    for (size_t i = 0; i < sizes.size(); ++i) if (sizes[i].width == rw && sizes[i].height == rh) cur = (int)i;
    Label("Resolution", "Size of the window or the monitor mode. For sharper images without changing the monitor, raise Render Scale instead.",
          pending.displayMode != 1);
    ImGui::BeginDisabled(pending.displayMode == 1);
    if (ImGui::BeginCombo("##res", pending.displayMode == 1 ? (std::to_string(desk.width) + " x " + std::to_string(desk.height) + "  (desktop)").c_str()
                                                             : labels[std::min<size_t>(cur, labels.size() - 1)].c_str())) {
        for (size_t i = 0; i < sizes.size(); ++i)
            if (ImGui::Selectable(labels[i].c_str(), (int)i == cur)) { pending.resolutionW = sizes[i].width; pending.resolutionH = sizes[i].height; }
        ImGui::EndCombo();
    }
    ImGui::EndDisabled();
    if (pending.displayMode == 2) {
        std::vector<int> rates;
        for (auto& m : list) if (m.width == rw && m.height == rh && std::find(rates.begin(), rates.end(), m.refreshRate) == rates.end()) rates.push_back(m.refreshRate);
        Label("Refresh rate", "Higher refresh rates feel smoother if the game reaches that many FPS.");
        std::string curHz = pending.refreshRate > 0 ? std::to_string(pending.refreshRate) + " Hz" : GT("Highest");
        if (ImGui::BeginCombo("##hz", curHz.c_str())) {
            if (ImGui::Selectable(GT("Highest"), pending.refreshRate == 0)) pending.refreshRate = 0;
            for (int r : rates) if (ImGui::Selectable((std::to_string(r) + " Hz").c_str(), r == pending.refreshRate)) pending.refreshRate = r;
            ImGui::EndCombo();
        }
    }
    bool dirty = pending.displayMode != s.displayMode || pending.resolutionW != s.resolutionW || pending.resolutionH != s.resolutionH ||
                 pending.refreshRate != s.refreshRate;
    Label("", nullptr);
    ImGui::BeginDisabled(!dirty || !window);
    if (ImGui::Button(GT("Apply"), {110, 0})) {
        s.displayMode = pending.displayMode; s.resolutionW = pending.resolutionW; s.resolutionH = pending.resolutionH;
        s.refreshRate = pending.refreshRate;
        if (window) ApplyDisplay(*window, s);
        changed = true;
    }
    ImGui::SameLine();
    if (ImGui::Button(GT("Revert"), {110, 0})) pending = s;
    ImGui::EndDisabled();

    Section("Language");
    {
        static const char* langs[] = {"As the game says", "English", "Español"};
        int li = s.language == "en" ? 1 : s.language == "es" ? 2 : 0;
        if (Choice("Language", li, langs, 3, "The language of menus, messages and the HUD.")) { s.language = li == 1 ? "en" : li == 2 ? "es" : ""; changed = true; }
    }
    Section("Frame rate");
    Label("VSync", "Syncs frames with the monitor: no tearing, FPS capped at the refresh rate.");
    if (ImGui::Checkbox((std::string(GT(s.vsync ? "On" : "Off")) + "##vs").c_str(), &s.vsync)) { if (window) window->SetVSync(s.vsync); changed = true; }
    pending.vsync = s.vsync;
    static const int limits[] = {0, 30, 60, 75, 90, 120, 144, 165, 240, 360};
    static const char* limitNames[] = {"Unlimited", "30", "60", "75", "90", "120", "144", "165", "240", "360"};
    int li = 0;
    for (int i = 0; i < 10; ++i) if (limits[i] == s.fpsLimit) li = i;
    Label("FPS limit", "Caps the frame rate to save power and keep the fans quiet.");
    const char* limitT[10];
    for (int i = 0; i < 10; ++i) limitT[i] = GT(limitNames[i]);
    if (ImGui::Combo("##fps", &li, limitT, 10)) { s.fpsLimit = limits[li]; changed = true; }

    Section("Picture");
    float fov = s.fov > 1.0f ? s.fov : 0.0f;
    if (!g_fixedCamera) Label("Field of view", "0 keeps the game's own camera. Wider = see more, objects look smaller.");
    if (!g_fixedCamera && ImGui::SliderFloat("##fov", &fov, 0.0f, 110.0f, fov < 1.0f ? GT("Game default") : "%.0f deg")) { s.fov = fov < 40.0f ? (fov < 20.0f ? 0.0f : 40.0f) : fov; changed = true; }
    changed |= Slider("Brightness", s.brightness, 0.5f, 2.0f, "%.2f", "Exposure of the final image.");
    changed |= Slider("Contrast", s.contrast, 0.7f, 1.4f, "%.2f");
    changed |= Slider("Color saturation", s.saturation, 0.0f, 1.6f, "%.2f");
    ImGui::EndTable();
    return changed;
}

static bool TabQuality(GraphicsSettings& s) {
    bool changed = false;
    if (!Begin("quality")) return false;
    Section("Preset");
    PresetRow(s);
    Section("Resolution");
    int pct = (int)std::lround(s.renderScale * 100.0f);
    Label("Render scale", "Internal resolution. Below 100% = more FPS (TAA rebuilds detail).\nAbove 100% = supersampling: sharper, much slower.");
    char fmt[64];
    int ow = 0, oh = 0;
    {
        ImGuiIO& io = ImGui::GetIO();
        ow = (int)(io.DisplaySize.x * io.DisplayFramebufferScale.x);
        oh = (int)(io.DisplaySize.y * io.DisplayFramebufferScale.y);
    }
    std::snprintf(fmt, sizeof(fmt), "%%d%%%%  (%dx%d)", (int)(ow * s.renderScale), (int)(oh * s.renderScale));
    if (ImGui::SliderInt("##scale", &pct, 25, 200, fmt)) { s.renderScale = pct / 100.0f; changed = g_custom = true; }
    static const char* aa[] = {"Off", "FXAA (fast)", "TAA (best, temporal upscaling)"};
    int aaIdx = s.taa ? 2 : s.fxaa ? 1 : 0;
    if (Choice("Anti-aliasing", aaIdx, aa, 3, "TAA smooths edges and shimmering grass using previous frames. It is also the upscaler that makes Render Scale below 100% look sharp.")) {
        s.taa = aaIdx == 2; s.fxaa = aaIdx == 1; changed = true;
    }
    static const char* ups[] = {"Bilinear", "Sharpened (FSR-style CAS)", "Nearest (pixel art)"};
    changed |= Choice("Upscaling filter", s.upscaler, ups, 3, "How the internal image is stretched to your screen.");
    changed |= Slider("Sharpening", s.sharpness, 0.0f, 1.0f, "%.2f", "Contrast-adaptive sharpening (works with the Sharpened filter).", s.upscaler == 1);
    changed |= Check("Dynamic resolution", s.dynamicResolution,
                     "Lowers the render scale by itself when the game gets heavy and raises it again when there is room, to hold the FPS target.");
    changed |= SliderI("FPS target", s.dynamicTarget, 30, 144, "%d", "Frame rate the dynamic resolution tries to hold.", s.dynamicResolution);
    static const char* af[] = {"Bilinear", "2x", "4x", "8x", "16x"};
    int afIdx = s.anisotropy >= 16 ? 4 : s.anisotropy >= 8 ? 3 : s.anisotropy >= 4 ? 2 : s.anisotropy >= 2 ? 1 : 0;
    if (Choice("Texture filtering", afIdx, af, 5, "Anisotropic filtering keeps ground textures sharp at grazing angles. Almost free on dedicated GPUs.")) {
        s.anisotropy = afIdx == 0 ? 1 : 1 << afIdx; changed = true;
    }
    ImGui::EndTable();
    return changed;
}

static bool TabLighting(GraphicsSettings& s) {
    bool changed = false;
    if (!Begin("lighting")) return false;
    Section("Shadows");
    changed |= Check("Shadows", s.shadows);
    int res = s.shadowResolution <= 512 ? 0 : s.shadowResolution <= 1024 ? 1 : s.shadowResolution <= 2048 ? 2 : 3;
    static const char* sq[] = {"Low (512)", "Medium (1024)", "High (2048)", "Ultra (4096)"};
    if (Choice("Shadow quality", res, sq, 4, "Resolution of each shadow cascade. Ultra uses a lot of video memory.", s.shadows)) { s.shadowResolution = 512 << res; changed = true; }
    changed |= SliderI("Shadow cascades", s.shadowCascades, 1, 4, "%d", "More cascades = sharp shadows both near and far.", s.shadows);
    changed |= Slider("Shadow distance", s.shadowDistance, 0.3f, 2.0f, "%.1fx", "How far shadows are drawn (relative to the scene setting).", s.shadows);
    changed |= Check("Soft shadows", s.softShadows, "Filtered shadow edges.");
    changed |= Check("Shadow caching", s.shadowCache, "Far shadow cascades refresh every 2nd/4th frame. Big FPS gain, invisible in practice.");
    Section("Ambient light");
    static const char* ao[] = {"Off", "Low", "Medium", "High", "Ultra"};
    int aoIdx = s.ssao ? s.aoQuality + 1 : 0;
    if (Choice("Ambient occlusion (SSAO)", aoIdx, ao, 5, "Soft contact darkening in corners, under rocks and between grass.")) {
        s.ssao = aoIdx > 0; if (aoIdx > 0) s.aoQuality = aoIdx - 1; changed = true;
    }
    changed |= Slider("Foliage translucency", s.foliageTranslucency, 0.0f, 2.0f, "%.2f", "Sunlight shining through leaves and grass blades.");
    ImGui::EndTable();
    if (changed) Renderer::ApplySettings();
    return changed;
}

static bool TabRayTracing(GraphicsSettings& s) {
    bool changed = false;
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextDisabled("%s", GT("The real-time effects trace rays through the depth buffer on any GPU (screen-space ray tracing). Photo mode "
                        "traces real rays through the whole scene (slow, for still pictures and offline videos). "
                        "Hardware RT cores and DLSS need DirectX 12 / Vulkan, which Ember does not use."));
    ImGui::PopTextWrapPos();
    if (!Begin("rt")) return false;
    Section("Real-time");
    static const char* refl[] = {"Sky only", "Water", "Water + wet & glossy surfaces"};
    int ri = s.ssr ? (s.ssrSurfaces ? 2 : 1) : 0;
    if (Choice("Reflections", ri, refl, 3, "Screen-space ray-traced reflections.")) { s.ssr = ri > 0; s.ssrSurfaces = ri == 2; changed = true; }
    changed |= Check("Global illumination (SSGI)", s.ssgi, "Light bounces once off nearby surfaces: sunlit grass tints the stones green. Costs ~1-3 ms.");
    changed |= Check("Contact shadows", s.contactShadows, "Short ray-marched shadows for small details the shadow map misses.");
    Section("Photo mode (path tracing)");
    changed |= SliderI("Light bounces", s.ptBounces, 1, 8, "%d",
                       "Photo mode (P in games, camera button in the editor) traces real rays through the whole scene: "
                       "exact soft shadows, light bouncing between surfaces, sky light. More bounces = brighter interiors, slower.");
    changed |= SliderI("Picture quality (samples)", s.ptMaxSamples, 16, 4096, "%d",
                       "The picture keeps getting cleaner until this many samples per pixel. 256 is fine for previews, 1024+ for wallpapers.");
    ImGui::EndTable();
    return changed;
}

static bool TabEffects(GraphicsSettings& s) {
    bool changed = false;
    if (!Begin("effects")) return false;
    Section("Light");
    changed |= Check("Bloom", s.bloom, "Glow around bright light.");
    changed |= Slider("Bloom intensity", s.bloomIntensity, 0.0f, 2.0f, "%.2f", nullptr, s.bloom);
    changed |= Check("Light shafts", s.godRays, "God rays from the sun through trees.");
    changed |= Slider("Light shaft intensity", s.godRaysIntensity, 0.0f, 2.0f, "%.2f", nullptr, s.godRays);
    Section("Camera");
    if (!g_fixedCamera) {
    changed |= Check("Depth of field", s.dof, "Background/foreground blur used by cinematic cameras and cameras with an aperture.");
    static const char* dq[] = {"Low (22 samples)", "High (43 samples)", "Ultra (71 samples)"};
    changed |= Choice("Depth of field quality", s.dofQuality, dq, 3, nullptr, s.dof);
    }
    changed |= Check("Motion blur", s.motionBlur, "Blur when the camera turns fast. Nearby objects stay sharp.");
    changed |= Slider("Motion blur strength", s.motionBlurStrength, 0.0f, 1.5f, "%.2f", nullptr, s.motionBlur);
    changed |= Slider("Film grain", s.filmGrain, 0.0f, 1.0f, "%.2f");
    changed |= Check("Lens effects", s.lensEffects, "Rain drops, frost, heat shimmer and dust on the camera when the weather calls for it.");
    changed |= Slider("Chromatic aberration", s.chromaticAberration, 0.0f, 1.0f, "%.2f", "Lens colour fringing toward the screen corners.");
    changed |= Slider("Vignette", s.vignette, 0.0f, 2.0f, "%.2f", "Darker screen corners (relative to the scene setting).");
    {   // art style: the game's own or one the player likes
        static std::vector<const char*> styles;
        if (styles.empty()) { styles.push_back("As the game looks"); for (auto* n : ArtStyleNames()) styles.push_back(n); }   // Choice translates them
        int v = s.artStyle + 1;
        if (Choice("Art style", v, styles.data(), (int)styles.size(), "Draws the game as pixel art, retro, cartoon, comic, sketch... "
                                                                     "Only changes how it looks.")) { s.artStyle = v - 1; changed = true; }
    }
    ImGui::EndTable();
    return changed;
}

static bool TabWorld(GraphicsSettings& s) {
    bool changed = false;
    if (!Begin("world")) return false;
    Section("Vegetation");
    changed |= Slider("Grass density", s.grassDensity, 0.0f, 3.0f, "%.2f", "0 disables grass. One of the most expensive options.");
    changed |= Slider("Grass distance", s.grassDistance, 10.0f, 150.0f, "%.0f m");
    Section("Detail");
    changed |= Slider("Draw distance", s.drawDistance, 50.0f, 1500.0f, "%.0f m", "Objects further than this are not drawn.");
    changed |= Slider("Horizon distance", s.viewDistance, 0.0f, 12000.0f, s.viewDistance < 1.0f ? GT("Off") : "%.0f m",
                      "Low-detail landscape out to the horizon (mountains far away). Very cheap.");
    changed |= Slider("Level of detail", s.lodBias, 0.3f, 3.0f, "%.2f", "Higher = detailed models stay longer as they move away.");
    static const char* cq[] = {"Flat (fastest)", "Volumetric - low", "Volumetric - medium", "Volumetric - high", "Volumetric - ultra"};
    changed |= Choice("Clouds", s.cloudQuality, cq, 5, "Volumetric clouds are real 3D clouds lit by the sun, moved by the wind and casting shadows on the ground. "
                                                       "They use almost no video memory (2 MB).");
    static const char* tq[] = {"Full", "Half (saves video memory)", "Quarter (2 GB GPUs)"};
    changed |= Choice("Texture quality", s.textureQuality, tq, 3, "Smaller textures for GPUs with little video memory. Applies to the next level you load.");
    changed |= Slider("Particles", s.particleDensity, 0.0f, 2.0f, "%.2f", "Amount of smoke, fire, dust, leaves, fireflies...");
    ImGui::EndTable();
    return changed;
}

// ------------------------------------------------------------------ controls ---
void ApplyControls(const GraphicsSettings& s) {
    Input::SetMouseOptions(s.mouseSpeed, s.invertMouseY);
    auto& g = Input::Gamepad();
    g.enabled = s.gamepad;
    g.lookSpeed = s.padLookSpeed;
    g.invertY = s.padInvertY;
    if ((int)s.padKeys.size() == Input::kPadButtons) std::copy(s.padKeys.begin(), s.padKeys.end(), Input::GamepadKeys());
    else Input::DefaultGamepadKeys();
}

// keys a gamepad button can press
static const std::pair<int, const char*> kPadTargets[] = {
    {-1, "Nothing"}, {-2, "Mouse Left"}, {-3, "Mouse Right"}, {Key::Space, "Space"}, {Key::Enter, "Enter"}, {Key::Escape, "Esc"},
    {Key::Tab, "Tab"}, {Key::LeftShift, "Shift"}, {Key::LeftControl, "Ctrl"}, {Key::E, "E"}, {Key::Q, "Q"}, {Key::R, "R"},
    {Key::F, "F"}, {Key::C, "C"}, {Key::G, "G"}, {Key::T, "T"}, {Key::I, "I"}, {Key::J, "J"}, {Key::M, "M"}, {Key::P, "P"},
    {Key::D1, "1"}, {Key::D2, "2"}, {Key::D3, "3"}, {Key::D4, "4"}, {Key::D5, "5"}, {Key::Up, "Up"}, {Key::Down, "Down"},
    {Key::Left, "Left"}, {Key::Right, "Right"}};

static bool TabSound(GraphicsSettings& s) {
    bool changed = false;
    if (!Begin("sound")) return false;
    Section("Volume");
    float pct[4] = {s.masterVolume * 100.0f, s.musicVolume * 100.0f, s.effectsVolume * 100.0f, s.ambienceVolume * 100.0f};
    const char* names[4] = {"Everything", "Music", "Effects", "Ambience"};
    const char* tips[4] = {"All the sound of the game.", "The songs.", "Steps, hits, voices, things you use.", "Wind, water, birds, rain: the world around you."};
    for (int i = 0; i < 4; ++i)
        if (Slider(names[i], pct[i], 0.0f, 100.0f, "%.0f%%", tips[i])) changed = true;
    s.masterVolume = pct[0] / 100.0f; s.musicVolume = pct[1] / 100.0f; s.effectsVolume = pct[2] / 100.0f; s.ambienceVolume = pct[3] / 100.0f;
    ImGui::EndTable();
    return changed;
}

static bool TabControls(GraphicsSettings& s) {
    bool changed = false;
    if (!Begin("controls")) return false;
    Section("Mouse");
    changed |= Slider("Look speed", s.mouseSpeed, 0.2f, 3.0f, "%.2fx", "How fast the camera turns with the mouse.");
    changed |= Check("Invert up / down", s.invertMouseY);
    Section("Gamepad");
    changed |= Check("Use a gamepad", s.gamepad, "Xbox, PlayStation, Switch Pro and most other controllers.");
    Label("Connected", nullptr);
    if (Input::GamepadConnected()) ImGui::TextUnformatted(Input::GamepadName());
    else ImGui::TextDisabled("%s", GT("None"));
    changed |= Slider("Stick look speed", s.padLookSpeed, 0.2f, 3.0f, "%.2fx", "How fast the right stick turns the camera.");
    changed |= Check("Invert stick up / down", s.padInvertY);
    ImGui::EndTable();
    ImGui::SeparatorText(GT("Gamepad buttons"));
    ImGui::TextDisabled("%s", GT("Left stick: move. Right stick: look. RT / LT: left / right mouse button. Each button presses a key:"));
    int* keys = Input::GamepadKeys();
    if (ImGui::BeginTable("padkeys", 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_PadOuterX)) {
        for (int b = 0; b < Input::kPadButtons; ++b) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(GT(Input::PadButtonName(b)));
            ImGui::TableSetColumnIndex(1);
            ImGui::SetNextItemWidth(-FLT_MIN);
            const char* now = "?";
            for (auto& [k, n] : kPadTargets) if (k == keys[b]) now = n;
            ImGui::PushID(b);
            if (ImGui::BeginCombo("##k", GT(now))) {
                for (auto& [k, n] : kPadTargets)
                    if (ImGui::Selectable(GT(n), k == keys[b])) {
                        keys[b] = k;
                        s.padKeys.assign(keys, keys + Input::kPadButtons);
                        changed = true;
                    }
                ImGui::EndCombo();
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (ImGui::Button(GT("Default buttons"))) { Input::DefaultGamepadKeys(); s.padKeys.clear(); changed = true; }
    if (changed) ApplyControls(s);
    return changed;
}

static void TabPerformance() {
    const RenderStats& st = Renderer::LastStats();
    ImGui::Text("GPU: %s", GpuName().c_str());
    ImGui::Text(GT("RAM used: %.0f MB"), ProcessMemoryMB());
    float avg = 0.0f, worst = 0.0f;
    for (float f : g_frames) { avg += f; worst = std::max(worst, f); }
    avg /= 180.0f;
    ImGui::Text("Frame: %.2f ms avg (%.0f FPS), worst %.1f ms", avg, avg > 0 ? 1000.0f / avg : 0.0f, worst);
    char overlay[32];
    std::snprintf(overlay, sizeof(overlay), "%.1f ms", avg);
    ImGui::PlotLines("##frames", g_frames, 180, g_frameHead, overlay, 0.0f, std::max(33.3f, worst * 1.1f), ImVec2(-1, 70));
    ImGui::SeparatorText(GT("GPU time per pass"));
    if (!st.gpuTimers) { ImGui::TextDisabled("%s", GT("GPU timers are not available on this driver.")); return; }
    for (int i = 0; i < GP_Count; ++i) {
        if (st.gpuMs[i] < 0.01f) continue;
        ImGui::Text("%-22s %6.2f ms", RenderStats::PassName(i), st.gpuMs[i]);
        ImGui::SameLine(300);
        ImGui::ProgressBar(std::min(1.0f, st.gpuMs[i] / 16.6f), ImVec2(-1, 0), "");
    }
    ImGui::Text("%-22s %6.2f ms", "Total GPU", st.gpuTotalMs);
    ImGui::TextDisabled("%s", GT("Bars are relative to 16.6 ms (60 FPS). Hover any option to see what it does."));
    ImGui::Text("Instances %u  |  batches %u  |  shadow cascades redrawn %u", st.instances, st.batches, st.shadowCascadesDrawn);
}

static std::string g_pickTab;   // SelectSettingsTab
void SelectSettingsTab(const char* name) { g_pickTab = name ? name : ""; }
static ImGuiTabItemFlags Pick(const char* name) {
    if (g_pickTab != name) return 0;
    g_pickTab.clear();
    return ImGuiTabItemFlags_SetSelected;
}

bool SettingsMenu(Window* window, int flags) {
    g_fixedCamera = flags & MenuFixedCamera;
    GraphicsSettings& s = Renderer::Settings();
    GraphicsSettings before = s;
    g_custom = false;
    bool changed = false;
    if (ImGui::BeginTabBar("##options")) {
        if (!(flags & MenuNoDisplay) && ImGui::BeginTabItem(GT("Display"), nullptr, Pick("Display"))) { g_custom = false; changed |= TabDisplay(window, s); g_custom = false; ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem(GT("Quality"), nullptr, Pick("Quality"))) { changed |= TabQuality(s); ImGui::EndTabItem(); }
        if (!(flags & MenuSimple) && ImGui::BeginTabItem(GT("Lighting"), nullptr, Pick("Lighting"))) { changed |= TabLighting(s); ImGui::EndTabItem(); }
        if (!(flags & MenuSimple) && ImGui::BeginTabItem(GT("Ray tracing"), nullptr, Pick("Ray tracing"))) { changed |= TabRayTracing(s); ImGui::EndTabItem(); }
        if (!(flags & MenuSimple) && ImGui::BeginTabItem(GT("Effects"), nullptr, Pick("Effects"))) { changed |= TabEffects(s); ImGui::EndTabItem(); }
        if (!(flags & MenuSimple) && ImGui::BeginTabItem(GT("World"), nullptr, Pick("World"))) { changed |= TabWorld(s); ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem(GT("Sound"), nullptr, Pick("Sound"))) { changed |= TabSound(s); ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem(GT("Controls"), nullptr, Pick("Controls"))) { g_custom = false; changed |= TabControls(s); g_custom = false; ImGui::EndTabItem(); }
        if (!(flags & (MenuNoPerformance | MenuSimple)) && ImGui::BeginTabItem(GT("Performance"), nullptr, Pick("Performance"))) { TabPerformance(); ImGui::EndTabItem(); }
        ImGui::EndTabBar();
    }
    if (g_custom) s.preset = 4;
    if (changed || g_custom) Renderer::ApplySettings();
    (void)before;
    return changed || g_custom;
}

// ------------------------------------------------------------------ overlay ---
void PerformanceOverlay(int mode, float fps, float cpuMs) {
    if (mode <= 0) return;
    const RenderStats& st = Renderer::LastStats();
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - 12, 12), ImGuiCond_Always, ImVec2(1, 0));
    ImGui::SetNextWindowBgAlpha(0.55f);
    ImGuiWindowFlags wf = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
                          ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs;
    if (ImGui::Begin("##perf", nullptr, wf)) {
        ImVec4 col = fps >= 55 ? ImVec4(0.5f, 1, 0.5f, 1) : fps >= 30 ? ImVec4(1, 0.85f, 0.4f, 1) : ImVec4(1, 0.45f, 0.4f, 1);
        ImGui::TextColored(col, "%.0f FPS", fps);
        ImGui::SameLine();
        ImGui::TextDisabled("%.1f ms  |  %.0f MB", fps > 0 ? 1000.0f / fps : 0.0f, ProcessMemoryMB());
        ImGui::TextDisabled("GPU: %s", GpuName().c_str());
        if (mode >= 2) {
            ImGui::Separator();
            ImGui::Text("CPU %.2f ms   GPU %.2f ms", cpuMs, st.gpuTotalMs);
            if (st.gpuTimers) {
                for (int i = 0; i < GP_Count; ++i)
                    if (st.gpuMs[i] >= 0.05f) ImGui::Text("  %-20s %5.2f", RenderStats::PassName(i), st.gpuMs[i]);
            }
            ImGui::TextDisabled("F3: cycle overlay");
        }
    }
    ImGui::End();
}

} // namespace ember::ui
