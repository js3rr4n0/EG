// Weapons, projectiles and explosives.
#include "Common.h"

using namespace ember;
using namespace ember::game;

// ============================================================== projectile ===
class Projectile : public Script {
public:
    float life = 3.0f;
    bool done = false;
    void OnCreate() override { life = P("life"); }
    void OnUpdate(float dt) override {
        life -= dt;
        if (life <= 0.0f && !done) { done = true; Destroy(entity); }
    }
    void OnTrigger(Entity other) override { Hit(other); }
    void OnCollision(Entity other) override { Hit(other); }
    void Hit(Entity other) {
        if (done) return;
        bool fromEnemy = PB("fromEnemy");
        auto& tag = other.Get<TagComponent>().tag;
        if (fromEnemy && (tag == "Enemy" || other.Has<ScriptComponent>() && other.Get<ScriptComponent>().Has("Projectile"))) return;
        if (!fromEnemy && (tag == "Player" || other.Has<ScriptComponent>() && other.Get<ScriptComponent>().Has("Projectile"))) return;
        if (auto* col = other.TryGet<SphereColliderComponent>(); col && col->isTrigger && !other.Has<HealthComponent>()) return;
        if (auto* col = other.TryGet<BoxColliderComponent>(); col && col->isTrigger && !other.Has<HealthComponent>()) return;
        done = true;
        Scene& w = World();
        glm::vec3 p = Transform().position;
        if (P("explosion") > 0.0f) Explode(w, p, P("explosion"), P("damage"));
        else w.Damage(other, P("damage"), p - glm::normalize(TryGet<RigidBodyComponent>() ? TryGet<RigidBodyComponent>()->velocity + glm::vec3(1e-4f) : glm::vec3(0, 0, 1)));
        w.SpawnEffect("Sparks", p, 0.5f);
        Destroy(entity);
    }
    static void Explode(Scene& w, const glm::vec3& p, float radius, float damage) {
        w.SpawnEffect("Fire", p, radius * 0.6f);
        w.SpawnEffect("Smoke", p, radius * 0.5f);
        w.SpawnEffect("Debris Dust", p, radius * 0.5f);
        w.Shake(std::min(1.0f, radius * 0.15f));
        Audio::Play("sounds/crumble.wav", 1.0f);
        std::vector<Entity> hit;
        for (auto [h, tf, tag] : w.Registry().view<TransformComponent, TagComponent>().each()) {
            if (!tag.active) continue;
            float d = glm::distance(tf.position, p);
            if (d > radius) continue;
            hit.push_back({h, &w});
        }
        for (auto& e : hit) {
            if (!e.Valid()) continue;
            float d = glm::distance(e.Transform().position, p);
            float k = 1.0f - d / radius;
            if (e.Has<HealthComponent>()) w.Damage(e, damage * k, p);
            else if (e.Has<DestructibleComponent>()) w.Break(e, p, 4.0f + 10.0f * k);
            if (auto* rb = e.TryGet<RigidBodyComponent>(); rb && rb->type == BodyType::Dynamic) {
                glm::vec3 dir = e.Transform().position - p + glm::vec3(0, 0.5f, 0);
                rb->velocity += glm::normalize(dir + glm::vec3(1e-4f)) * 12.0f * k;
                rb->sleeping = false;
            }
        }
    }
};
EMBER_BEHAVIOUR(Projectile,
    BehaviourInfo("Projectile", "Combat", "A flying shot (created by weapons and turrets).", "bullet")
        .Float("damage", "Damage", 10.0f, 0.0f, 1000.0f)
        .Float("life", "Lifetime", 3.0f, 0.1f, 30.0f)
        .Float("explosion", "Explosion radius", 0.0f, 0.0f, 30.0f, "0 = no explosion")
        .Bool("fromEnemy", "Fired by an enemy", false)
        .Hidden())

