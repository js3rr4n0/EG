// Example gameplay scripts used by the demo scenes.
// Add your own .cpp files in game/ - every EMBER_SCRIPT shows up in the editor.
#include <ember/Ember.h>
#include <cmath>

using namespace ember;

static int g_coins = 0;

// ---------------------------------------------------------------- 3D -------
class PlayerController3D : public Script {
public:
    float speed = 7.0f, jump = 9.0f;
    void OnUpdate(float) override {
        auto* rb = TryGet<RigidBodyComponent>();
        if (!rb) return;
        glm::vec3 move(Input::AxisHorizontal(), 0.0f, -Input::AxisVertical());
        if (glm::length(move) > 0.0f) {
            move = glm::normalize(move);
            Transform().rotation.y = glm::degrees(std::atan2(-move.x, -move.z));
        }
        rb->velocity.x = move.x * speed;
        rb->velocity.z = move.z * speed;
        if (rb->grounded && Input::KeyPressed(Key::Space)) {
            rb->velocity.y = jump;
            Audio::Play("sounds/jump.wav", 0.5f);
        }
        if (Transform().position.y < -20.0f) {   // fell off the world
            Transform().position = {0, 3, 0};
            rb->velocity = glm::vec3(0);
        }
    }
};
EMBER_SCRIPT(PlayerController3D)

class CameraFollow : public Script {
public:
    glm::vec3 offset{0.0f, 7.0f, 11.0f};
    Entity target;
    void OnCreate() override { target = World().FindByName("Player"); }
    void OnUpdate(float dt) override {
        if (!target.Valid()) return;
        glm::vec3 goal = target.Transform().position + offset;
        auto& t = Transform();
        t.position = glm::mix(t.position, goal, 1.0f - std::exp(-5.0f * dt));
        glm::vec3 d = glm::normalize(target.Transform().position - t.position);
        t.rotation.x = glm::degrees(std::asin(d.y));
        t.rotation.y = glm::degrees(std::atan2(-d.x, -d.z));
        t.rotation.z = 0.0f;
    }
};
EMBER_SCRIPT(CameraFollow)

class Spinner : public Script {
public:
    float speed = 120.0f, bob = 0.25f, time = 0.0f, baseY = 0.0f;
    void OnCreate() override { baseY = Transform().position.y; time = Transform().position.x; }
    void OnUpdate(float dt) override {
        time += dt;
        Transform().rotation.y += speed * dt;
        Transform().position.y = baseY + std::sin(time * 3.0f) * bob;
    }
};
EMBER_SCRIPT(Spinner)

class Coin : public Script {
public:
    float baseY = 0.0f, time = 0.0f;
    void OnCreate() override {
        ++g_coins;
        baseY = Transform().position.y;
        time = Transform().position.x;
        Transform().rotation.y += time * 40.0f;   // de-sync neighbouring coins
    }
    void OnUpdate(float dt) override {   // spin + bob
        time += dt;
        Transform().rotation.y += 180.0f * dt;
        Transform().position.y = baseY + std::sin(time * 3.0f) * 0.15f;
    }
    void OnTrigger(Entity other) override {
        if (other.Get<TagComponent>().tag != "Player") return;
        Audio::Play("sounds/coin.wav", 0.7f);
        Destroy(entity);
        if (--g_coins == 0) EMBER_INFO("All coins collected - you win!");
        else EMBER_INFO("Coin! %d left", g_coins);
    }
    void OnDestroy() override { if (!World().Running()) g_coins = 0; }
};
EMBER_SCRIPT(Coin)

class MovingPlatform : public Script {
public:
    glm::vec3 start{0.0f};
    float time = 0.0f, distance = 4.0f, period = 4.0f;
    void OnCreate() override { start = Transform().position; }
    void OnUpdate(float dt) override {
        time += dt;
        auto* rb = TryGet<RigidBodyComponent>();
        float target = start.x + std::sin(time * 6.2831f / period) * distance;
        if (rb) rb->velocity.x = (target - Transform().position.x) / std::max(dt, 1e-4f);
        else Transform().position.x = target;
    }
};
EMBER_SCRIPT(MovingPlatform)

// ---------------------------------------------------------------- 2D -------
class PlayerController2D : public Script {
public:
    float speed = 8.0f, jump = 14.0f;
    void OnUpdate(float) override {
        auto* rb = TryGet<RigidBodyComponent>();
        if (!rb) return;
        float x = Input::AxisHorizontal();
        rb->velocity.x = x * speed;
        if (auto* sr = TryGet<SpriteRendererComponent>(); sr && x != 0.0f) sr->flipX = x < 0.0f;
        if (rb->grounded && (Input::KeyPressed(Key::Space) || Input::KeyPressed(Key::W) || Input::KeyPressed(Key::Up))) {
            rb->velocity.y = jump;
            Audio::Play("sounds/jump.wav", 0.5f);
        }
        if (!rb->grounded && !Input::KeyDown(Key::Space) && rb->velocity.y > 0.0f)   // variable jump height
            rb->velocity.y *= 0.9f;
        if (Transform().position.y < -15.0f) { Transform().position = {0, 2, 0}; rb->velocity = glm::vec3(0); }
    }
};
EMBER_SCRIPT(PlayerController2D)

class CameraFollow2D : public Script {
public:
    Entity target;
    void OnCreate() override { target = World().FindByName("Player"); }
    void OnUpdate(float dt) override {
        if (!target.Valid()) return;
        auto& t = Transform();
        glm::vec2 goal(target.Transform().position.x, target.Transform().position.y + 1.5f);
        float k = 1.0f - std::exp(-6.0f * dt);
        t.position.x += (goal.x - t.position.x) * k;
        t.position.y += (goal.y - t.position.y) * k;
    }
};
EMBER_SCRIPT(CameraFollow2D)
