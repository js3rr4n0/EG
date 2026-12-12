#pragma once
#include <string>
#include <vector>
#include <glm/glm.hpp>

struct GLFWwindow;

namespace ember {

struct VideoMode { int width, height, refreshRate; };

struct WindowConfig {
    std::string title = "Ember";
    int width = 1280;
    int height = 720;
    bool vsync = true;
    bool maximized = false;
};

class Window {
public:
    explicit Window(const WindowConfig& cfg);
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    bool ShouldClose() const;
    void Close();
    void PollEvents();
    void SwapBuffers();
    void SetTitle(const std::string& title);
    void SetVSync(bool on);
    void SetFullscreen(bool on);                 // borderless fullscreen on/off
    bool Fullscreen() const { return m_mode != 0; }
    // 0 windowed (width x height), 1 borderless fullscreen (desktop resolution), 2 exclusive fullscreen
    void SetDisplayMode(int mode, int width = 0, int height = 0, int refreshRate = 0);
    int DisplayMode() const { return m_mode; }
    static std::vector<VideoMode> VideoModes();  // primary monitor, largest first
    static VideoMode DesktopMode();

    int Width() const;
    int Height() const;
    float Time() const;
    GLFWwindow* Native() const { return m_window; }

private:
    GLFWwindow* m_window = nullptr;
    int m_mode = 0;
    int m_savedX = 100, m_savedY = 100, m_savedW = 1280, m_savedH = 720;
};

// Keys use GLFW key codes so games can write Key::W etc.
namespace Key {
enum : int {
    Space = 32, Apostrophe = 39, Comma = 44, Minus = 45, Period = 46, Slash = 47,
    D0 = 48, D1, D2, D3, D4, D5, D6, D7, D8, D9,
    A = 65, B, C, D, E, F, G, H, I, J, K, L, M, N, O, P, Q, R, S, T, U, V, W, X, Y, Z,
    Escape = 256, Enter = 257, Tab = 258, Backspace = 259, Delete = 261,
    Right = 262, Left = 263, Down = 264, Up = 265,
    F1 = 290, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,
    LeftShift = 340, LeftControl = 341, LeftAlt = 342, RightShift = 344, RightControl = 345
};
}
namespace Mouse { enum : int { Left = 0, Right = 1, Middle = 2 }; }

class Input {
public:
    static void Attach(Window* window);
    static void NewFrame();               // call once per frame before polling
    static bool KeyDown(int key);         // held
    static bool KeyPressed(int key);      // went down this frame
    static bool MouseDown(int button);
    static bool MousePressed(int button);
    static glm::vec2 MousePosition();     // window coordinates (top-left origin)
    static bool WindowSize(int& width, int& height);   // size in the same units as MousePosition
    static glm::vec2 MouseDelta();
    static float ScrollDelta();
    // Simple axes: returns -1..1 from WASD / arrow keys.
    static float AxisHorizontal();
    static float AxisVertical();
    // When false, game input is ignored (e.g. editor viewport not focused).
    static void SetEnabled(bool enabled);
    static bool Enabled();
    // Hide + capture the mouse for mouse-look (third/first person games).
    static void SetCursorLocked(bool locked);
    static bool CursorLocked();
    // Scripted input (automated tests, demos): holds a key / mouse button down until released, moves the pointer.
    static void Simulate(int key, bool down);
    static void SimulateMouse(int button, bool down);
    static void SimulateMouseMove(glm::vec2 pos);
};

} // namespace ember
