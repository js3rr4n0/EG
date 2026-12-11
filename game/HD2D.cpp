// HD-2D (Octopath Traveler style): pixel-art characters standing in a lit 3D diorama, seen through a telephoto
// camera with tilt-shift blur. The character is a flat picture (a Quad) that always faces the camera and picks its
// frame from a sprite sheet: 4 walk frames x 4 directions (down, left, right, up).
#include "Common.h"

#include <cmath>

using namespace ember;
using namespace ember::game;

class PixelCharacter : public Script {
public:
    float animTime = 0.0f, wanderTimer = 0.0f, bob = 0.0f;
    int dirRow = 0;                  // 0 down, 1 left, 2 right, 3 up
    glm::vec3 wanderGoal{0.0f}, home{0.0f};
    uint32_t rng = 1;
    bool camInit = false;
    glm::vec3 camFocus{0.0f};

    float Rnd() { rng = rng * 1664525u + 1013904223u; return (rng >> 8) / 16777216.0f; }

    void OnCreate() override {
        auto& mr = entity.GetOrAdd<MeshRendererComponent>();
        mr.mesh = "Quad";
        if (!PS("sheet").empty()) mr.texture = PS("sheet");
        mr.pixelArt = true;
        mr.alphaCutoff = 0.5f;
        mr.doubleSided = true;
        mr.roughness = 0.9f;
        mr.tiling = {1.0f / std::max(1, PI("columns")), 1.0f / std::max(1, PI("rows"))};
        float h = P("height");
        float aspect = P("aspect");
        Transform().scale = glm::vec3(h * aspect, h, 1.0f);
        home = wanderGoal = Transform().position;
        rng = (uint32_t)entity.ID() * 2246822519u + 3u;
        SetFrame(0);
    }

    void SetFrame(int frame) {
        auto& mr = entity.Get<MeshRendererComponent>();
        int cols = std::max(1, PI("columns")), rows = std::max(1, PI("rows"));
        int row = std::min(dirRow, rows - 1);
        mr.uvOffset = {(float)(frame % cols) / cols, 1.0f - (float)(row + 1) / rows};
    }

    void OnUpdate(float dt) override {
        Scene& w = World();
        auto& t = Transform();
        Entity cam = w.PrimaryCamera();
        float camYaw = cam ? cam.Transform().rotation.y : 0.0f;
        int control = PI("control");
        // what the stick / keys say, turned to the camera
        glm::vec3 move(0.0f);
        if (control == 0 && !Blocked(w)) {
            glm::vec2 in(0.0f);
            if (Input::KeyDown(Key::W) || Input::KeyDown(Key::Up)) in.y += 1.0f;
            if (Input::KeyDown(Key::S) || Input::KeyDown(Key::Down)) in.y -= 1.0f;
            if (Input::KeyDown(Key::A) || Input::KeyDown(Key::Left)) in.x -= 1.0f;
            if (Input::KeyDown(Key::D) || Input::KeyDown(Key::Right)) in.x += 1.0f;
            if (glm::length(in) > 0.0f) {
                in = glm::normalize(in);
                glm::vec3 fwd = YawForward(camYaw), right(-fwd.z, 0.0f, fwd.x);
                move = fwd * in.y + right * in.x;
            }
        } else if (control == 1 && !w.InDialog()) {   // wander around home
            wanderTimer -= dt;
            if (wanderTimer <= 0.0f) {
                wanderTimer = 1.5f + Rnd() * 3.0f;
                float a = Rnd() * 6.2832f, r = Rnd() * P("wander");
                wanderGoal = Rnd() < 0.35f ? t.position : home + glm::vec3(std::cos(a) * r, 0.0f, std::sin(a) * r);
            }
            glm::vec3 d = wanderGoal - t.position;
            d.y = 0.0f;
            if (glm::length(d) > 0.2f) move = glm::normalize(d) * 0.5f;
        }
        bool running = control == 0 && Input::KeyDown(Key::LeftShift);
        float speed = P("speed") * (running ? 1.7f : 1.0f);
        glm::vec3 step = move * speed * dt;
        // walls stop you (any collider at waist height)
        if (glm::length(step) > 1e-5f) {
            Scene::RayHit hit;
            glm::vec3 dir = glm::normalize(step);
            if (w.Raycast(t.position + glm::vec3(0, -P("height") * 0.2f, 0), dir, glm::length(step) + 0.3f, hit, entity) && !hit.terrain &&
                hit.normal.y < 0.5f)
                step = glm::vec3(0.0f);
        }
        t.position += step;
        // stand on the ground
        float g;
        float half = P("height") * 0.5f;
        if (GroundBelow(w, t.position + glm::vec3(0, half, 0), 6.0f, g, entity)) t.position.y += (g + half - t.position.y) * std::min(1.0f, dt * 15.0f);
        // which way it looks: the screen direction of the movement
        if (glm::length(move) > 0.05f) {
            glm::vec3 fwd = YawForward(camYaw), right(-fwd.z, 0.0f, fwd.x);
            float sx = glm::dot(move, right), sy = glm::dot(move, fwd);
            dirRow = std::abs(sx) > std::abs(sy) * 0.9f ? (sx < 0.0f ? 1 : 2) : (sy > 0.0f ? 3 : 0);
            animTime += dt * P("fps") * (running ? 1.5f : 1.0f) * (glm::length(move) > 0.6f ? 1.0f : 0.7f);
            SetFrame((int)animTime % std::max(1, PI("columns")));
        } else {
            animTime = 0.0f;
            SetFrame(0);
        }
        // always facing the camera, upright
        t.rotation = glm::vec3(0.0f, camYaw, 0.0f);
        if (control == 0) Camera(cam, dt);
    }

