#pragma once
// Helpers shared by the built-in behaviours (characters, vehicles, enemies, items).
#include <ember/Ember.h>
#include <cmath>
#include <initializer_list>
#include <string>

namespace ember::game {

inline float Wrap180(float a) { while (a > 180.0f) a -= 360.0f; while (a < -180.0f) a += 360.0f; return a; }
inline float Damp(float k, float dt) { return 1.0f - std::exp(-k * dt); }
inline glm::vec3 YawForward(float yawDeg) { float r = glm::radians(yawDeg); return {-std::sin(r), 0.0f, -std::cos(r)}; }   // engine forward (-Z)
inline float YawOf(const glm::vec3& d) { return glm::degrees(std::atan2(-d.x, -d.z)); }
inline bool IsPlayer(Entity e) { return e.Valid() && e.Get<TagComponent>().tag == "Player"; }

// Gameplay input is ignored during dialogue, cinematics and after winning / losing.
inline bool Blocked(Scene& w) {
    return w.game.freeze || w.InDialog() || w.game.result != 0 || w.game.choosingClass || w.game.battle.active || w.game.choice.open || w.game.bag.open ||
           w.game.actionProgress >= 0.0f || (bool)w.ActiveCinematic();
}

// Copy a world matrix into a Transform (position, Euler rotation, scale).
inline void SetFromMatrix(TransformComponent& t, const glm::mat4& m) {
    glm::vec3 c0(m[0]), c1(m[1]), c2(m[2]);
    glm::vec3 s(glm::length(c0), glm::length(c1), glm::length(c2));
    glm::mat3 r(c0 / std::max(s.x, 1e-6f), c1 / std::max(s.y, 1e-6f), c2 / std::max(s.z, 1e-6f));
    t.position = glm::vec3(m[3]);
    t.rotation = glm::degrees(glm::eulerAngles(glm::quat_cast(r)));
    t.scale = s;
}

// Plays the first animation clip that exists on the model ("Run", then "Walk"...).
inline void PlayAnim(Entity e, std::initializer_list<const char*> names, float speed = 1.0f, bool loop = true) {
    auto* an = e.TryGet<AnimatorComponent>();
    auto* mr = e.TryGet<MeshRendererComponent>();
    if (!an || !mr) return;
    Model* m = Assets::GetModel(mr->mesh);
    if (!m) return;
    for (const char* n : names) {
        if (n && *n && m->FindClip(n, an->clipMap) >= 0) { an->clip = n; an->speed = speed; an->loop = loop; return; }
    }
}

// Ground below a point: terrain or a collider hit.
inline bool GroundBelow(Scene& w, const glm::vec3& p, float maxDrop, float& y, Entity ignore = {}) {
    Scene::RayHit h;
    if (w.Raycast(p + glm::vec3(0, 0.5f, 0), {0, -1, 0}, maxDrop + 0.5f, h, ignore)) { y = h.point.y; return true; }
    return false;
}

// A "Camera rig" behaviour on the camera (3.5) takes over the view: characters and vehicles then leave the camera
// alone and move relative to wherever it looks. OwnCamera is the camera a controller may drive (none when rigged).
inline bool CameraRigged(Scene& w) {
    Entity cam = w.PrimaryCamera();
    return cam && cam.Has<ScriptComponent>() && cam.Get<ScriptComponent>().Has("CameraView");
}
inline Entity OwnCamera(Scene& w) { return CameraRigged(w) ? Entity() : w.PrimaryCamera(); }

// Camera helpers: every player behaviour drives the primary camera with one of these.
struct CameraRig {
    float yaw = 0.0f, pitch = -12.0f, distance = 4.5f;
    glm::vec3 focus{0.0f};
    bool init = false;

