// Ember Editor entry point.
//   ember_editor [scene.json]                  open a scene (default: the 3D demo)
//   ember_editor scene.json --frames N --screenshot out.ppm [--play]   headless self-test
#include "Editor.h"
#include <ember/GpuSelect.h>
#include <cstring>
#include <filesystem>

int main(int argc, char** argv) {
    using namespace ember;
    std::string scene = "scenes/lost_sanctuary.scene.json";
    int frames = -1;
    std::string shot;
    bool play = false;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--frames") && i + 1 < argc) frames = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--screenshot") && i + 1 < argc) shot = argv[++i];
        else if (!std::strcmp(argv[i], "--play")) play = true;
        else scene = argv[i];
    }

    if (std::filesystem::exists(scene)) scene = std::filesystem::absolute(scene).string();
    UseExecutableDirectory();
    // Edit the project's real assets folder (not the copy next to the binary).
#ifdef EMBER_ASSET_DIR
    if (std::filesystem::exists(EMBER_ASSET_DIR)) SetAssetRoot(EMBER_ASSET_DIR);
#endif

    Window window({"Ember Editor", 1600, 900, true, frames < 0});
    Assets::Init();
    Renderer::Init(2048);
    Audio::Init();
    {
        editor::Editor ed(window, scene);
        ed.autoFrames = frames;
        ed.screenshotPath = shot;
        ed.autoPlay = play;
        ed.Run();
    }
    Audio::Shutdown();
    Renderer::Shutdown();
    Assets::Shutdown();
    return 0;
}
