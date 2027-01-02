#include <algorithm>
#include "ember/Window.h"
#include "ember/Core.h"
#include "ember/Graphics.h"

#include <glad/gl.h>
#include <GLFW/glfw3.h>
#include <array>
#include <cmath>
#include <string>
#include <cstdlib>

namespace ember {

static int g_windowCount = 0;

Window::Window(const WindowConfig& cfg) {
    if (g_windowCount++ == 0) {
        glfwSetErrorCallback([](int code, const char* msg) { EMBER_ERROR("GLFW %d: %s", code, msg); });
        if (!glfwInit()) { EMBER_ERROR("Failed to initialise GLFW"); std::exit(1); }
    }
#ifdef EMBER_GLES   // the phone renderer on a PC, to test it
    glfwWindowHint(GLFW_CLIENT_API, GLFW_OPENGL_ES_API);
    glfwWindowHint(GLFW_CONTEXT_CREATION_API, GLFW_EGL_CONTEXT_API);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);
#else
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#endif
#ifdef __APPLE__
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
#endif
    glfwWindowHint(GLFW_MAXIMIZED, cfg.maximized ? GLFW_TRUE : GLFW_FALSE);
    m_window = glfwCreateWindow(cfg.width, cfg.height, cfg.title.c_str(), nullptr, nullptr);
    if (!m_window) { EMBER_ERROR("Failed to create window (OpenGL 3.3 required)"); std::exit(1); }
    glfwMakeContextCurrent(m_window);
    if (!gladLoadGL(glfwGetProcAddress)) { EMBER_ERROR("Failed to load OpenGL"); std::exit(1); }
    SetVSync(cfg.vsync);
    SetGpuReady(true);
    SetGpuName((const char*)glGetString(GL_RENDERER));
    EMBER_INFO("OpenGL %s | %s", (const char*)glGetString(GL_VERSION), (const char*)glGetString(GL_RENDERER));
    Input::Attach(this);
}

Window::~Window() {
    glfwDestroyWindow(m_window);
    if (--g_windowCount == 0) glfwTerminate();
}

bool Window::ShouldClose() const { return glfwWindowShouldClose(m_window); }
void Window::Close() { glfwSetWindowShouldClose(m_window, GLFW_TRUE); }
void Window::PollEvents() { glfwPollEvents(); }
void Window::SwapBuffers() { glfwSwapBuffers(m_window); }
void Window::SetTitle(const std::string& t) { glfwSetWindowTitle(m_window, t.c_str()); }
void Window::SetVSync(bool on) { glfwSwapInterval(on ? 1 : 0); }
void Window::SetFullscreen(bool on) { SetDisplayMode(on ? 1 : 0); }

void Window::SetDisplayMode(int mode, int w, int h, int hz) {
    GLFWmonitor* mon = glfwGetPrimaryMonitor();
    const GLFWvidmode* desk = mon ? glfwGetVideoMode(mon) : nullptr;
    if (m_mode == 0 && mode != 0) {   // remember the window to come back to
        glfwGetWindowPos(m_window, &m_savedX, &m_savedY);
        glfwGetWindowSize(m_window, &m_savedW, &m_savedH);
    }
    if (mode == 0 || !desk) {
        int ww = w > 0 ? w : m_savedW, hh = h > 0 ? h : m_savedH;
        if (desk) { ww = std::min(ww, desk->width); hh = std::min(hh, desk->height); }
        int x = m_savedX, y = m_savedY;
        if (m_mode != 0 && desk) { x = (desk->width - ww) / 2; y = (desk->height - hh) / 2; }
        glfwSetWindowMonitor(m_window, nullptr, std::max(x, 0), std::max(y, 30), ww, hh, 0);
        m_savedW = ww; m_savedH = hh;
        m_mode = 0;
    } else if (mode == 1) {
        // "windowed fullscreen": same mode as the desktop, so GLFW does not switch resolutions
        glfwSetWindowMonitor(m_window, mon, 0, 0, desk->width, desk->height, desk->refreshRate);
        m_mode = 1;
    } else {
        int ww = w > 0 ? w : desk->width, hh = h > 0 ? h : desk->height;
        glfwSetWindowMonitor(m_window, mon, 0, 0, ww, hh, hz > 0 ? hz : GLFW_DONT_CARE);
        m_mode = 2;
    }
}

