#include "ember/Recorder.h"
#include "ember/Core.h"

#include <glad/gl.h>
#include <condition_variable>
#include <cstdlib>
#include <deque>
#include <cstdio>
#include <filesystem>
#include <mutex>
#include <thread>
#include <vector>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

namespace fs = std::filesystem;

namespace ember {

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

void FrameRecorder::Capture(int w, int h) {
    if (!m->recording) return;
    FrameJob job;
    job.w = w; job.h = h; job.index = ++m->frames;
    job.px.resize((size_t)w * h * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, job.px.data());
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
    if (FfmpegAvailable() && m->frames > 0) {
        video = (fs::path(m->folder) / "video.mp4").string();
        std::string cmd = "ffmpeg -y -loglevel error -framerate " + std::to_string(m->fps) + " -i \"" +
                          (fs::path(m->folder) / "frame_%05d.jpg").string() + "\" -c:v libx264 -pix_fmt yuv420p -crf 17 \"" + video + "\"";
        if (std::system(cmd.c_str()) != 0) video.clear();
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
    std::vector<unsigned char> px((size_t)w * h * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    std::error_code ec;
    if (fs::path(path).has_parent_path()) fs::create_directories(fs::path(path).parent_path(), ec);
    stbi_flip_vertically_on_write(1);
    bool ok = stbi_write_png(path.c_str(), w, h, 3, px.data(), w * 3) != 0;
    if (ok) EMBER_INFO("Screenshot saved: %s", path.c_str());
    return ok;
}

bool FrameRecorder::FfmpegAvailable() {
#ifdef _WIN32
    return std::system("ffmpeg -version >NUL 2>&1") == 0;
#else
    return std::system("ffmpeg -version >/dev/null 2>&1") == 0;
#endif
}

} // namespace ember
