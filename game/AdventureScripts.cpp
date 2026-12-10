// Third-person adventure behaviours used by the "Lost Sanctuary" demo.
// They are generic: attach them to any character / camera / animal in the editor.
#include <ember/Ember.h>
#include <cmath>

using namespace ember;

static float Wrap180(float a) { while (a > 180.0f) a -= 360.0f; while (a < -180.0f) a += 360.0f; return a; }

// ------------------------------------------------------------------ camera ---
// Orbit camera that follows "Player". Mouse to look (locked cursor or right mouse), wheel to zoom.
class OrbitCamera : public Script {
public:
    float yaw = 0.0f, pitch = -12.0f, distance = 4.2f, height = 1.55f, sensitivity = 0.12f;
    glm::vec3 focus{0.0f};
    Entity target;
    void OnCreate() override {
        target = World().FindByName("Player");
        yaw = Transform().rotation.y;
        if (target) focus = target.Transform().position + glm::vec3(0, height, 0);
    }
    void OnUpdate(float dt) override {
        if (!target.Valid()) { target = World().FindByName("Player"); return; }
        bool look = Input::CursorLocked() || Input::MouseDown(Mouse::Right);
        if (look) {
            glm::vec2 d = Input::MouseDelta();
            yaw -= d.x * sensitivity;
            pitch = glm::clamp(pitch - d.y * sensitivity, -65.0f, 35.0f);
        }
        distance = glm::clamp(distance - Input::ScrollDelta() * 0.4f, 1.5f, 12.0f);
        glm::vec3 goal = target.Transform().position + glm::vec3(0, height, 0);
        focus = glm::mix(focus, goal, 1.0f - std::exp(-12.0f * dt));
        glm::quat q(glm::radians(glm::vec3(pitch, yaw, 0.0f)));
        glm::vec3 back = q * glm::vec3(0, 0, 1);
        glm::vec3 pos = focus + back * distance + q * glm::vec3(0.45f, 0, 0);   // over-the-shoulder
        float ground;
        if (World().TerrainHeight(pos.x, pos.z, ground)) pos.y = std::max(pos.y, ground + 0.4f);
        Transform().position = pos;
        Transform().rotation = {pitch, yaw, 0.0f};
    }
};
EMBER_SCRIPT(OrbitCamera)

// --------------------------------------------------------------- character ---
// WASD relative to the camera, Shift to run, Space to jump. Drives Animator clips Idle/Walk/Run/Jump.
class ThirdPersonController : public Script {
public:
    float walkSpeed = 2.4f, runSpeed = 5.6f, jumpSpeed = 6.5f, turnSpeed = 12.0f;
    float facing = 0.0f, speed = 0.0f, airTime = 0.0f;
    Entity camera;
    void OnCreate() override {
        camera = World().FindByName("Main Camera");
        facing = Transform().rotation.y;
    }
    void OnUpdate(float dt) override {
        auto* rb = TryGet<RigidBodyComponent>();
        if (!rb) return;
        float camYaw = camera.Valid() ? camera.Transform().rotation.y : 0.0f;
        glm::vec3 fwd = glm::quat(glm::radians(glm::vec3(0, camYaw, 0))) * glm::vec3(0, 0, -1);
        glm::vec3 right = glm::cross(fwd, glm::vec3(0, 1, 0));
        glm::vec3 move = fwd * Input::AxisVertical() + right * Input::AxisHorizontal();
        bool running = Input::KeyDown(Key::LeftShift);
        float target = 0.0f;
        if (glm::length(move) > 0.01f) {
            move = glm::normalize(move);
            target = running ? runSpeed : walkSpeed;
            float want = glm::degrees(std::atan2(-move.x, -move.z));
            facing += Wrap180(want - facing) * std::min(1.0f, turnSpeed * dt);
        }
        speed += (target - speed) * std::min(1.0f, 10.0f * dt);
        glm::vec3 dir = glm::quat(glm::radians(glm::vec3(0, facing, 0))) * glm::vec3(0, 0, -1);
        rb->velocity.x = dir.x * speed;
        rb->velocity.z = dir.z * speed;
        Transform().rotation = {0.0f, facing, 0.0f};
        airTime = rb->grounded ? 0.0f : airTime + dt;
        if (rb->grounded && Input::KeyPressed(Key::Space)) {
            rb->velocity.y = jumpSpeed;
            airTime = 0.01f;
        }
        if (auto* an = TryGet<AnimatorComponent>()) {
            if (airTime > 0.12f) an->clip = "Jump";
            else if (speed > 3.8f) an->clip = "Run";
            else if (speed > 0.4f) an->clip = "Walk";
            else an->clip = "Idle";
            an->speed = an->clip == "Walk" ? speed / walkSpeed : an->clip == "Run" ? speed / runSpeed : 1.0f;
            an->loop = an->clip != "Jump";
        }
        if (Transform().position.y < -50.0f) { Transform().position = {0, 5, 0}; rb->velocity = glm::vec3(0); }
    }
};
EMBER_SCRIPT(ThirdPersonController)

