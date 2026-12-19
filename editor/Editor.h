#pragma once
#include <initializer_list>
#include <ember/Ember.h>
#include <ember/ui/GameHud.h>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

struct ImFont;

namespace editor {

using namespace ember;

// Free-fly (3D) / pan-zoom (2D) camera used while editing.
struct EditorCamera {
    glm::vec3 position{8.0f, 7.0f, 12.0f};
    float yaw = -35.0f, pitch = -25.0f;   // degrees
    float fov = 60.0f;
    float speed = 10.0f;
    bool mode2D = false;
    glm::vec2 center2D{0.0f, 3.0f};
    float orthoSize = 16.0f;

    glm::vec3 Forward() const;
    RenderCamera Build(float aspect) const;
};

// A ready-made object from the Library (assets/library/*.json): plain entity JSON, fully editable once placed.
struct LibraryItem {
    std::string id, name, nameEs, category, icon, tip, tipEs, entityJson;
    bool ground = true;
    bool mode2D = false;
    bool user = false;          // saved by the user ("My objects")
};

// A starter game offered by the hub (assets/templates/templates.json).
struct ProjectInfo {
    std::string name, folder, startLevel;
    long long modified = 0;
};
std::string DefaultProjectsDir();

struct TemplateInfo {
    std::string id, name, nameEs, description, descriptionEs, scene, thumbnail;
    std::vector<std::string> tags;
};

// A problem found by the "Checks" in the Test panel, with an optional one-click fix.
struct Issue {
    int severity = 1;           // 0 info, 1 warning, 2 error
    std::string text;
    uint64_t entity = 0;        // object to select
    std::function<void()> fix;
    std::string fixLabel;
};

class Editor {
public:
    Editor(Window& window, std::string startScene);
    ~Editor();
    void Run();

    // Headless self-test: renders a few frames and saves a screenshot.
    int autoFrames = -1;
    std::string screenshotPath;
    bool autoPlay = false;
    bool showHubAtStart = false;
    std::string autoFocus;    // self-test: bring this panel to the front
    float autoDetailsScroll = -1.0f;   // self-test: scroll the Details panel down this far (screenshots of lower sections)
    std::string autoGameDataTab;       // self-test: open this tab of Game data (Items, Combat, Growth, HUD, Calendar)
    std::string autoSelect;   // self-test: select this object
    bool autoPhoto = false;   // self-test: photo mode on
    bool autoTestDrive = false;   // self-test: drive the selected character (walking)
    std::string autoSearch;       // self-test: open the search box with this text
    // Renders a thumbnail for every library item into assets/library/thumbs (tool mode).
    int MakeLibraryThumbnails();
    // Opens a game folder / makes a new game from a template id (command line and start screen).
    bool OpenGameFolder(const std::string& folder) { return OpenProject(folder); }
    // --export: the open game as a finished folder (and .zip), without opening a window for it
    bool ExportTo(const std::string& folder, bool usedOnly, bool zip, std::string& message) {
        m_exportUsedOnly = usedOnly;
        m_exportZip = zip;
        return ExportGame(m_projectName.empty() ? std::string("My Game") : m_projectName, folder, message);
    }
    bool NewGame(const std::string& name, const std::string& parent, const std::string& templateId) {
        if (m_templates.empty()) LoadTemplates();
        for (auto& t : m_templates) if (t.id == templateId) return CreateProject(name, parent, &t);
        return CreateProject(name, parent, nullptr);
    }

private:
    enum class State { Edit, Play };
    enum Tool { ToolMove = 0, ToolRotate = 1, ToolScale = 2, ToolSculpt = 3 };

    // frame
    void Frame(float dt);
    void HandleShortcuts();
    void DrawDockspace();
    void DrawMenuBar();
    void DrawToolbar();
    void DrawViewport(float dt);
    void DrawHierarchy();
    void DrawContentBrowser();
    void DrawConsole();
    void DrawStats();
    void DrawPopups();
    void DrawGraphics();
    void DrawAnimation();
    void DrawCinematics();
    void DrawStory();
    void DrawTextureCreator();   // TextureCreator.cpp
    void DrawModeler();          // Modeler.cpp
    // ease of use: search box that does anything (Ctrl+K), getting-started card
    void DrawCommandPalette();
    void DrawGettingStarted(ImVec2 viewportMin, ImVec2 viewportMax);
    void LoadPrefs();
    void SavePrefs();
    bool m_paletteOpen = false;
    char m_paletteQuery[256] = {};
    int m_paletteSel = 0;
    bool m_gettingStartedDone = false, m_gsAdded = false, m_gsChanged = false, m_gsPlayed = false, m_gsSaved = false;
    size_t m_gsEntities = 0;
    void DrawMenusEditor();
    // animation tester (Animation window)
    struct TestDrive {
        bool active = false;
        uint64_t id = 0;
        glm::vec3 startPos{0.0f}, startRot{0.0f};
        std::string startClip, idle, walk, run, current;
        float speed = 0.0f, yaw = 0.0f, camYaw = 0.0f, orbit = 0.0f, zoom = 4.0f, distance = 0.0f;
        float walkSpeed = 1.5f, runSpeed = 4.5f, playback = 1.0f, forceSpeed = -1.0f;
        int view = 1;                    // 0 first person, 1 third person, 2 side, 3 front
        bool moveForReal = false, matchFeet = true;
        EditorCamera savedCam;
    } m_td;
    void StartTestDrive(Entity e);
    void StopTestDrive();
    void UpdateTestDrive(float dt);
    void DrawAnimationTester(Entity e, Model* model);
    void RecordStep();
    Entity SpawnModel(const std::string& path);
    void DrawEditorOverlays();

