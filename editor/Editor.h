#pragma once
#include <ember/Ember.h>
#include <deque>
#include <memory>
#include <string>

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

class Editor {
public:
    Editor(Window& window, std::string startScene);
    ~Editor();
    void Run();

    // Headless self-test: renders a few frames and saves a screenshot.
    int autoFrames = -1;
    std::string screenshotPath;
    bool autoPlay = false;

private:
    enum class State { Edit, Play };

    // frame
    void Frame(float dt);
    void HandleShortcuts();
    void DrawDockspace();
    void DrawMenuBar();
    void DrawToolbar();
    void DrawViewport(float dt);
    void DrawHierarchy();
    void DrawInspector();
    void DrawEnvironment();
    void DrawContentBrowser();
    void DrawConsole();
    void DrawStats();
    void DrawPopups();
    void DrawCreateItems();
    void DrawGraphics();
    void DrawAnimation();
    void DrawCinematics();
    void RecordStep();
    Entity SpawnModel(const std::string& path);
    void DrawEditorOverlays();

    // actions
    void NewScene();
    void OpenScene(const std::string& path);
    void SaveScene();
    void SaveSceneAs(const std::string& path);
    void Play();
    void Stop();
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

    // viewport
    glm::vec2 m_viewportPos{0}, m_viewportSize{1};
    bool m_viewportHovered = false, m_viewportFocused = false;
    int m_gizmoOp = 0;   // 0 translate, 1 rotate, 2 scale
    bool m_gizmoLocal = false;
    bool m_showColliders = false, m_showGrid = true;
    bool m_firstLayout = true;
    bool m_previewAnimation = true;
    bool m_showGraphics = true, m_showAnimation = true;
    // cinematics
    uint64_t m_cinematicId = 0;
    int m_selectedKey = -1;
    float m_cineTime = 0.0f;
    bool m_cinePreview = false, m_cinePlaying = false;
    // video recording
    std::unique_ptr<FrameRecorder> m_recorder;
    std::unique_ptr<Framebuffer> m_recordFb;
    int m_recordW = 1920, m_recordH = 1080, m_recordFps = 30, m_recordFrame = 0, m_recordTotal = 0;
    std::string m_lastVideo;

    // undo / redo
    std::deque<std::string> m_undo, m_redo;
    bool m_wasEditing = false;

    // popups
    bool m_openScenePopup = false, m_saveAsPopup = false, m_helpPopup = false;
    char m_pathBuf[256] = "scenes/my_scene.scene.json";
    char m_filter[64] = "";

    // stats
    float m_fpsAccum = 0.0f, m_fps = 0.0f, m_frameMs = 0.0f;
    int m_fpsFrames = 0;
    FrameStats m_lastStats;
};

} // namespace editor