std::vector<VideoMode> Window::VideoModes() {
    std::vector<VideoMode> out;
    GLFWmonitor* mon = glfwGetPrimaryMonitor();
    if (!mon) return out;
    int n = 0;
    const GLFWvidmode* modes = glfwGetVideoModes(mon, &n);
    for (int i = 0; i < n; ++i) {
        if (modes[i].width < 800 || modes[i].height < 600) continue;
        bool dup = false;
        for (auto& m : out) if (m.width == modes[i].width && m.height == modes[i].height && m.refreshRate == modes[i].refreshRate) dup = true;
        if (!dup) out.push_back({modes[i].width, modes[i].height, modes[i].refreshRate});
    }
    std::sort(out.begin(), out.end(), [](const VideoMode& a, const VideoMode& b) {
        if (a.width != b.width) return a.width > b.width;
        if (a.height != b.height) return a.height > b.height;
        return a.refreshRate > b.refreshRate;
    });
    return out;
}

VideoMode Window::DesktopMode() {
    GLFWmonitor* mon = glfwGetPrimaryMonitor();
    const GLFWvidmode* d = mon ? glfwGetVideoMode(mon) : nullptr;
    return d ? VideoMode{d->width, d->height, d->refreshRate} : VideoMode{1920, 1080, 60};
}
int Window::Width() const { int w, h; glfwGetFramebufferSize(m_window, &w, &h); return w; }
int Window::Height() const { int w, h; glfwGetFramebufferSize(m_window, &w, &h); return h; }
float Window::Time() const { return (float)glfwGetTime(); }

// ---------------------------------------------------------------- Input -----
static GLFWwindow* g_input = nullptr;
static std::array<bool, GLFW_KEY_LAST + 1> g_keys{}, g_prevKeys{};
static std::array<bool, 8> g_mouse{}, g_prevMouse{};
static glm::vec2 g_mousePos{0}, g_prevMousePos{0};
static float g_scroll = 0.0f, g_scrollAccum = 0.0f;
static bool g_enabled = true;
static GLFWscrollfun g_prevScrollCb = nullptr;

void Input::Attach(Window* window) {
    g_input = window->Native();
    g_prevScrollCb = glfwSetScrollCallback(g_input, [](GLFWwindow* w, double x, double y) {
        g_scrollAccum += (float)y;
        if (g_prevScrollCb) g_prevScrollCb(w, x, y);
    });
}

static std::array<bool, GLFW_KEY_LAST + 1> g_simKeys{};
static std::array<bool, 8> g_simMouse{};
static bool g_simMoved = false;
static glm::vec2 g_simPos{0.0f};
void Input::Simulate(int key, bool down) { if (key >= 0 && key <= GLFW_KEY_LAST) g_simKeys[key] = down; }
void Input::SimulateMouse(int button, bool down) { if (button >= 0 && button < 8) g_simMouse[button] = down; }
void Input::SimulateMouseMove(glm::vec2 pos) { g_simMoved = true; g_simPos = pos; }