    // new panels (v3)
    void DrawHub();
    void DrawLibrary();
    void DrawDetails();
    void DrawWorld();
    void DrawGame();
    void DrawTest();
    void DrawExport();
    void DrawSampleCards();
    bool OpenSample(const std::string& folder);
    void LoadLibrary();
    void LoadTemplates();
    void OpenTemplate(const TemplateInfo& t);
    // projects (Project.cpp): one folder per game
    void ScanProjects();
    bool CreateProject(const std::string& name, const std::string& parent, const TemplateInfo* tpl);
    bool OpenProject(const std::string& folder);
    void SaveProjectFiles();
    void CloseProject();
    void DrawNewProjectPopup();
    void DrawProjectCards();
    Entity PlaceLibraryItem(const LibraryItem& item, const glm::vec3& pos, bool atCamera);
    void SaveToLibrary(Entity e);
    bool ExportGame(const std::string& name, const std::string& folder, std::string& message);
    std::vector<Issue> Validate();
    bool MouseToWorld(const glm::vec2& mouseInViewport, glm::vec3& out, Entity ignore = {});
    void SculptStep(float dt);
    // details helpers
    void DetailsBehaviours(Entity e);
    void DetailsRules(Entity e);
    void DetailsShape(Entity e);
    void DetailsComponents(Entity e);
    void BehaviourPicker(Entity e);
    void ShapePicker(Entity e);
    bool ParamEditor(const ParamInfo& p, BehaviourParams& params);
    bool TargetEditor(const char* id, std::string& target);
    bool StepsEditor(const char* id, std::vector<RuleStep>& steps);   // a list of actions (rules, items, interactions)
    void DetailsSystems(Entity e);                                   // stats, interactions, inventory, shop
    void DrawGameData();                                             // items and calendar of the whole game
    void DetailsCombat(Entity e);                                    // team, resistances, abilities, levels (3.4)
    bool AbilityList(std::vector<AbilityDef>& list);                 // 3.8: shared by objects and worn items
    bool StatusCombo(const char* label, std::string& status, const char* none);
    void GameDataStatus();                                           // 3.8 status effects tab
    void GameDataCrafting();                                         // 3.8 recipes tab
    void GameDataCombat();                                           // the Combat tab of Game data
    void DetailsAI(Entity e);                                        // brain: states and rules (3.5)
    void DetailsChanges(Entity e);                                   // growth and forms (3.5)
    void GameDataGrowth();                                           // Game data tabs (3.5)
    void GameDataHud();
    void GameDataTranslations();                                     // 3.6
    const std::vector<std::string>& EntityNames();

    // actions
    void NewScene();
    void OpenScene(const std::string& path);
    void SaveScene();
    void SaveSceneAs(const std::string& path);
    void Play();
    void Stop();
    void Restart();
    Entity CreatePrimitive(const std::string& kind);
    void DuplicateSelected();
    void DeleteSelected();
    void FocusSelected();
    Entity Pick(const glm::vec2& mouseInViewport);
    bool LocalBounds(Entity e, glm::vec3& mn, glm::vec3& mx);

    // undo
    void Snapshot();
    void Undo();
    void Redo();
    void TrackEdits();

    Entity Selected();
    void Select(Entity e);
    void SetTitle();
    void CameraFromScene();

    Window& m_window;
    std::unique_ptr<Scene> m_scene;
    std::unique_ptr<Framebuffer> m_viewportFb;
    EditorCamera m_camera;
    State m_state = State::Edit;
    std::string m_scenePath;
    std::string m_playSnapshot;
    uint64_t m_selectedId = 0;
    bool m_dirty = false;

    // fonts
    ImFont* m_fontUI = nullptr;
    ImFont* m_fontBig = nullptr;
    ImFont* m_fontHudText = nullptr;
    ImFont* m_fontHudTitle = nullptr;

