// Ember on Android. The engine talks to GLFW; this file is the few GLFW functions it uses, written on top of NativeActivity and EGL,
// plus the start of the program: the game's files go from the APK to the app's folder the first time, and a crash is told at the next start.
#include <android/asset_manager.h>
#include <android/input.h>
#include <android/log.h>
#include <android/native_window.h>
#include <android/window.h>
#include <android_native_app_glue.h>
#include <EGL/egl.h>
#include <GLFW/glfw3.h>
#include <glad/gl.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>

#include <algorithm>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <string>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <unwind.h>
#include <vector>

#include "ember/Audio.h"
#include "ember/Window.h"

int EmberMain(int argc, char** argv);   // player/main.cpp

struct GLFWwindow { int w = 0, h = 0; bool close = false; };

namespace {
android_app* g_app = nullptr;
GLFWwindow g_window;
EGLDisplay g_display = EGL_NO_DISPLAY;
EGLSurface g_surface = EGL_NO_SURFACE;
EGLContext g_context = EGL_NO_CONTEXT;
EGLConfig g_config = nullptr;
bool g_running = false, g_focus = false, g_ready = false;
bool g_keys[GLFW_KEY_LAST + 1] = {};
GLFWgamepadstate g_pad = {};
bool g_padThere = false;
GLFWscrollfun g_scroll = nullptr;
int g_rate = 60;
std::string g_home;

// ------------------------------------------------------------------ crash report ---
char g_lines[24][256];
int g_line = 0;
char g_crashFile[512];
struct Trace { uintptr_t at[40]; int n = 0; };
_Unwind_Reason_Code OnFrame(_Unwind_Context* c, void* d) { auto* t = (Trace*)d; if (uintptr_t p = _Unwind_GetIP(c)) { if (t->n >= 40) return _URC_END_OF_STACK; t->at[t->n++] = p; } return _URC_NO_REASON; }
void OnCrash(int sig, siginfo_t*, void*) {
    int f = open(g_crashFile, O_CREAT | O_TRUNC | O_WRONLY, 0600);
    if (f >= 0) {
        dprintf(f, "signal %d (%s)\n", sig, strsignal(sig));
        Trace t; _Unwind_Backtrace(OnFrame, &t);
        for (int i = 0; i < t.n; ++i) { Dl_info in{}; dladdr((void*)t.at[i], &in); const char* lib = in.dli_fname ? std::strrchr(in.dli_fname, '/') : nullptr; dprintf(f, "  %s+%lx %s\n", lib ? lib + 1 : "?", (unsigned long)(t.at[i] - (uintptr_t)in.dli_fbase), in.dli_sname ? in.dli_sname : ""); }
        for (int i = 0; i < 24; ++i) { const char* l = g_lines[(g_line + i) % 24]; if (*l) dprintf(f, "%s\n", l); }
        close(f);
    }
    signal(sig, SIG_DFL); raise(sig);
}

// ------------------------------------------------------------------ the whole screen ---
void (*g_glueFocus)(ANativeActivity*, int) = nullptr;
void FullScreen(ANativeActivity* a) {   // on the thread of the interface: no bars, and they stay hidden
    JNIEnv* e = a->env;
    jobject win = e->CallObjectMethod(a->clazz, e->GetMethodID(e->GetObjectClass(a->clazz), "getWindow", "()Landroid/view/Window;"));
    if (!win) return;
    jobject view = e->CallObjectMethod(win, e->GetMethodID(e->GetObjectClass(win), "getDecorView", "()Landroid/view/View;"));
    if (view) e->CallVoidMethod(view, e->GetMethodID(e->GetObjectClass(view), "setSystemUiVisibility", "(I)V"), 0x1000 | 0x800 | 0x400 | 0x200 | 0x100 | 0x4 | 0x2);
    if (e->ExceptionCheck()) e->ExceptionClear();
}
void OnFocus(ANativeActivity* a, int has) { if (has) FullScreen(a); if (g_glueFocus) g_glueFocus(a, has); }

// after a crash, at the next start: the phone offers to share the report as text. Nothing is sent unless the person chooses where
void ShareReport(const std::string& text) {
    JNIEnv* e = nullptr; ANativeActivity* a = g_app->activity; if (a->vm->AttachCurrentThread(&e, nullptr) != JNI_OK || !e) return;
    jclass I = e->FindClass("android/content/Intent"); jobject i = I ? e->NewObject(I, e->GetMethodID(I, "<init>", "(Ljava/lang/String;)V"), e->NewStringUTF("android.intent.action.SEND")) : nullptr;
    if (i) {
        std::string plain; for (char c : text) plain += (unsigned char)c < 128 ? c : '?';      // JNI wants its own kind of UTF-8
        e->CallObjectMethod(i, e->GetMethodID(I, "setType", "(Ljava/lang/String;)Landroid/content/Intent;"), e->NewStringUTF("text/plain"));
        e->CallObjectMethod(i, e->GetMethodID(I, "putExtra", "(Ljava/lang/String;Ljava/lang/String;)Landroid/content/Intent;"), e->NewStringUTF("android.intent.extra.TEXT"), e->NewStringUTF(plain.c_str()));
        jobject menu = e->CallStaticObjectMethod(I, e->GetStaticMethodID(I, "createChooser", "(Landroid/content/Intent;Ljava/lang/CharSequence;)Landroid/content/Intent;"), i, e->NewStringUTF("The game closed last time. Share the report?"));
        if (menu && !e->ExceptionCheck()) e->CallVoidMethod(a->clazz, e->GetMethodID(e->GetObjectClass(a->clazz), "startActivity", "(Landroid/content/Intent;)V"), menu);
    }
    if (e->ExceptionCheck()) e->ExceptionClear();
    a->vm->DetachCurrentThread();
}

// ------------------------------------------------------------------ the picture ---
void DropSurface() {
    if (g_surface == EGL_NO_SURFACE) return;
    eglMakeCurrent(g_display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    eglDestroySurface(g_display, g_surface); g_surface = EGL_NO_SURFACE;
}
bool MakeSurface() {
    if (!g_app->window) return false;
    if (g_display == EGL_NO_DISPLAY) {
        g_display = eglGetDisplay(EGL_DEFAULT_DISPLAY); eglInitialize(g_display, nullptr, nullptr);
        const EGLint want[] = {EGL_RENDERABLE_TYPE, 0x40 /* ES 3 */, EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 0, EGL_DEPTH_SIZE, 0, EGL_NONE};
        EGLint n = 0; EGLConfig all[64]; eglChooseConfig(g_display, want, all, 64, &n);
        if (n < 1) { __android_log_print(ANDROID_LOG_ERROR, "ember", "no OpenGL ES 3 here"); return false; }
        g_config = all[0];
        for (int i = 0; i < n; ++i) { EGLint r = 0, a = 0; eglGetConfigAttrib(g_display, all[i], EGL_RED_SIZE, &r); eglGetConfigAttrib(g_display, all[i], EGL_ALPHA_SIZE, &a); if (r == 8 && a == 0) { g_config = all[i]; break; } }
        for (int minor : {2, 1, 0}) {
            const EGLint ctx[] = {0x3098 /* major */, 3, 0x30FB /* minor */, minor, EGL_NONE};
            g_context = eglCreateContext(g_display, g_config, EGL_NO_CONTEXT, ctx); if (g_context != EGL_NO_CONTEXT) break;
        }
        if (g_context == EGL_NO_CONTEXT) { const EGLint ctx[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE}; g_context = eglCreateContext(g_display, g_config, EGL_NO_CONTEXT, ctx); }
    }
    EGLint format = 0; eglGetConfigAttrib(g_display, g_config, EGL_NATIVE_VISUAL_ID, &format);
    ANativeWindow_setBuffersGeometry(g_app->window, 0, 0, format);
    g_surface = eglCreateWindowSurface(g_display, g_config, g_app->window, nullptr);
    if (g_surface == EGL_NO_SURFACE || !eglMakeCurrent(g_display, g_surface, g_surface, g_context)) { __android_log_print(ANDROID_LOG_ERROR, "ember", "EGL error %x", eglGetError()); return false; }
    eglQuerySurface(g_display, g_surface, EGL_WIDTH, &g_window.w); eglQuerySurface(g_display, g_surface, EGL_HEIGHT, &g_window.h);
    return true;
}

void OnCommand(android_app* app, int32_t what) {
    switch (what) {
    case APP_CMD_INIT_WINDOW: if (app->window) MakeSurface(); break;
    case APP_CMD_TERM_WINDOW: DropSurface(); break;
    case APP_CMD_RESUME: g_running = true; break;
    case APP_CMD_PAUSE: g_running = false; if (g_ready) ember::Input::TapKey(ember::Key::Escape); break;
    case APP_CMD_GAINED_FOCUS: g_focus = true; break;
    case APP_CMD_LOST_FOCUS: g_focus = false; break;
    case APP_CMD_DESTROY: g_window.close = true; break;
    default: break;
    }
}

// ------------------------------------------------------------------ fingers, keys, controllers ---
int KeyOf(int k) {
    if (k >= AKEYCODE_A && k <= AKEYCODE_Z) return GLFW_KEY_A + k - AKEYCODE_A;
    if (k >= AKEYCODE_0 && k <= AKEYCODE_9) return GLFW_KEY_0 + k - AKEYCODE_0;
    switch (k) {
    case AKEYCODE_SPACE: return GLFW_KEY_SPACE; case AKEYCODE_ENTER: return GLFW_KEY_ENTER; case AKEYCODE_ESCAPE: return GLFW_KEY_ESCAPE; case AKEYCODE_TAB: return GLFW_KEY_TAB;
    case AKEYCODE_DEL: return GLFW_KEY_BACKSPACE; case AKEYCODE_SHIFT_LEFT: return GLFW_KEY_LEFT_SHIFT; case AKEYCODE_CTRL_LEFT: return GLFW_KEY_LEFT_CONTROL;
    case AKEYCODE_DPAD_UP: return GLFW_KEY_UP; case AKEYCODE_DPAD_DOWN: return GLFW_KEY_DOWN; case AKEYCODE_DPAD_LEFT: return GLFW_KEY_LEFT; case AKEYCODE_DPAD_RIGHT: return GLFW_KEY_RIGHT;
    default: return -1;
    }
}
int PadOf(int k) {
    switch (k) {
    case AKEYCODE_BUTTON_A: return GLFW_GAMEPAD_BUTTON_A; case AKEYCODE_BUTTON_B: return GLFW_GAMEPAD_BUTTON_B; case AKEYCODE_BUTTON_X: return GLFW_GAMEPAD_BUTTON_X; case AKEYCODE_BUTTON_Y: return GLFW_GAMEPAD_BUTTON_Y;
    case AKEYCODE_BUTTON_L1: return GLFW_GAMEPAD_BUTTON_LEFT_BUMPER; case AKEYCODE_BUTTON_R1: return GLFW_GAMEPAD_BUTTON_RIGHT_BUMPER; case AKEYCODE_BUTTON_SELECT: return GLFW_GAMEPAD_BUTTON_BACK;
    case AKEYCODE_BUTTON_START: return GLFW_GAMEPAD_BUTTON_START; case AKEYCODE_BUTTON_THUMBL: return GLFW_GAMEPAD_BUTTON_LEFT_THUMB; case AKEYCODE_BUTTON_THUMBR: return GLFW_GAMEPAD_BUTTON_RIGHT_THUMB;
    default: return -1;
    }
}
int32_t OnInput(android_app*, AInputEvent* e) {
    const int source = AInputEvent_getSource(e);
    if (AInputEvent_getType(e) == AINPUT_EVENT_TYPE_KEY) {
        const int k = AKeyEvent_getKeyCode(e); const bool down = AKeyEvent_getAction(e) == AKEY_EVENT_ACTION_DOWN;
        if (k == AKEYCODE_BACK) { if (down && !AKeyEvent_getRepeatCount(e)) ember::Input::TapKey(ember::Key::Escape); return 1; }
        if (int b = PadOf(k); b >= 0) { g_padThere = true; g_pad.buttons[b] = down; return 1; }
        if (int q = KeyOf(k); q >= 0) { g_keys[q] = down; return 1; }
        return 0;   // the volume keys are for the phone
    }
    if (AInputEvent_getType(e) != AINPUT_EVENT_TYPE_MOTION) return 0;
    if ((source & AINPUT_SOURCE_JOYSTICK) == AINPUT_SOURCE_JOYSTICK) {
        auto axis = [&](int a) { return AMotionEvent_getAxisValue(e, a, 0); };
        g_padThere = true;
        g_pad.axes[GLFW_GAMEPAD_AXIS_LEFT_X] = axis(AMOTION_EVENT_AXIS_X); g_pad.axes[GLFW_GAMEPAD_AXIS_LEFT_Y] = axis(AMOTION_EVENT_AXIS_Y);
        g_pad.axes[GLFW_GAMEPAD_AXIS_RIGHT_X] = axis(AMOTION_EVENT_AXIS_Z); g_pad.axes[GLFW_GAMEPAD_AXIS_RIGHT_Y] = axis(AMOTION_EVENT_AXIS_RZ);
        g_pad.axes[GLFW_GAMEPAD_AXIS_LEFT_TRIGGER] = std::max(axis(AMOTION_EVENT_AXIS_LTRIGGER), axis(AMOTION_EVENT_AXIS_BRAKE)) * 2 - 1;
        g_pad.axes[GLFW_GAMEPAD_AXIS_RIGHT_TRIGGER] = std::max(axis(AMOTION_EVENT_AXIS_RTRIGGER), axis(AMOTION_EVENT_AXIS_GAS)) * 2 - 1;
        const float hx = axis(AMOTION_EVENT_AXIS_HAT_X), hy = axis(AMOTION_EVENT_AXIS_HAT_Y);
        g_pad.buttons[GLFW_GAMEPAD_BUTTON_DPAD_LEFT] = hx < -.5f; g_pad.buttons[GLFW_GAMEPAD_BUTTON_DPAD_RIGHT] = hx > .5f; g_pad.buttons[GLFW_GAMEPAD_BUTTON_DPAD_UP] = hy < -.5f; g_pad.buttons[GLFW_GAMEPAD_BUTTON_DPAD_DOWN] = hy > .5f;
        return 1;
    }
    const int action = AMotionEvent_getAction(e), what = action & AMOTION_EVENT_ACTION_MASK, which = (action & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >> AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT;
    auto send = [&](int i, int phase) { ember::Input::Finger(AMotionEvent_getPointerId(e, i), phase, {AMotionEvent_getX(e, i), AMotionEvent_getY(e, i)}); };
    switch (what) {
    case AMOTION_EVENT_ACTION_DOWN: case AMOTION_EVENT_ACTION_POINTER_DOWN: send(which, 0); return 1;
    case AMOTION_EVENT_ACTION_UP: case AMOTION_EVENT_ACTION_POINTER_UP: send(which, 2); return 1;
    case AMOTION_EVENT_ACTION_CANCEL: for (size_t i = 0; i < AMotionEvent_getPointerCount(e); ++i) send((int)i, 2); return 1;
    case AMOTION_EVENT_ACTION_MOVE: for (size_t i = 0; i < AMotionEvent_getPointerCount(e); ++i) send((int)i, 1); return 1;
    default: return 0;
    }
}

void Pump(bool wait) {
    for (;;) {
        int events = 0; android_poll_source* src = nullptr;
        const int id = ALooper_pollOnce(wait ? -1 : 0, nullptr, &events, (void**)&src);
        if (src) src->process(g_app, src);
        if (g_app->destroyRequested) { g_window.close = true; return; }
        if (id < 0 || wait) return;
    }
}

// ------------------------------------------------------------------ the first start ---
void Bar(float k, bool bad = false) {   // a plain bar while the files are copied; letters need those same files
    if (g_surface == EGL_NO_SURFACE) return;
    const int w = g_window.w, h = g_window.h, bw = w / 3, bh = std::max(6, h / 110), x = (w - bw) / 2, y = h / 2 - bh / 2;
    glDisable(GL_SCISSOR_TEST); glViewport(0, 0, w, h); glClearColor(.02f, .022f, .02f, 1); glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_SCISSOR_TEST); glScissor(x, y, bw, bh); glClearColor(.12f, .13f, .11f, 1); glClear(GL_COLOR_BUFFER_BIT);
    glScissor(x, y, std::max(1, (int)(bw * k)), bh); if (bad) glClearColor(.7f, .15f, .1f, 1); else glClearColor(.93f, .88f, .74f, 1); glClear(GL_COLOR_BUFFER_BIT); glDisable(GL_SCISSOR_TEST);
    eglSwapBuffers(g_display, g_surface);
}
// files.txt inside the APK: the first line names this version, then "size path" for every file
bool Unpack() {
    AAssetManager* am = g_app->activity->assetManager; AAsset* l = AAssetManager_open(am, "files.txt", AASSET_MODE_BUFFER);
    if (!l) { __android_log_print(ANDROID_LOG_ERROR, "ember", "this APK has no game in it"); return false; }
    std::string list((const char*)AAsset_getBuffer(l), AAsset_getLength(l)); AAsset_close(l);
    const std::string stamp = list.substr(0, list.find('\n')), mark = g_home + "/installed.txt"; std::string have; { std::ifstream f(mark); std::getline(f, have); }
    if (have == stamp) return true;
    std::error_code ec; std::filesystem::remove(mark, ec); std::filesystem::remove_all(g_home + "/assets", ec);
    std::vector<std::pair<long long, std::string>> files; double all = 0, done = 0;
    for (size_t a = list.find('\n') + 1; a < list.size();) { size_t b = list.find('\n', a); if (b == std::string::npos) b = list.size(); size_t s = list.find(' ', a); if (s < b) { files.push_back({std::atoll(list.c_str() + a), list.substr(s + 1, b - s - 1)}); all += files.back().first; } a = b + 1; }
    std::vector<char> buf(1 << 20); int k = -1;
    for (auto& [size, path] : files) {
        AAsset* f = AAssetManager_open(am, ("game/" + path).c_str(), AASSET_MODE_STREAMING); const std::string to = g_home + "/" + path; std::filesystem::create_directories(std::filesystem::path(to).parent_path(), ec);
        FILE* o = f ? std::fopen(to.c_str(), "wb") : nullptr;
        if (!o) { __android_log_print(ANDROID_LOG_ERROR, "ember", "could not copy %s", path.c_str()); if (f) AAsset_close(f); return false; }
        for (int n; (n = AAsset_read(f, buf.data(), buf.size())) > 0;) { if (std::fwrite(buf.data(), 1, n, o) != (size_t)n) { std::fclose(o); AAsset_close(f); __android_log_print(ANDROID_LOG_ERROR, "ember", "the phone is full"); return false; } done += n; }
        std::fclose(o); AAsset_close(f);
        if (const int now = (int)(done / std::max(1.0, all) * 200); now != k) { k = now; Bar(now / 200.0f); Pump(false); if (g_window.close) return false; }
    }
    std::ofstream(mark) << stamp << "\n"; return true;
}
}   // namespace

namespace ember {
void AndroidKeepLog(const char* tag, const char* line) { std::snprintf(g_lines[g_line], sizeof g_lines[0], "[%s] %s", tag, line); g_line = (g_line + 1) % 24; }
}

// ------------------------------------------------------------------ the GLFW that the engine knows ---
extern "C" {
int glfwInit(void) { return GLFW_TRUE; }
void glfwTerminate(void) {}
GLFWerrorfun glfwSetErrorCallback(GLFWerrorfun) { return nullptr; }
void glfwWindowHint(int, int) {}
GLFWwindow* glfwCreateWindow(int, int, const char*, GLFWmonitor*, GLFWwindow*) { return &g_window; }
void glfwDestroyWindow(GLFWwindow*) {}
void glfwMakeContextCurrent(GLFWwindow*) {}
GLFWglproc glfwGetProcAddress(const char* n) { return (GLFWglproc)eglGetProcAddress(n); }
void glfwSwapInterval(int n) { if (g_surface != EGL_NO_SURFACE) eglSwapInterval(g_display, n); }
int glfwWindowShouldClose(GLFWwindow* w) { return w->close; }
void glfwSetWindowShouldClose(GLFWwindow* w, int v) { w->close = v; }
void glfwSwapBuffers(GLFWwindow*) { if (g_surface != EGL_NO_SURFACE) eglSwapBuffers(g_display, g_surface); }
void glfwPollEvents(void) {
    Pump(false);
    if (g_running && g_surface != EGL_NO_SURFACE) return;
    ember::Audio::Suspend(true);                       // in the pocket: silent, and it costs no battery
    while (!g_window.close && !(g_running && g_surface != EGL_NO_SURFACE)) Pump(true);
    ember::Audio::Suspend(false);
}
void glfwSetWindowTitle(GLFWwindow*, const char*) {}
void glfwGetWindowSize(GLFWwindow* w, int* x, int* y) { if (x) *x = w->w; if (y) *y = w->h; }
void glfwGetFramebufferSize(GLFWwindow* w, int* x, int* y) { glfwGetWindowSize(w, x, y); }
void glfwGetWindowPos(GLFWwindow*, int* x, int* y) { if (x) *x = 0; if (y) *y = 0; }
void glfwSetWindowMonitor(GLFWwindow*, GLFWmonitor*, int, int, int, int, int) {}
GLFWmonitor* glfwGetPrimaryMonitor(void) { return (GLFWmonitor*)&g_window; }
const GLFWvidmode* glfwGetVideoMode(GLFWmonitor*) { static GLFWvidmode m; m = {g_window.w, g_window.h, 8, 8, 8, g_rate}; return &m; }
const GLFWvidmode* glfwGetVideoModes(GLFWmonitor* m, int* n) { *n = 1; return glfwGetVideoMode(m); }
double glfwGetTime(void) { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); static const time_t first = t.tv_sec; return (double)(t.tv_sec - first) + t.tv_nsec * 1e-9; }
int glfwGetKey(GLFWwindow*, int k) { return k >= 0 && k <= GLFW_KEY_LAST && g_keys[k] ? GLFW_PRESS : GLFW_RELEASE; }
int glfwGetMouseButton(GLFWwindow*, int) { return GLFW_RELEASE; }
void glfwGetCursorPos(GLFWwindow*, double* x, double* y) { *x = *y = -100; }
void glfwSetInputMode(GLFWwindow*, int, int) {}
int glfwRawMouseMotionSupported(void) { return GLFW_FALSE; }
GLFWscrollfun glfwSetScrollCallback(GLFWwindow*, GLFWscrollfun f) { auto old = g_scroll; g_scroll = f; return old; }
int glfwJoystickIsGamepad(int j) { return j == GLFW_JOYSTICK_1 && g_padThere; }
int glfwGetGamepadState(int j, GLFWgamepadstate* s) { if (!glfwJoystickIsGamepad(j)) return GLFW_FALSE; *s = g_pad; return GLFW_TRUE; }
const char* glfwGetGamepadName(int) { return "Gamepad"; }
}