// ---- gamepad (3.6) ----
static Input::GamepadOptions g_padOptions;
static bool g_padConnected = false;
static std::string g_padName;
static std::array<bool, GLFW_GAMEPAD_BUTTON_LAST + 1> g_pad{}, g_prevPad{};
static glm::vec2 g_stick[2]{glm::vec2(0.0f), glm::vec2(0.0f)};
static glm::vec2 g_padLook{0.0f};
static double g_padTime = 0.0;
static float g_mouseSpeed = 1.0f;
static bool g_mouseInvert = false;
static const int kDefaultPadKeys[GLFW_GAMEPAD_BUTTON_LAST + 1] = {
    Key::Space,      // A / cross
    Key::Q,          // B / circle
    Key::E,          // X / square
    Key::F,          // Y / triangle
    Key::R,          // LB
    Key::D1,         // RB
    Key::M,          // Back
    Key::Escape,     // Start
    Key::J,          // Guide
    Key::LeftShift,  // L3
    Key::Tab,        // R3
    Key::Up, Key::Right, Key::Down, Key::Left,   // d-pad
};
static int g_padKeys[GLFW_GAMEPAD_BUTTON_LAST + 1] = {Key::Space, Key::Q, Key::E, Key::F, Key::R, Key::D1, Key::M, Key::Escape, Key::J,
                                                      Key::LeftShift, Key::Tab, Key::Up, Key::Right, Key::Down, Key::Left};
void Input::DefaultGamepadKeys() { std::copy(std::begin(kDefaultPadKeys), std::end(kDefaultPadKeys), g_padKeys); }
void Input::SetMouseOptions(float speed, bool invertY) { g_mouseSpeed = speed; g_mouseInvert = invertY; }
Input::GamepadOptions& Input::Gamepad() { return g_padOptions; }
bool Input::GamepadConnected() { return g_padConnected; }
const char* Input::GamepadName() { return g_padName.c_str(); }
bool Input::PadButton(int b) { return b >= 0 && b <= GLFW_GAMEPAD_BUTTON_LAST && g_pad[b]; }
bool Input::PadPressed(int b) { return PadButton(b) && !g_prevPad[b]; }
glm::vec2 Input::PadStick(int which) { return g_stick[which ? 1 : 0]; }
int* Input::GamepadKeys() { return g_padKeys; }
const char* Input::PadButtonName(int b) {
    static const char* names[] = {"A", "B", "X", "Y", "LB", "RB", "Back / Select", "Start", "Guide", "L3 (left stick)", "R3 (right stick)",
                                  "D-pad up", "D-pad right", "D-pad down", "D-pad left"};
    return b >= 0 && b <= GLFW_GAMEPAD_BUTTON_LAST ? names[b] : "";
}

static glm::vec2 Deadzone(float x, float y, float dz) {
    glm::vec2 v(x, -y);   // GLFW: y down
    float l = glm::length(v);
    if (l < dz) return glm::vec2(0.0f);
    return v / l * std::min(1.0f, (l - dz) / (1.0f - dz));
}

static void ReadGamepad() {
    g_prevPad = g_pad;
    g_pad = {};
    g_stick[0] = g_stick[1] = glm::vec2(0.0f);
    g_padLook = glm::vec2(0.0f);
    double now = glfwGetTime();
    float dt = (float)std::min(0.1, std::max(0.0, now - g_padTime));
    g_padTime = now;
    g_padConnected = false;
    if (!g_padOptions.enabled) return;
    for (int j = GLFW_JOYSTICK_1; j <= GLFW_JOYSTICK_LAST; ++j) {
        GLFWgamepadstate st;
        if (!glfwJoystickIsGamepad(j) || !glfwGetGamepadState(j, &st)) continue;
        g_padConnected = true;
        const char* n = glfwGetGamepadName(j);
        g_padName = n ? n : "Gamepad";
        for (int b = 0; b <= GLFW_GAMEPAD_BUTTON_LAST; ++b) g_pad[b] = st.buttons[b] == GLFW_PRESS;
        float dz = g_padOptions.deadzone;
        g_stick[0] = Deadzone(st.axes[GLFW_GAMEPAD_AXIS_LEFT_X], st.axes[GLFW_GAMEPAD_AXIS_LEFT_Y], dz);
        g_stick[1] = Deadzone(st.axes[GLFW_GAMEPAD_AXIS_RIGHT_X], st.axes[GLFW_GAMEPAD_AXIS_RIGHT_Y], dz);
        // buttons -> keys and mouse buttons
        for (int b = 0; b <= GLFW_GAMEPAD_BUTTON_LAST; ++b) {
            if (!g_pad[b]) continue;
            int k = g_padKeys[b];
            if (k >= 0 && k <= GLFW_KEY_LAST) g_keys[k] = true;
            else if (k == -2) g_mouse[0] = true;
            else if (k == -3) g_mouse[1] = true;
        }
        if (g_pad[GLFW_GAMEPAD_BUTTON_A]) g_keys[Key::Enter] = true;   // menus confirm with Enter or Space
        if (st.axes[GLFW_GAMEPAD_AXIS_RIGHT_TRIGGER] > 0.3f) g_mouse[0] = true;
        if (st.axes[GLFW_GAMEPAD_AXIS_LEFT_TRIGGER] > 0.3f) g_mouse[1] = true;
        // left stick -> WASD (analog values in AxisHorizontal / AxisVertical)
        glm::vec2 m = g_stick[0];
        if (m.y > 0.5f) g_keys[Key::W] = true;
        if (m.y < -0.5f) g_keys[Key::S] = true;
        if (m.x > 0.5f) g_keys[Key::D] = true;
        if (m.x < -0.5f) g_keys[Key::A] = true;
        // right stick -> mouse look (pixels; a curve gives fine aim near the centre)
        glm::vec2 r = g_stick[1];
        r *= glm::length(r);
        g_padLook = glm::vec2(r.x, g_padOptions.invertY ? r.y : -r.y) * 1100.0f * g_padOptions.lookSpeed * dt;
        break;
    }
}