    // Third person orbit with collision (pulls in instead of clipping through walls).
    void Orbit(Scene& w, Entity cam, Entity target, float height, float dt, float sensitivity, float minDist, float maxDist,
               float shoulder = 0.45f) {
        if (!cam) return;
        glm::vec3 goal = target.Transform().position + glm::vec3(0, height, 0);
        if (!init || glm::length(goal - focus) > 12.0f) { focus = goal; yaw = target.Transform().rotation.y; init = true; }   // first frame or a teleport: cut
        if (!Blocked(w) && (Input::CursorLocked() || Input::MouseDown(Mouse::Right))) {
            glm::vec2 d = Input::MouseDelta();
            yaw -= d.x * sensitivity;
            pitch = glm::clamp(pitch - d.y * sensitivity, -70.0f, 40.0f);
        }
        if (Entity lock = w.LockTarget(); lock && IsPlayer(target)) {   // lock-on (3.4): keep the foe in front of the camera
            glm::vec3 d = lock.Transform().position - target.Transform().position;
            d.y = 0.0f;
            if (glm::length(d) > 0.8f) {
                yaw += Wrap180(YawOf(d) - yaw) * Damp(6.0f, dt);
                pitch += (-16.0f - pitch) * Damp(3.0f, dt);
            }
        }
        distance = glm::clamp(distance - Input::ScrollDelta() * 0.5f, minDist, maxDist);
        focus = glm::mix(focus, goal, Damp(14.0f, dt));
        glm::quat q(glm::radians(glm::vec3(pitch, yaw, 0.0f)));
        glm::vec3 want = focus + q * glm::vec3(shoulder, 0, distance);
        glm::vec3 dir = want - focus;
        float len = glm::length(dir);
        Scene::RayHit hit;
        if (len > 0.01f && w.Raycast(focus, dir / len, len, hit, target)) want = focus + dir / len * std::max(0.3f, hit.distance - 0.25f);
        float ground;
        if (w.TerrainHeight(want.x, want.z, ground)) want.y = std::max(want.y, ground + 0.35f);
        cam.Transform().position = want;
        cam.Transform().rotation = {pitch, yaw, 0.0f};
    }
    // Chase camera behind a vehicle; the mouse can look around, it re-centres when released.
    void Chase(Scene& w, Entity cam, Entity target, float targetYaw, float height, float dist, float dt) {
        if (!cam) return;
        glm::vec3 goal = target.Transform().position + glm::vec3(0, height, 0);
        if (!init) { focus = goal; yaw = targetYaw; init = true; }
        bool looking = Input::CursorLocked() && glm::length(Input::MouseDelta()) > 0.5f;
        if (looking && !Blocked(w)) {
            glm::vec2 d = Input::MouseDelta();
            yaw -= d.x * 0.12f;
            pitch = glm::clamp(pitch - d.y * 0.12f, -40.0f, 25.0f);
            lookTimer = 1.5f;
        } else {
            lookTimer -= dt;
            if (lookTimer <= 0.0f) { yaw += Wrap180(targetYaw - yaw) * Damp(3.0f, dt); pitch += (-10.0f - pitch) * Damp(2.0f, dt); }
        }
        focus = glm::mix(focus, goal, Damp(10.0f, dt));
        glm::quat q(glm::radians(glm::vec3(pitch, yaw, 0.0f)));
        glm::vec3 want = focus + q * glm::vec3(0, 0, dist);
        float ground;
        if (w.TerrainHeight(want.x, want.z, ground)) want.y = std::max(want.y, ground + 0.5f);
        cam.Transform().position = want;
        cam.Transform().rotation = {pitch, yaw, 0.0f};
    }
    float lookTimer = 0.0f;
};

// Interface so characters can get into vehicles without knowing their class.
class Driveable : public Script {
public:
    virtual void Enter(Entity driver) = 0;
    bool occupied = false;
};

// The behaviour instance of a given type on an entity (nullptr if absent).
template <typename T> T* FindBehaviour(Entity e, const char* type) {
    auto* sc = e.TryGet<ScriptComponent>();
    if (!sc) return nullptr;
    auto* sl = sc->Find(type);
    return sl && sl->instance ? dynamic_cast<T*>(sl->instance) : nullptr;
}

// Nearest entity having a behaviour within a radius.
inline Entity NearestWith(Scene& w, const char* type, const glm::vec3& p, float radius, Entity ignore = {}) {
    Entity best;
    float bd = radius;
    for (auto [h, sc, tf, tag] : w.Registry().view<ScriptComponent, TransformComponent, TagComponent>().each()) {
        if (!tag.active || !sc.Has(type) || (ignore.Valid() && h == ignore.Handle())) continue;
        float d = glm::distance(tf.position, p);
        if (d < bd) { bd = d; best = Entity(h, &w); }
    }
    return best;
}

// Standard physics body for characters (keeps upright, climbs steps).
inline void SetupCharacter(Entity e, float height = 1.8f, float radius = 0.3f) {
    auto& rb = e.GetOrAdd<RigidBodyComponent>();
    rb.type = BodyType::Dynamic;
    rb.friction = 0.0f;
    rb.stepHeight = 0.45f;
    rb.freezeRotation = true;
    auto& bc = e.GetOrAdd<BoxColliderComponent>();
    bc.halfExtents = {radius, height * 0.5f, radius};
    bc.offset = {0, height * 0.5f, 0};
    bc.isTrigger = false;
}

} // namespace ember::game
