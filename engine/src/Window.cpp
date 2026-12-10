#include "ember/Window.h"
#include "ember/Core.h"
#include "ember/Graphics.h"

#include <glad/gl.h>
#include <GLFW/glfw3.h>
#include <array>
#include <cstdlib>

namespace ember {

static int g_windowCount = 0;

Window::Window(const WindowConfig& cfg) {
    if (g_windowCount++ == 0) {
        glfwSetErrorCallback([](int code, const char* msg) { EMBER_ERROR("GLFW %d: %s", code, msg); });
        if (!glfwInit()) { EMBER_ERROR("Failed to initialise GLFW"); std::exit(1); }
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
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
void Window::SetFullscreen(bool on) {
    if (on == m_fullscreen) return;
    if (on) {
        glfwGetWindowPos(m_window, &m_savedX, &m_savedY);
        glfwGetWindowSize(m_window, &m_savedW, &m_savedH);
        GLFWmonitor* mon = glfwGetPrimaryMonitor();
        const GLFWvidmode* mode = glfwGetVideoMode(mon);
        glfwSetWindowMonitor(m_window, mon, 0, 0, mode->width, mode->height, mode->refreshRate);
    } else {
        glfwSetWindowMonitor(m_window, nullptr, m_savedX, m_savedY, m_savedW, m_savedH, 0);
    }
    m_fullscreen = on;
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

void Input::NewFrame() {
    if (!g_input) return;
    g_prevKeys = g_keys;
    g_prevMouse = g_mouse;
    for (int k = 32; k <= GLFW_KEY_LAST; ++k) g_keys[k] = glfwGetKey(g_input, k) == GLFW_PRESS;
    for (int b = 0; b < 8; ++b) g_mouse[b] = glfwGetMouseButton(g_input, b) == GLFW_PRESS;
    double x, y;
    glfwGetCursorPos(g_input, &x, &y);
    g_prevMousePos = g_mousePos;
    g_mousePos = {(float)x, (float)y};
    g_scroll = g_scrollAccum;
    g_scrollAccum = 0.0f;
}

bool Input::KeyDown(int key) { return g_enabled && key >= 0 && key <= GLFW_KEY_LAST && g_keys[key]; }
bool Input::KeyPressed(int key) { return KeyDown(key) && !g_prevKeys[key]; }
bool Input::MouseDown(int b) { return g_enabled && b >= 0 && b < 8 && g_mouse[b]; }
bool Input::MousePressed(int b) { return MouseDown(b) && !g_prevMouse[b]; }
glm::vec2 Input::MousePosition() { return g_mousePos; }
glm::vec2 Input::MouseDelta() { return g_mousePos - g_prevMousePos; }
float Input::ScrollDelta() { return g_scroll; }
float Input::AxisHorizontal() {
    return (KeyDown(Key::D) || KeyDown(Key::Right) ? 1.0f : 0.0f) - (KeyDown(Key::A) || KeyDown(Key::Left) ? 1.0f : 0.0f);
}
float Input::AxisVertical() {
    return (KeyDown(Key::W) || KeyDown(Key::Up) ? 1.0f : 0.0f) - (KeyDown(Key::S) || KeyDown(Key::Down) ? 1.0f : 0.0f);
}
void Input::SetEnabled(bool e) { g_enabled = e; }
static bool g_locked = false;
void Input::SetCursorLocked(bool l) {
    g_locked = l;
    if (g_input) {
        glfwSetInputMode(g_input, GLFW_CURSOR, l ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
        if (l && glfwRawMouseMotionSupported()) glfwSetInputMode(g_input, GLFW_RAW_MOUSE_MOTION, GLFW_TRUE);
    }
}
bool Input::CursorLocked() { return g_locked; }
bool Input::Enabled() { return g_enabled; }

} // namespace ember