// ---- touch screens (4.2) ----
struct TouchArea { int key; glm::vec2 lo, hi; bool toggle; };
struct TouchFinger { int id; glm::vec2 start, pos, seen; int key = -1; int role = 0; bool up = false, fresh = true, moved = false; };   // role: 0 look, 1 stick, 2 button, 3 pointer
static bool g_touch = false;
static std::vector<TouchArea> g_areas, g_nextAreas;
static std::vector<TouchFinger> g_fingers;
static std::vector<std::pair<int, int>> g_taps;   // key, frames left
static std::vector<int> g_switched;               // toggle buttons that are on
static glm::vec2 g_touchLook{0.0f};
static std::vector<int> g_touchKeys;
static bool g_pointerDown = false;
static bool g_lockedNow = false;

bool Input::TouchDevice() { return g_touch; }
void Input::SetTouchDevice(bool on) { g_touch = on; }
void Input::TouchZone(int key, glm::vec2 lo, glm::vec2 hi, bool toggle) { g_nextAreas.push_back({key, lo, hi, toggle}); }
int Input::TouchZonesLastFrame() { return (int)g_areas.size(); }
bool Input::TouchHeld(int key) { return std::find(g_touchKeys.begin(), g_touchKeys.end(), key) != g_touchKeys.end(); }
void Input::TapKey(int key) { g_taps.push_back({key, 3}); }
void Input::Finger(int id, int phase, glm::vec2 pos) {
    auto it = std::find_if(g_fingers.begin(), g_fingers.end(), [&](const TouchFinger& f) { return f.id == id && !f.up; });
    if (phase == 0) {
        if (it != g_fingers.end()) it->up = true;
        g_fingers.push_back({id, pos, pos, pos});
    } else if (it != g_fingers.end()) { it->pos = pos; if (phase == 2) it->up = true; }
}
static float StickRadius() { int w = 0, h = 0; Input::WindowSize(w, h); return h * 0.13f; }
bool Input::TouchStick(glm::vec2& base, glm::vec2& knob, float& radius) {
    for (auto& f : g_fingers) if (f.role == 1 && !f.fresh) { base = f.start; knob = f.pos; radius = StickRadius(); return true; }
    return false;
}
static void HoldKey(int k) {
    g_touchKeys.push_back(k);
    if (k == -2) g_mouse[0] = true;
    else if (k == -3) g_mouse[1] = true;
    else if (k >= 0 && k <= GLFW_KEY_LAST) g_keys[k] = true;
}
static void ReadTouch() {
    g_touchLook = glm::vec2(0.0f);
    g_touchKeys.clear();
    g_areas.swap(g_nextAreas);
    g_nextAreas.clear();
    int w = 0, h = 0;
    Input::WindowSize(w, h);
    bool pointer = false;
    for (auto& f : g_fingers) {
        if (f.fresh) {
            f.fresh = false;
            f.role = g_lockedNow ? 0 : 3;
            for (auto& a : g_areas)   // the last one declared is on top
                if (f.start.x >= a.lo.x && f.start.y >= a.lo.y && f.start.x <= a.hi.x && f.start.y <= a.hi.y) {
                    f.role = 2; f.key = a.key;
                    if (a.toggle) {
                        auto on = std::find(g_switched.begin(), g_switched.end(), a.key);
                        if (on != g_switched.end()) g_switched.erase(on); else g_switched.push_back(a.key);
                        f.key = -1;
                    }
                }
            bool stick = std::any_of(g_fingers.begin(), g_fingers.end(), [&](const TouchFinger& o) { return &o != &f && o.role == 1 && !o.up; });
            if (f.role == 0 && f.start.x < w * 0.42f && !stick) f.role = 1;
            if (f.role == 3) { g_mousePos = g_prevMousePos = f.pos; f.seen = f.pos; pointer = true; continue; }   // first the place, then the click
        }
        if (f.role == 3) { g_mousePos = f.pos; pointer = true; g_mouse[0] = true; HoldKey(-2); }
        else if (f.role == 1) {
            float r = StickRadius();
            glm::vec2 d = f.pos - f.start;
            float l = glm::length(d);
            if (l > r * 1.6f) f.start = f.pos - d / l * r * 1.6f;   // the stick follows a finger that wanders off
            glm::vec2 v = l < r * 0.14f ? glm::vec2(0.0f) : d / l * std::min(1.0f, (l - r * 0.14f) / (r * 0.86f));
            g_stick[0] = glm::vec2(v.x, -v.y);
            if (v.y < -0.45f) HoldKey(Key::W);
            if (v.y > 0.45f) HoldKey(Key::S);
            if (v.x > 0.45f) HoldKey(Key::D);
            if (v.x < -0.45f) HoldKey(Key::A);
            if (l > r * 1.3f) HoldKey(Key::LeftShift);
        } else {
            if (f.role == 2 && f.key != -1) HoldKey(f.key);
            if (!f.moved && glm::length(f.pos - f.start) > h * (f.role == 2 ? 0.02f : 0.006f)) { f.moved = true; f.seen = f.pos; }
            if (f.moved) g_touchLook += f.pos - f.seen;
        }
        f.seen = f.pos;
    }
    g_fingers.erase(std::remove_if(g_fingers.begin(), g_fingers.end(), [](const TouchFinger& f) { return f.up && !f.fresh; }), g_fingers.end());
    for (auto it = g_switched.begin(); it != g_switched.end();) {   // a switch goes off when its button is no longer there
        bool there = std::any_of(g_areas.begin(), g_areas.end(), [&](const TouchArea& a) { return a.toggle && a.key == *it; });
        if (there) { HoldKey(*it); ++it; } else it = g_switched.erase(it);
    }
    for (auto& t : g_taps) if (t.second-- > 1) HoldKey(t.first);
    g_taps.erase(std::remove_if(g_taps.begin(), g_taps.end(), [](auto& t) { return t.second <= 0; }), g_taps.end());
    g_pointerDown = pointer;
    if (h > 0) g_touchLook *= 1700.0f / h;   // the same turn on every screen: across the height of the phone is about 190 degrees
}