// ------------------------------------------------------------------- wildlife ---
// Wanders around its start point following the ground. Uses clips "Walk" and an idle clip.
class Wanderer : public Script {
public:
    glm::vec3 home{0.0f}, goal{0.0f};
    float radius = 12.0f, speed = 1.4f, wait = 0.0f, facing = 0.0f;
    uint32_t rng = 1;
    float Rand() { rng = noise::Hash(rng + 0x9e3779b9u); return noise::Rand01(rng); }
    void OnCreate() override {
        home = goal = Transform().position;
        rng = (uint32_t)entity.ID();
        facing = Transform().rotation.y;
    }
    void OnUpdate(float dt) override {
        auto& t = Transform();
        glm::vec3 to = goal - t.position;
        to.y = 0.0f;
        auto* an = TryGet<AnimatorComponent>();
        if (glm::length(to) < 0.4f || wait > 0.0f) {
            if (an) an->clip = "Survey";
            wait -= dt;
            if (wait <= 0.0f && glm::length(to) < 0.4f) {
                wait = 1.5f + Rand() * 4.0f;
                float a = Rand() * 6.2831f, r = Rand() * radius;
                goal = home + glm::vec3(std::cos(a) * r, 0.0f, std::sin(a) * r);
            }
        } else {
            glm::vec3 d = glm::normalize(to);
            float want = glm::degrees(std::atan2(d.x, d.z));   // glTF models face +Z
            facing += Wrap180(want - facing) * std::min(1.0f, 5.0f * dt);
            glm::vec3 f = glm::quat(glm::radians(glm::vec3(0, facing, 0))) * glm::vec3(0, 0, 1);
            t.position += f * speed * dt;
            if (an) { an->clip = "Walk"; an->speed = 1.0f; }
        }
        t.rotation.y = facing;
        float ground;
        if (World().TerrainHeight(t.position.x, t.position.z, ground)) t.position.y = ground;
    }
};
EMBER_SCRIPT(Wanderer)

// -------------------------------------------------------------------- quest ---
// Glowing relic: spins, bobs, and updates the HUD objective when collected.
class Relic : public Script {
public:
    float baseY = 0.0f, t = 0.0f;
    void OnCreate() override { baseY = Transform().position.y; t = Transform().position.x; }
    void OnUpdate(float dt) override {
        t += dt;
        Transform().rotation.y += 70.0f * dt;
        Transform().position.y = baseY + std::sin(t * 2.0f) * 0.12f;
    }
    void OnTrigger(Entity other) override {
        if (other.Get<TagComponent>().tag != "Player") return;
        Audio::Play("sounds/coin.wav", 0.8f);
        Destroy(entity);
        int left = (int)World().FindAllWithTag("Relic").size() - 1;
        World().hudObjective = left > 0 ? "Collect the ancient relics (" + std::to_string(left) + " left)" : "The sanctuary is yours. Explore freely!";
    }
};
EMBER_SCRIPT(Relic)

// Changes the HUD objective when the player walks into this trigger.
class ObjectiveTrigger : public Script {
public:
    void OnTrigger(Entity other) override {
        if (other.Get<TagComponent>().tag != "Player") return;
        int relics = (int)World().FindAllWithTag("Relic").size();
        if (relics > 0) World().hudObjective = "Collect the ancient relics (" + std::to_string(relics) + " left)";
        Destroy(entity);
    }
};
EMBER_SCRIPT(ObjectiveTrigger)

// Gentle flicker for torches / braziers.
class Flicker : public Script {
public:
    float base = -1.0f, t = 0.0f;
    void OnUpdate(float dt) override {
        auto* l = TryGet<PointLightComponent>();
        if (!l) return;
        if (base < 0.0f) base = l->intensity;
        t += dt;
        l->intensity = base * (0.85f + 0.15f * std::sin(t * 13.0f) * std::sin(t * 7.3f + 1.0f));
    }
};
EMBER_SCRIPT(Flicker)