    // viewport
    glm::vec2 m_viewportPos{0}, m_viewportSize{1};
    bool m_viewportHovered = false, m_viewportFocused = false;
    int m_gizmoOp = 0;   // Tool
    bool m_gizmoLocal = false, m_snap = false;
    bool m_showColliders = false, m_showGrid = true;
    bool m_firstLayout = true;
    bool m_previewAnimation = true;
    bool m_showGraphics = true, m_showAnimation = true;
    // terrain brush
    int m_brushMode = 0;
    float m_brushRadius = 12.0f, m_brushStrength = 0.6f, m_brushTarget = 0.0f;
    bool m_brushActive = false, m_brushHit = false;
    glm::vec3 m_brushPoint{0.0f};
    // library drag & drop preview
    bool m_dropPreview = false;
    glm::vec3 m_dropPoint{0.0f};
    // cinematics
    uint64_t m_cinematicId = 0;
    int m_selectedKey = -1;
    float m_cineTime = 0.0f;
    bool m_cinePreview = false, m_cinePlaying = false;
    // video recording
    std::unique_ptr<FrameRecorder> m_recorder;
    std::unique_ptr<Framebuffer> m_recordFb;
    int m_recordW = 1920, m_recordH = 1080, m_recordFps = 30, m_recordFrame = 0, m_recordTotal = 0;
    bool m_recordPT = false;          // path traced video (offline, slow)
    int m_recordSpp = 64, m_recordSample = 0;
    // photo mode (path traced viewport)
    bool m_photoMode = false;
    bool m_showNav = false;            // World > Navigation: draw the baked walk map in the view
    void SavePhoto();
    std::string m_lastVideo;

    // hub / templates / library
    bool m_showHub = false;
    std::string m_pendingFocus;
    std::vector<std::string> m_focusQueue;
    std::vector<TemplateInfo> m_templates;
    std::vector<ProjectInfo> m_projects;
    std::string m_projectDir, m_projectName, m_projectStart;
    bool m_newProjectPopup = false, m_projectsScanned = false;
    int m_newTemplate = -1;
    char m_newName[128] = "My game";
    char m_newFolder[512] = "";
    char m_openPath[512] = "";
    std::vector<LibraryItem> m_library;
    std::string m_libraryCategory = "Characters";
    char m_librarySearch[64] = "";
    std::unordered_map<std::string, std::shared_ptr<Texture>> m_thumbs;

    // test mode
    bool m_godMode = false, m_weakPc = false, m_playFromCamera = false, m_testHud = true;
    float m_timeScale = 1.0f;
    GraphicsSettings m_savedSettings;
    ui::HudContext m_hud;
    std::vector<Issue> m_issues;
    float m_checkTimer = 0.0f;

    // undo / redo
    std::deque<std::string> m_undo, m_redo;
    bool m_wasEditing = false;

    // popups
    bool m_openScenePopup = false, m_saveAsPopup = false, m_helpPopup = false, m_exportPopup = false, m_aboutPopup = false;
    char m_pathBuf[256] = "scenes/my_game.scene.json";
    char m_filter[64] = "";
    char m_exportName[64] = "My Game";
    char m_exportFolder[256] = "";
    std::string m_exportMessage;
    bool m_exportUsedOnly = true, m_exportZip = true;   // leave out what the game never mentions; one file to share

    // caches
    std::vector<std::string> m_entityNames;
    float m_namesTimer = 0.0f;

    // stats
    float m_fpsAccum = 0.0f, m_fps = 0.0f, m_frameMs = 0.0f;
    int m_fpsFrames = 0;
    FrameStats m_lastStats;
};

// ------------------------------------------------------------- shared UI helpers ---
bool Vec3Control(const char* label, glm::vec3& v, float reset = 0.0f, float speed = 0.05f);
std::vector<std::string> ListAssets(const std::string& sub, std::initializer_list<const char*> exts);
bool AssetCombo(const char* label, std::string& value, const std::vector<std::string>& options);
std::string WinName(const char* english);            // "Translated###English" (stable docking ids)
bool TextField(const char* label, std::string& value, const char* hint = nullptr, bool multiline = false);
// 3.6: the older character behaviours (Fighter, Wandering animal, Pedestrian) as a Brain that does the same.
bool CanBecomeBrain(const std::string& behaviour);
bool BrainFromBehaviour(Entity e, const BehaviourSlot& slot);
bool ConditionEditor(const char* id, ember::StoryCondition& c, const ember::Scene& s);   // Story.cpp
bool MakeTextureGallery(const std::string& path);   // TextureCreator.cpp
bool MakeStarterModels();                           // Modeler.cpp
bool MakeTexture(int pattern, const std::string& name, const glm::vec3* colors = nullptr);   // colors: main, second, gap
bool IconButton(const char* icon, const char* tip, bool active = false, const ImVec2& size = ImVec2(0, 0));
// A drop-down whose entries are translated (English text in, current language shown).
bool ComboT(const char* label, int* value, std::initializer_list<const char*> items);
bool QuestPicker(const char* label, std::string& id, const ember::Scene& s);
bool ConversationPicker(const char* label, std::string& id, const ember::Scene& s);
const char* BehaviourIcon(const std::string& name);
extern const ImVec4 kAccent;

} // namespace editor