void Input::NewFrame() {
    if (!g_input) return;
    g_prevKeys = g_keys;
    g_prevMouse = g_mouse;
    for (int k = 32; k <= GLFW_KEY_LAST; ++k) g_keys[k] = glfwGetKey(g_input, k) == GLFW_PRESS || g_simKeys[k];
    for (int b = 0; b < 8; ++b) g_mouse[b] = glfwGetMouseButton(g_input, b) == GLFW_PRESS || g_simMouse[b];
    ReadGamepad();
    double x, y;
    glfwGetCursorPos(g_input, &x, &y);
    g_prevMousePos = g_mousePos;
    g_mousePos = g_simMoved ? g_simPos : glm::vec2((float)x, (float)y);
    g_scroll = g_scrollAccum;
    g_scrollAccum = 0.0f;
    if (g_touch) {
#ifndef __ANDROID__   // --touch on a PC: the left mouse button is a finger
        static bool was = false;
        bool down = g_mouse[0] && !g_simMoved;
        if (down || was) Finger(99, down ? (was ? 1 : 0) : 2, {(float)x, (float)y});
        was = down;
        g_mouse[0] = false;
#endif
        static glm::vec2 pointerAt{-100.0f};
        g_prevMousePos = pointerAt;
        g_mousePos = pointerAt;
        ReadTouch();
        pointerAt = g_mousePos;
        if (g_lockedNow) g_prevMousePos = g_mousePos;
    }
}

