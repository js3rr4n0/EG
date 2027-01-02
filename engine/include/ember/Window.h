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

    // Gamepad (3.6): the first connected controller presses the same keys and mouse buttons as the keyboard, so every
    // game works with it. Left stick = WASD (analog in AxisHorizontal/Vertical), right stick = mouse look,
    // d-pad = arrows. The buttons press the keys in GamepadKeys() (A = Space, B = Q, X = E, Y = F, LB = R, RB = 1,
    // LT = right mouse button, RT = left mouse button, L3 = Shift, R3 = Tab, Start = Esc, Back = M).
    static constexpr int kPadButtons = 15;
    struct GamepadOptions { bool enabled = true; float lookSpeed = 1.0f; bool invertY = false; float deadzone = 0.2f; };
    static GamepadOptions& Gamepad();
    static bool GamepadConnected();
    static const char* GamepadName();
    static bool PadButton(int button);      // GLFW_GAMEPAD_BUTTON_*, held (also while game input is disabled: menus)
    static bool PadPressed(int button);     // went down this frame
    static glm::vec2 PadStick(int which);   // 0 left, 1 right (-1..1, y up)
    // the key each button presses (GLFW_GAMEPAD_BUTTON_* order; -1 nothing, -2 left mouse, -3 right mouse)
    static int* GamepadKeys();
    static void DefaultGamepadKeys();
    static void SetMouseOptions(float speed, bool invertY);   // mouse look (MouseDelta)

    // Touch screens (4.2). While the mouse is captured (walking around) a finger on the left is a stick (WASD, all the way
    // = Shift) and a finger on the right looks around. In menus the finger is the mouse. A game can declare buttons: while
    // a finger is on one its key is held (-2 left mouse button, -3 right), and dragging that finger also looks around.
    static bool TouchDevice();
    static void SetTouchDevice(bool on);                     // phones; or --touch to try it with the mouse on a PC
    static void Finger(int id, int phase, glm::vec2 pos);    // from the system: 0 down, 1 moved, 2 up
    static void TouchZone(int key, glm::vec2 min, glm::vec2 max, bool toggle = false);   // for this frame, in window pixels
    static bool TouchStick(glm::vec2& base, glm::vec2& knob, float& radius);             // to draw it; false = no finger there
    static int TouchZonesLastFrame();
    static bool TouchHeld(int key);                          // that button is pressed (or switched on)
    static void TapKey(int key);                             // pressed for a moment (the Back button of a phone = Esc)
    static const char* PadButtonName(int button);
};

} // namespace ember