    // Diorama camera: high, far away and zoomed in (flat telephoto look), the background and foreground soft.
    void Camera(Entity cam, float dt) {
        if (!cam) return;
        glm::vec3 target = Transform().position + glm::vec3(0.0f, P("height") * 0.1f, 0.0f);
        if (!camInit) { camFocus = target; camInit = true; }
        camFocus = glm::mix(camFocus, target, Damp(5.0f, dt));
        float pitch = P("cameraPitch"), dist = P("cameraDistance"), yaw = P("cameraYaw");
        glm::quat q(glm::radians(glm::vec3(-pitch, yaw, 0.0f)));
        auto& ct = cam.Transform();
        ct.position = camFocus + q * glm::vec3(0.0f, 0.0f, dist);
        ct.rotation = glm::vec3(-pitch, yaw, 0.0f);
        if (auto* cc = cam.TryGet<CameraComponent>()) {
            cc->fov = P("cameraFov");
            cc->aperture = P("tiltShift");
            cc->focusDistance = dist;
        }
    }
};
EMBER_BEHAVIOUR(PixelCharacter,
    BehaviourInfo("Pixel-art character (HD-2D)", "Characters",
                  "A pixel-art character in a 3D world (like Octopath Traveler): a flat picture that always faces the camera and walks "
                  "with the frames of a sprite sheet (4 frames x 4 directions: down, left, right, up). The player one drives a "
                  "diorama camera with tilt-shift blur.", "person")
        .Choice("control", "Who moves it", "Player (WASD)|Wanders around|Stands still", 0)
        .Text("sheet", "Sprite sheet", "textures/sprites/traveler.png", "4 frames across, rows: down, left, right, up", ParamType::Texture)
        .Int("columns", "Frames per row", 4, 1, 16)
        .Int("rows", "Rows (directions)", 4, 1, 8)
        .Float("height", "Height", 1.9f, 0.3f, 10.0f, "Metres")
        .Float("aspect", "Width / height", 0.75f, 0.2f, 3.0f)
        .Float("speed", "Walk speed", 3.0f, 0.5f, 12.0f)
        .Float("fps", "Animation speed", 8.0f, 1.0f, 24.0f, "Frames per second")
        .Float("wander", "Wanders up to", 3.0f, 0.0f, 30.0f, "Metres from where it starts")
        .Float("cameraDistance", "Camera distance", 18.0f, 4.0f, 80.0f)
        .Float("cameraPitch", "Camera angle", 32.0f, 5.0f, 80.0f, "Degrees looking down")
        .Float("cameraYaw", "Camera turn", 0.0f, -180.0f, 180.0f)
        .Float("cameraFov", "Camera zoom (field of view)", 26.0f, 10.0f, 70.0f, "Small = flat diorama look")
        .Float("tiltShift", "Tilt-shift blur", 1.4f, 0.0f, 4.0f, "Soft foreground and background, the miniature look"))