// ================================================================== weapon ===
// The player's gun / bow / magic: left mouse (or Ctrl) fires toward where the camera / mouse points.
class Weapon : public Script {
public:
    float cooldown = 0.0f, flash = 0.0f;
    int ammo = 0;
    void OnCreate() override { ammo = PI("ammo"); }
    glm::vec3 AimDirection(Scene& w, glm::vec3& origin) {
        Entity cam = w.PrimaryCamera();
        auto* sc = TryGet<ScriptComponent>();
        auto& tf = Transform();
        origin = tf.position + glm::vec3(0, 1.3f, 0);
        if (sc && sc->Has("TopDownCharacter")) return YawForward(tf.rotation.y);
        if (sc && sc->Has("PlatformerCharacter")) {
            float f = 1.0f;
            if (auto* sr = TryGet<SpriteRendererComponent>()) f = sr->flipX ? -1.0f : 1.0f;
            else f = std::sin(glm::radians(-tf.rotation.y)) >= 0.0f ? 1.0f : -1.0f;
            origin = tf.position + glm::vec3(0, 0.6f, 0);
            return {f, 0.0f, 0.0f};
        }
        if (!cam) return YawForward(tf.rotation.y);
        // shoot at what the centre of the screen looks at (first / third person)
        glm::vec3 cpos = cam.Transform().position;
        glm::vec3 cdir = glm::quat(glm::radians(cam.Transform().rotation)) * glm::vec3(0, 0, -1);
        Scene::RayHit hit;
        glm::vec3 target = cpos + cdir * P("range");
        if (w.Raycast(cpos + cdir * 0.3f, cdir, P("range"), hit, entity)) target = hit.point;
        if (sc && sc->Has("FirstPersonCharacter")) origin = cpos + cdir * 0.4f + glm::vec3(0, -0.15f, 0);
        return glm::normalize(target - origin);
    }
    void OnUpdate(float dt) override {
        Scene& w = World();
        cooldown -= dt;
        flash -= dt;
        auto* sc = TryGet<ScriptComponent>();
        bool shooter = sc && (sc->Has("FirstPersonCharacter") || sc->Has("ThirdPersonCharacter"));
        w.game.crosshair = shooter ? "cross" : "";
        w.game.ammo = PI("ammo") > 0 ? ammo : -1;
        if (Blocked(w)) return;
        bool trigger = PB("automatic") ? (Input::MouseDown(Mouse::Left) || Input::KeyDown(Key::LeftControl))
                                       : (Input::MousePressed(Mouse::Left) || Input::KeyPressed(Key::LeftControl));
        if (!Input::CursorLocked() && !Input::KeyDown(Key::LeftControl) && !Input::KeyPressed(Key::LeftControl)) trigger = false;
        if (!trigger || cooldown > 0.0f) return;
        if (PI("ammo") > 0 && ammo <= 0) { w.ShowMessage("Out of ammo", 1.0f); cooldown = 0.5f; return; }
        cooldown = 1.0f / std::max(P("fireRate"), 0.01f);
        if (PI("ammo") > 0) --ammo;
        glm::vec3 origin;
        glm::vec3 dir = AimDirection(w, origin);
        if (!PS("sound").empty()) Audio::Play(PS("sound"), 0.5f);
        w.SpawnEffect("Sparks", origin + dir * 0.5f, 0.25f);
        if (PI("type") == 0) {   // instant hit (rifle / laser)
            Scene::RayHit hit;
            if (w.Raycast(origin, dir, P("range"), hit, entity)) {
                if (hit.entity.Valid()) {
                    if (hit.entity.Has<HealthComponent>()) w.Damage(hit.entity, P("damage"), origin);
                    else if (hit.entity.Has<DestructibleComponent>()) w.Break(hit.entity, hit.point, 6.0f);
                    if (auto* rb = hit.entity.TryGet<RigidBodyComponent>(); rb && rb->type == BodyType::Dynamic) {
                        rb->velocity += dir * 4.0f; rb->sleeping = false;
                    }
                }
                w.SpawnEffect("Sparks", hit.point, 0.4f);
                w.SpawnEffect("Dust", hit.point, 0.25f);
                if (P("explosion") > 0.0f) Projectile::Explode(w, hit.point, P("explosion"), P("damage"));
            }
        } else {                 // physical projectile (rocket, arrow, fireball)
            Entity b = w.CreateEntity("Shot");
            b.Transform().position = origin + dir * 0.6f;
            b.Transform().scale = glm::vec3(P("size"));
            auto& mr = b.Add<MeshRendererComponent>();
            mr.mesh = "Sphere"; mr.color = PC("color"); mr.emissive = glm::vec3(PC("color")) * 5.0f; mr.unlit = true; mr.castShadows = false;
            auto& rb = b.Add<RigidBodyComponent>();
            rb.gravityScale = P("gravity"); rb.buoyancy = 0.0f; rb.velocity = dir * P("projectileSpeed");
            b.Add<SphereColliderComponent>().isTrigger = true;
            auto& sl = b.Add<ScriptComponent>().Add("Projectile");
            sl.params.num["damage"] = P("damage");
            sl.params.num["explosion"] = P("explosion");
            sl.params.num["life"] = P("range") / std::max(P("projectileSpeed"), 1.0f) + 0.5f;
        }
        flash = 0.06f;
    }
};
EMBER_BEHAVIOUR(Weapon,
    BehaviourInfo("Weapon", "Combat",
                  "Lets the player shoot with the left mouse button (or Ctrl): rifles (instant hit), rockets, arrows or "
                  "fireballs (projectiles). Damages enemies and anything with health, breaks walls.", "gun")
        .Choice("type", "Type", "Instant hit (rifle, laser)|Projectile (rocket, arrow, fireball)", 0)
        .Float("damage", "Damage", 25.0f, 0.0f, 1000.0f)
        .Float("fireRate", "Shots per second", 4.0f, 0.1f, 30.0f)
        .Bool("automatic", "Automatic (hold to fire)", true)
        .Float("range", "Range", 80.0f, 2.0f, 1000.0f)
        .Int("ammo", "Ammo (0 = infinite)", 0, 0, 9999)
        .Float("explosion", "Explosion radius", 0.0f, 0.0f, 20.0f, "0 = none. Rockets: 3-5")
        .Float("projectileSpeed", "Projectile speed", 35.0f, 1.0f, 300.0f)
        .Float("gravity", "Projectile gravity", 0.0f, 0.0f, 2.0f, "Arrows / grenades: 0.5-1")
        .Float("size", "Projectile size", 0.2f, 0.02f, 2.0f)
        .Color("color", "Projectile colour", {1.0f, 0.75f, 0.3f, 1.0f})
        .Text("sound", "Sound", "sounds/jump.wav", "", ParamType::Sound))

// =============================================================== explosive ===
class Explosive : public Script {
public:
    bool exploded = false;
    void OnDeath() override {
        if (exploded) return;
        exploded = true;
        Projectile::Explode(World(), Transform().position, P("radius"), P("damage"));
    }
};
EMBER_BEHAVIOUR(Explosive,
    BehaviourInfo("Explosive", "Combat", "Explodes when destroyed (barrels, crates of dynamite): damages and pushes everything around.", "bomb")
        .Float("radius", "Blast radius", 5.0f, 0.5f, 40.0f)
        .Float("damage", "Damage", 80.0f, 0.0f, 2000.0f)
        .Setup([](Entity e) {
            auto& h = e.GetOrAdd<HealthComponent>();
            h.maxHp = h.hp = 20.0f; h.deathEffect = "Fire";
            if (!e.Has<BoxColliderComponent>() && !e.Has<SphereColliderComponent>()) e.Add<BoxColliderComponent>();
        }))