// ------------------------------------------------------------------ Dear ImGui: a finger is its mouse ---
bool ImGui_ImplGlfw_InitForOpenGL(GLFWwindow*, bool) { ImGuiIO& io = ImGui::GetIO(); io.BackendPlatformName = "ember_android"; io.ConfigFlags |= ImGuiConfigFlags_IsTouchScreen; return true; }
void ImGui_ImplGlfw_Shutdown() {}
void ImGui_ImplGlfw_NewFrame() {
    ImGuiIO& io = ImGui::GetIO(); static double last = 0; const double now = glfwGetTime();
    io.DisplaySize = {(float)g_window.w, (float)g_window.h}; io.DisplayFramebufferScale = {1, 1}; io.DeltaTime = last > 0 ? std::max(1e-4f, (float)(now - last)) : 1 / 60.0f; last = now;
    const glm::vec2 p = ember::Input::MousePosition(); io.AddMouseSourceEvent(ImGuiMouseSource_TouchScreen); io.AddMousePosEvent(p.x, p.y); io.AddMouseButtonEvent(0, ember::Input::TouchHeld(-2));
}

void android_main(android_app* app) {
    g_app = app; app->onAppCmd = OnCommand; app->onInputEvent = OnInput;
    g_home = app->activity->internalDataPath; mkdir(g_home.c_str(), 0700); chdir(g_home.c_str()); setenv("HOME", g_home.c_str(), 1);
    std::snprintf(g_crashFile, sizeof g_crashFile, "%s/crash.txt", g_home.c_str());
    for (int s : {SIGSEGV, SIGABRT, SIGBUS, SIGILL, SIGFPE}) { struct sigaction a{}; a.sa_sigaction = OnCrash; a.sa_flags = SA_SIGINFO | SA_ONSTACK; sigaction(s, &a, nullptr); }
    std::string report;
    if (std::ifstream f(g_crashFile); f) { std::string l; __android_log_print(ANDROID_LOG_WARN, "ember", "the last time it ended badly:"); while (std::getline(f, l)) { __android_log_print(ANDROID_LOG_WARN, "ember", "%s", l.c_str()); report += l + "\n"; } f.close(); std::rename(g_crashFile, (g_home + "/last_crash.txt").c_str()); }
    ANativeActivity_setWindowFlags(app->activity, AWINDOW_FLAG_KEEP_SCREEN_ON | AWINDOW_FLAG_FULLSCREEN, 0);
    g_glueFocus = app->activity->callbacks->onWindowFocusChanged; app->activity->callbacks->onWindowFocusChanged = OnFocus;
    while (!g_window.close && (g_surface == EGL_NO_SURFACE || !g_running)) Pump(true);
    if (!g_window.close && !report.empty()) { ShareReport(report); while (!g_window.close && (g_surface == EGL_NO_SURFACE || !g_running)) Pump(true); }
    if (!g_window.close && gladLoadGL((GLADloadfunc)eglGetProcAddress)) {
        ember::Input::SetTouchDevice(true);
        if (Unpack()) {
            std::vector<std::string> args{g_home + "/ember"};
            if (std::ifstream f(g_home + "/args.txt"); f) for (std::string a; std::getline(f, a);) if (!a.empty()) args.push_back(a);      // for the tests: one argument in each line
            std::vector<char*> v; for (auto& a : args) v.push_back(a.data());
            g_ready = true; const int r = EmberMain((int)v.size(), v.data()); __android_log_print(ANDROID_LOG_INFO, "ember", "the game ended with %d", r);
        } else if (!g_window.close) { Bar(1, true); sleep(3); }
    }
    ANativeActivity_finish(app->activity);
    while (!app->destroyRequested) Pump(true);
    std::_Exit(0);   // the next start begins clean: the engine keeps things in static variables
}
