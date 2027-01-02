#include "ember/Recorder.h"
#include "ember/Core.h"

#include <glad/gl.h>
#include <condition_variable>
#include <chrono>
#include <cstdlib>
#include <deque>
#include <cstdio>
#include <filesystem>
#include <mutex>
#include <thread>
#include <vector>

#include <atomic>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

namespace fs = std::filesystem;

namespace ember {

// Runs a program without flashing a console window (std::system opens cmd.exe on Windows).
static int RunHidden(const std::string& exe, const std::string& args) {
#ifdef _WIN32
    std::string cmd = "\"" + exe + "\" " + args;
    STARTUPINFOA si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    std::vector<char> buf(cmd.begin(), cmd.end());
    buf.push_back(0);
    if (!CreateProcessA(nullptr, buf.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) return -1;
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return (int)code;
#else
    return std::system(("\"" + exe + "\" " + args + " >/dev/null 2>&1").c_str());
#endif
}

static bool g_allowInstalledFfmpeg = false;
void FrameRecorder::AllowInstalledFfmpeg(bool allow) { g_allowInstalledFfmpeg = allow; }

// ffmpeg next to the game (ffmpeg.exe / tools/ffmpeg.exe) or, in the editor, on PATH; checked once, in the background.
static std::string FindFfmpeg() {
    std::error_code ec;
#ifdef _WIN32
    const char* names[] = {"ffmpeg.exe", "tools/ffmpeg.exe", "ffmpeg/bin/ffmpeg.exe"};
#else
    const char* names[] = {"ffmpeg", "tools/ffmpeg"};
#endif
    for (auto* n : names)
        if (fs::exists(n, ec)) return fs::absolute(n, ec).string();
    if (g_allowInstalledFfmpeg && RunHidden("ffmpeg", "-version") == 0) return "ffmpeg";
    return "";
}
static std::atomic<int> g_ffmpegState{0};   // 0 unknown, 1 checking, 2 done
static std::string g_ffmpegPath;
static void EnsureFfmpegCheck(bool wait) {
    int expected = 0;
    if (g_ffmpegState.compare_exchange_strong(expected, 1))
        std::thread([] { g_ffmpegPath = FindFfmpeg(); g_ffmpegState = 2; }).detach();
    while (wait && g_ffmpegState != 2) std::this_thread::sleep_for(std::chrono::milliseconds(5));
}

struct FrameJob { std::vector<unsigned char> px; int w, h, index; };

struct FrameRecorder::Impl {
    std::string folder;
    int fps = 30, frames = 0;
    bool recording = false, quit = false;
    std::deque<FrameJob> queue;
    std::mutex mutex;
    std::condition_variable cv, space;
    std::vector<std::thread> workers;
    void Work() {
        for (;;) {
            FrameJob job;
            {
                std::unique_lock<std::mutex> lock(mutex);
                cv.wait(lock, [&] { return quit || !queue.empty(); });
                if (queue.empty()) return;
                job = std::move(queue.front());
                queue.pop_front();
            }
            space.notify_one();
            char name[64];
            std::snprintf(name, sizeof(name), "frame_%05d.jpg", job.index);
            stbi_flip_vertically_on_write(1);
            stbi_write_jpg((fs::path(folder) / name).string().c_str(), job.w, job.h, 3, job.px.data(), 95);
        }
    }
};

FrameRecorder::FrameRecorder() : m(std::make_unique<Impl>()) {}
FrameRecorder::~FrameRecorder() { if (m->recording) Stop(); }

bool FrameRecorder::Start(const std::string& folder, int fps) {
    if (m->recording) return false;
    std::error_code ec;
    fs::create_directories(folder, ec);
    if (ec) { EMBER_ERROR("Cannot create '%s'", folder.c_str()); return false; }
    m->folder = folder;
    m->fps = fps;
    m->frames = 0;
    m->quit = false;
    m->recording = true;
    unsigned n = std::max(2u, std::min(4u, std::thread::hardware_concurrency()));
    for (unsigned i = 0; i < n; ++i) m->workers.emplace_back([this] { m->Work(); });
    EMBER_INFO("Recording to %s", folder.c_str());
    return true;
}

static void ReadRgb(int w, int h, std::vector<unsigned char>& px) {   // RGBA is the one format that OpenGL ES also reads
    px.resize((size_t)w * h * 4);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    for (size_t i = 0; i < (size_t)w * h; ++i) for (int c = 0; c < 3; ++c) px[i * 3 + c] = px[i * 4 + c];
    px.resize((size_t)w * h * 3);
}

void FrameRecorder::Capture(int w, int h) {
    if (!m->recording) return;
    FrameJob job;
    job.w = w; job.h = h; job.index = ++m->frames;
    ReadRgb(w, h, job.px);
    std::unique_lock<std::mutex> lock(m->mutex);
    m->space.wait(lock, [&] { return m->queue.size() < 48; });   // bounded memory
    m->queue.push_back(std::move(job));
    lock.unlock();
    m->cv.notify_one();
}

std::string FrameRecorder::Stop() {
    if (!m->recording) return "";
    {
        std::lock_guard<std::mutex> lock(m->mutex);
        m->quit = true;
    }
    m->cv.notify_all();
    for (auto& t : m->workers) t.join();
    m->workers.clear();
    m->recording = false;
    std::string video;
    EnsureFfmpegCheck(true);
    if (!g_ffmpegPath.empty() && m->frames > 0) {
        video = (fs::path(m->folder) / "video.mp4").string();
        std::string args = "-y -loglevel error -framerate " + std::to_string(m->fps) + " -i \"" +
                           (fs::path(m->folder) / "frame_%05d.jpg").string() + "\" -c:v libx264 -pix_fmt yuv420p -crf 17 \"" + video + "\"";
        if (RunHidden(g_ffmpegPath, args) != 0) video.clear();
        else {   // the MP4 is the result; drop the intermediate frames
            std::error_code ec;
            for (int i = 1; i <= m->frames; ++i) {
                char name[32];
                std::snprintf(name, sizeof(name), "frame_%05d.jpg", i);
                fs::remove(fs::path(m->folder) / name, ec);
            }
        }
    }
    EMBER_INFO("Recorded %d frames%s", m->frames, video.empty() ? " (image sequence)" : (" -> " + video).c_str());
    return video;
}

bool FrameRecorder::Recording() const { return m->recording; }
int FrameRecorder::Frames() const { return m->frames; }
const std::string& FrameRecorder::Folder() const { return m->folder; }

bool FrameRecorder::SaveScreenshot(const std::string& path, int w, int h) {
    std::vector<unsigned char> px;
    ReadRgb(w, h, px);
    std::error_code ec;
    if (fs::path(path).has_parent_path()) fs::create_directories(fs::path(path).parent_path(), ec);
    stbi_flip_vertically_on_write(1);
    bool ok = stbi_write_png(path.c_str(), w, h, 3, px.data(), w * 3) != 0;
    if (ok) EMBER_INFO("Screenshot saved: %s", path.c_str());
    return ok;
}

bool FrameRecorder::FfmpegAvailable() {   // never blocks: false until the background check finishes
    EnsureFfmpegCheck(false);
    return g_ffmpegState == 2 && !g_ffmpegPath.empty();
}

} // namespace ember
