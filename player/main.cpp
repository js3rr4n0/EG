// Ember Player - runs a scene file as a standalone game.
//   ember_player [scene.json] [--width W --height H] [--frames N --screenshot out.ppm]
#include <ember/Ember.h>
#include <glad/gl.h>
#include <cstring>
#include <fstream>
#include <vector>

using namespace ember;

static void SaveScreenshot(const char* path, int w, int h) {
    std::vector<unsigned char> px(w * h * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    std::ofstream f(path, std::ios::binary);
    f << "P6\n" << w << " " << h << "\n255\n";
    for (int y = h - 1; y >= 0; --y) f.write((const char*)&px[y * w * 3], w * 3);
}

int main(int argc, char** argv) {
    std::string scenePath = "scenes/demo3d.scene.json";
    int width = 1280, height = 720, maxFrames = -1;
    const char* screenshot = nullptr;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--width") && i + 1 < argc) width = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--height") && i + 1 < argc) height = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--frames") && i + 1 < argc) maxFrames = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--screenshot") && i + 1 < argc) screenshot = argv[++i];
        else scenePath = argv[i];
    }

    Window window({"Ember Player", width, height, true});
    Assets::Init();
    Renderer::Init(2048);
    Audio::Init();

    Scene scene;
    if (!SceneSerializer::Load(scene, scenePath)) return 1;
    window.SetTitle(scene.name + " - Ember");
    scene.Start();

    float last = window.Time(), fpsTimer = 0.0f;
    int frames = 0, frameCount = 0;
    while (!window.ShouldClose()) {
        window.PollEvents();
        Input::NewFrame();
        float now = window.Time();
        float dt = maxFrames > 0 ? 1.0f / 60.0f : now - last;   // fixed dt when recording
        last = now;
        Stats() = {};

        if (Input::KeyPressed(Key::Escape)) window.Close();
        scene.Update(dt);
        int w = window.Width(), h = window.Height();
        Framebuffer::BindDefault(w, h);
        scene.Render(w, h);
        Renderer::EndScene();

        ++frameCount;
        if (maxFrames > 0 && frameCount >= maxFrames) {
            if (screenshot) SaveScreenshot(screenshot, w, h);
            EMBER_INFO("Frames: %d | Memory: %.1f MB | Draw calls: %u", frameCount, ProcessMemoryMB(), Stats().drawCalls);
            break;
        }
        window.SwapBuffers();
        fpsTimer += dt; ++frames;
        if (fpsTimer >= 1.0f) {
            window.SetTitle(scene.name + " - Ember | " + std::to_string(frames) + " FPS | " +
                            std::to_string((int)ProcessMemoryMB()) + " MB");
            fpsTimer = 0.0f; frames = 0;
        }
    }
    scene.Stop();
    Audio::Shutdown();
    Renderer::Shutdown();
    Assets::Shutdown();
    return 0;
}