bool Input::KeyDown(int key) { return g_enabled && key >= 0 && key <= GLFW_KEY_LAST && g_keys[key]; }
bool Input::KeyPressed(int key) { return KeyDown(key) && !g_prevKeys[key]; }
bool Input::MouseDown(int b) { return g_enabled && b >= 0 && b < 8 && g_mouse[b]; }
bool Input::MousePressed(int b) { return MouseDown(b) && !g_prevMouse[b]; }
glm::vec2 Input::MousePosition() { return g_mousePos; }
glm::vec2 Input::MouseDelta() {
    glm::vec2 m = (g_mousePos - g_prevMousePos) * g_mouseSpeed;
    if (g_mouseInvert) m.y = -m.y;
    return m + (g_enabled ? g_padLook + (g_mouseInvert ? glm::vec2(g_touchLook.x, -g_touchLook.y) : g_touchLook) * g_mouseSpeed : glm::vec2(0.0f));
}
float Input::ScrollDelta() { return g_scroll; }
// keyboard keys win; otherwise the analog stick (a small push walks slowly)
static bool RealKey(int k) { return g_input && glfwGetKey(g_input, k) == GLFW_PRESS; }
float Input::AxisHorizontal() {
    float k = (KeyDown(Key::D) || KeyDown(Key::Right) ? 1.0f : 0.0f) - (KeyDown(Key::A) || KeyDown(Key::Left) ? 1.0f : 0.0f);
    if (!g_enabled || g_stick[0].x == 0.0f || RealKey(Key::A) || RealKey(Key::D) || RealKey(Key::Left) || RealKey(Key::Right)) return k;
    return g_stick[0].x;
}
float Input::AxisVertical() {
    float k = (KeyDown(Key::W) || KeyDown(Key::Up) ? 1.0f : 0.0f) - (KeyDown(Key::S) || KeyDown(Key::Down) ? 1.0f : 0.0f);
    if (!g_enabled || g_stick[0].y == 0.0f || RealKey(Key::W) || RealKey(Key::S) || RealKey(Key::Up) || RealKey(Key::Down)) return k;
    return g_stick[0].y;
}
void Input::SetEnabled(bool e) { g_enabled = e; }
bool Input::WindowSize(int& w, int& h) {
    if (!g_input) return false;
    glfwGetWindowSize(g_input, &w, &h);
    return w > 0 && h > 0;
}
static bool g_locked = false;
void Input::SetCursorLocked(bool l) {
    g_locked = g_lockedNow = l;
    if (g_input) {
        glfwSetInputMode(g_input, GLFW_CURSOR, l ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
        if (l && glfwRawMouseMotionSupported()) glfwSetInputMode(g_input, GLFW_RAW_MOUSE_MOTION, GLFW_TRUE);
    }
}
bool Input::CursorLocked() { return g_locked; }
bool Input::Enabled() { return g_enabled; }

} // namespace ember
