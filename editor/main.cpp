// Ember Editor entry point.
//   ember_editor                          start screen (pick a template or a saved game)
//   ember_editor scene.json               open a level
//   ember_editor --library-thumbnails     render the Library pictures into assets/library/thumbs, then exit
//   ember_editor --project <folder>       open a game folder
//   ember_editor --new-game <name> <template> [parent folder]   make a new game folder from a template
//   headless self-test: --frames N --screenshot out.ppm [--play] [--hub] [--lang es|en] [--focus Window] [--select Name] [--photo]
#include "Editor.h"
#include "Lang.h"
#include <ember/GpuSelect.h>
#include <nlohmann/json.hpp>
#include <cstring>
#include <filesystem>
#include <fstream>

static void DumpStrings(const char* path) {   // every behaviour / shape text, for the translation table
    using namespace ember;
    nlohmann::json out = nlohmann::json::array();
    auto add = [&](const BehaviourInfo& info) {
        out.push_back(info.name); out.push_back(info.description); out.push_back(info.category);
        for (auto& p : info.params) {
            out.push_back(p.label);
            if (!p.tip.empty()) out.push_back(p.tip);
            size_t a = 0;
            while (!p.choices.empty() && a <= p.choices.size()) {
                size_t b = p.choices.find('|', a);
                out.push_back(p.choices.substr(a, b == std::string::npos ? std::string::npos : b - a));
                if (b == std::string::npos) break;
                a = b + 1;
            }
        }
    };
    for (auto& [id, e] : ScriptRegistry::All()) if (!e.info.hidden) add(e.info);
    for (auto& [id, e] : ShapeRegistry::All()) add(e.info);
    std::ofstream(path) << out.dump(1);
}

int main(int argc, char** argv) {
    using namespace ember;
    std::string scene, shot, focus, select, lang, dump, project, newName, newTemplate, newParent, gallery;
    float detailsScroll = -1.0f;
    std::string gameDataTab;
    int frames = -1;
    bool testDrive = false, play = false;
    std::string search;
    bool hub = false, thumbs = false, photo = false;
    std::string exportTo;
    bool exportAll = false, exportZip = true;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--frames") && i + 1 < argc) frames = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--screenshot") && i + 1 < argc) shot = argv[++i];
        else if (!std::strcmp(argv[i], "--play")) play = true;
        else if (!std::strcmp(argv[i], "--hub")) hub = true;
        else if (!std::strcmp(argv[i], "--photo")) photo = true;
        else if (!std::strcmp(argv[i], "--test-drive")) testDrive = true;
        else if (!std::strcmp(argv[i], "--search") && i + 1 < argc) search = argv[++i];
        else if (!std::strcmp(argv[i], "--lang") && i + 1 < argc) lang = argv[++i];
        else if (!std::strcmp(argv[i], "--focus") && i + 1 < argc) focus = argv[++i];
        else if (!std::strcmp(argv[i], "--details-scroll") && i + 1 < argc) detailsScroll = (float)std::atof(argv[++i]);
        else if (!std::strcmp(argv[i], "--game-data-tab") && i + 1 < argc) gameDataTab = argv[++i];
        else if (!std::strcmp(argv[i], "--select") && i + 1 < argc) select = argv[++i];
        else if (!std::strcmp(argv[i], "--library-thumbnails")) thumbs = true;
        else if (!std::strcmp(argv[i], "--texture-gallery") && i + 1 < argc) gallery = argv[++i];
        else if (!std::strcmp(argv[i], "--project") && i + 1 < argc) project = argv[++i];
        else if (!std::strcmp(argv[i], "--new-game") && i + 2 < argc) {
            newName = argv[++i];
            newTemplate = argv[++i];
            if (i + 1 < argc && argv[i + 1][0] != '-') newParent = argv[++i];
        }
        else if (!std::strcmp(argv[i], "--dump-strings") && i + 1 < argc) dump = argv[++i];
        else if (!std::strcmp(argv[i], "--export") && i + 1 < argc) exportTo = argv[++i];
        else if (!std::strcmp(argv[i], "--export-everything")) exportAll = true;
        else if (!std::strcmp(argv[i], "--no-zip")) exportZip = false;
        else scene = argv[i];
    }
    if (!dump.empty()) { DumpStrings(dump.c_str()); return 0; }
    if (scene.empty() && !thumbs && project.empty() && newName.empty()) hub = true;   // nothing to open: show the start screen
    if (!exportTo.empty()) frames = 0;   // no window to show
    if (!project.empty() && std::filesystem::exists(project)) project = std::filesystem::absolute(project).string();
    if (!newParent.empty()) newParent = std::filesystem::absolute(newParent).string();

    if (!scene.empty() && std::filesystem::exists(scene)) scene = std::filesystem::absolute(scene).string();
    UseExecutableDirectory();
    FrameRecorder::AllowInstalledFfmpeg(true);   // the editor may use an ffmpeg installed on the computer
    // Edit the project's real assets folder (not the copy next to the binary).
#ifdef EMBER_ASSET_DIR
    if (std::filesystem::exists(EMBER_ASSET_DIR)) SetAssetRoot(EMBER_ASSET_DIR);
#endif
    if (!gallery.empty()) {
        if (gallery == "models") return editor::MakeStarterModels() ? 0 : 1;
        if (gallery == "templates") {   // the ready-made textures used by the templates
            glm::vec3 bath[3] = {{0.75f, 0.88f, 0.92f}, {0.68f, 0.82f, 0.88f}, {0.85f, 0.88f, 0.9f}};
            glm::vec3 wood[3] = {{0.62f, 0.43f, 0.27f}, {0.45f, 0.29f, 0.16f}, {0.2f, 0.13f, 0.08f}};
            bool ok = editor::MakeTexture(2, "wood_floor", wood) && editor::MakeTexture(10, "checker_floor") && editor::MakeTexture(1, "bath_tiles", bath) &&
                      editor::MakeTexture(0, "red_bricks");
            return ok ? 0 : 1;
        }
        return editor::MakeTextureGallery(gallery) ? 0 : 1;
    }

    Window window({"Ember Editor", 1600, 900, true, frames < 0 && !thumbs});
    Assets::Init();
    Renderer::Init(2048);
    Audio::Init();
    int result = 0;
    {
        editor::Editor ed(window, scene);
        if (lang == "es") editor::CurrentLanguage() = editor::Language::Spanish;
        else if (lang == "en") editor::CurrentLanguage() = editor::Language::English;
        if (thumbs) result = ed.MakeLibraryThumbnails() > 0 ? 0 : 1;
        else {
            ed.autoFrames = frames;
            ed.screenshotPath = shot;
            ed.autoPlay = play;
            ed.showHubAtStart = hub;
            ed.autoFocus = focus;
            ed.autoDetailsScroll = detailsScroll;
            ed.autoGameDataTab = gameDataTab;
            ed.autoSelect = select;
            ed.autoPhoto = photo;
            ed.autoTestDrive = testDrive;
            ed.autoSearch = search;
            if (!project.empty()) ed.OpenGameFolder(project);
            if (!newName.empty()) ed.NewGame(newName, newParent, newTemplate);
            if (!exportTo.empty()) {   // ember_editor --project <game> --export <folder>
                std::string msg;
                result = ed.ExportTo(std::filesystem::absolute(exportTo).string(), !exportAll, exportZip, msg) ? 0 : 1;
                std::printf("%s\n", msg.c_str());
            } else ed.Run();
        }
    }
    Audio::Shutdown();
    Renderer::Shutdown();
    Assets::Shutdown();
    return result;
}
