// Items, pickups and level pieces: collectibles, keys, doors, checkpoints, goals, hazards, platforms...
#include "Common.h"

using namespace ember;
using namespace ember::game;

namespace {
void SetupTrigger(Entity e, float radius) {
    if (!e.Has<SphereColliderComponent>() && !e.Has<BoxColliderComponent>()) {
        auto& sc = e.Add<SphereColliderComponent>();
        sc.radius = radius;
        sc.isTrigger = true;
    } else if (auto* sc = e.TryGet<SphereColliderComponent>()) sc->isTrigger = true;
    else e.Get<BoxColliderComponent>().isTrigger = true;
}
// Spin + bob used by pickups.
struct Floaty {
    float baseY = 0.0f, t = 0.0f;
    void Init(TransformComponent& tf) { baseY = tf.position.y; t = tf.position.x * 1.7f + tf.position.z; }
    void Update(TransformComponent& tf, float dt, float spin, float bob) {
        t += dt;
        tf.rotation.y += spin * dt;
        tf.position.y = baseY + std::sin(t * 2.6f) * bob;
    }
};
} // namespace

// ============================================================ collectible ===
class Collectible : public Script {
public:
    Floaty f;
    bool taken = false;
    void OnCreate() override { f.Init(Transform()); }
    void OnUpdate(float dt) override { f.Update(Transform(), dt, P("spin"), P("bob")); }
    void OnTrigger(Entity other) override {
        if (taken || !IsPlayer(other)) return;
        taken = true;
        Scene& w = World();
        w.AddScore(PI("score"));
        w.game.collectiblesTaken++;
        if (!PS("item").empty()) w.GiveItem(PS("item"));
        if (!PS("sound").empty()) Audio::Play(PS("sound"), 0.8f);
        if (!PS("effect").empty()) w.SpawnEffect(PS("effect"), Transform().position, 0.6f);
        if (!PS("message").empty()) w.ShowMessage(PS("message"), 2.5f);
        Destroy(entity);
    }
};
EMBER_BEHAVIOUR(Collectible,
    BehaviourInfo("Collectible", "Items",
                  "Coins, gems, relics, stars... Spins, and the player picks it up by touching it: adds points, plays a "
                  "sound. Rules can react with \"All collected\".", "coin")
        .Int("score", "Points", 1, 0, 1000)
        .Float("spin", "Spin speed", 120.0f, 0.0f, 720.0f, "Degrees per second")
        .Float("bob", "Bob height", 0.15f, 0.0f, 1.0f)
        .Text("sound", "Sound", "sounds/coin.wav", "", ParamType::Sound)
        .Text("effect", "Effect", "Sparks", "Particle effect when picked up")
        .Text("item", "Gives item", "", "Optional: name of an item the player gets (e.g. Gold key)")
        .Text("message", "Message", "", "Optional text shown when picked up")
        .Setup([](Entity e) {
            e.Get<TagComponent>().tag = "Collectible";
            SetupTrigger(e, 0.9f);
        }))

// ============================================================ health pickup ===
class HealthPickup : public Script {
public:
    Floaty f;
    void OnCreate() override { f.Init(Transform()); }
    void OnUpdate(float dt) override { f.Update(Transform(), dt, 90.0f, 0.12f); }
    void OnTrigger(Entity other) override {
        if (!IsPlayer(other)) return;
        auto* h = other.TryGet<HealthComponent>();
        if (!h || h->hp >= h->maxHp) return;
        World().Damage(other, -P("amount"));
        Audio::Play("sounds/coin.wav", 0.6f);
        World().SpawnEffect("Sparks", Transform().position, 0.5f);
        Destroy(entity);
    }
};
EMBER_BEHAVIOUR(HealthPickup,
    BehaviourInfo("Health pickup", "Items", "Heals the player when touched (only if hurt).", "heart")
        .Float("amount", "Heals", 35.0f, 1.0f, 500.0f)
        .Setup([](Entity e) { SetupTrigger(e, 0.9f); }))

// ===================================================================== key ===
class KeyItem : public Collectible {};
EMBER_BEHAVIOUR(KeyItem,
    BehaviourInfo("Key", "Items",
                  "An item the player collects to open doors (a Door with the same key name opens only for them).", "key")
        .Int("score", "Points", 0, 0, 1000)
        .Float("spin", "Spin speed", 90.0f, 0.0f, 720.0f)
        .Float("bob", "Bob height", 0.15f, 0.0f, 1.0f)
        .Text("sound", "Sound", "sounds/coin.wav", "", ParamType::Sound)
        .Text("effect", "Effect", "Sparks")
        .Text("item", "Key name", "Gold key", "Doors that need this name will open")
        .Text("message", "Message", "You found a key!")
        .Setup([](Entity e) { SetupTrigger(e, 0.9f); }))

// ==================================================================== door ===
class Door : public Script {
public:
    bool open = false;
    float closeTimer = 0.0f;
    glm::vec3 closedPos{0.0f}, closedRot{0.0f};
    void OnCreate() override { closedPos = Transform().position; closedRot = Transform().rotation; }
    glm::vec3 OpenOffset() const {
        int mode = PI("mode");
        glm::vec3 s = glm::abs(entity.GetScene()->Registry().get<TransformComponent>(entity.Handle()).scale);
        if (mode == 0) return {0.0f, s.y * 0.98f, 0.0f};         // slides up
        if (mode == 1) return {0.0f, -s.y * 0.98f, 0.0f};        // sinks into the floor
        return glm::vec3(0.0f);
    }
    void SetOpen(bool o) {
        if (o == open) return;
        open = o;
        Scene& w = World();
        int mode = PI("mode");
        glm::vec3 move = OpenOffset() * (o ? 1.0f : -1.0f);
        glm::vec3 rot = mode == 2 ? glm::vec3(0, P("swingAngle") * (o ? 1.0f : -1.0f), 0) : glm::vec3(0.0f);
        w.Tween(entity, move, rot, P("time"));
        if (!PS("sound").empty()) Audio::Play(PS("sound"), 0.7f);
        if (o) closeTimer = P("closeAfter");
    }
    void OnUpdate(float dt) override {
        Scene& w = World();
        Entity p = w.Player();
        if (!p) return;
        float d = glm::distance(p.Transform().position, closedPos);
        bool near = d < P("radius");
        std::string need = PS("needsItem");
        bool allowed = need.empty() || w.HasItem(need);
        int how = PI("opensWhen");
        if (!open && near) {
            if (how == 0 && allowed) SetOpen(true);
            else if (how == 1) {
                w.hudPrompt = allowed ? "E   Open" : std::string(GT("Locked")) + " (" + GT(need) + ")";
                if (Input::KeyPressed(Key::E) && !Blocked(w)) {
                    if (allowed) SetOpen(true); else w.ShowMessage(std::string(GT("You need:")) + " " + GT(need), 2.0f);
                }
            } else if (how == 0 && !allowed && !warned) { w.ShowMessage(std::string(GT("You need:")) + " " + GT(need), 2.0f); warned = true; }
        }
        if (!near) warned = false;
        if (open && P("closeAfter") > 0.0f && !near) {
            closeTimer -= dt;
            if (closeTimer <= 0.0f) SetOpen(false);
        }
    }
    bool warned = false;
};
EMBER_BEHAVIOUR(Door,
    BehaviourInfo("Door", "Level",
                  "Opens by sliding, sinking or swinging when the player comes close or presses E. Can require a key.", "door")
        .Choice("mode", "How it opens", "Slides up|Sinks into the floor|Swings", 0)
        .Choice("opensWhen", "Opens when", "Player comes close|Player presses E", 0)
        .Text("needsItem", "Needs key", "", "Name of the key item, empty = always opens")
        .Float("radius", "Distance", 3.0f, 0.5f, 15.0f)
        .Float("time", "Opening time", 1.2f, 0.1f, 10.0f, "Seconds")
        .Float("swingAngle", "Swing angle", 95.0f, -180.0f, 180.0f)
        .Float("closeAfter", "Close after", 0.0f, 0.0f, 60.0f, "Seconds after the player leaves, 0 = stays open")
        .Text("sound", "Sound", "sounds/crumble.wav", "", ParamType::Sound)
        .Setup([](Entity e) {
            if (!e.Has<BoxColliderComponent>()) e.Add<BoxColliderComponent>();
            if (auto* rb = e.TryGet<RigidBodyComponent>()) rb->type = BodyType::Kinematic;
        }))

// ============================================================== checkpoint ===
class Checkpoint : public Script {
public:
    bool reached = false;
    void OnTrigger(Entity other) override {
        if (reached || !IsPlayer(other)) return;
        reached = true;
        Scene& w = World();
        w.game.checkpoint = Transform().position + glm::vec3(0, 0.3f, 0);
        w.game.hasCheckpoint = true;
        w.ShowMessage(PS("message"), 2.0f);
        w.SpawnEffect("Sparks", Transform().position + glm::vec3(0, 1, 0), 0.8f);
        Audio::Play("sounds/coin.wav", 0.6f);
        if (auto* mr = TryGet<MeshRendererComponent>()) mr->emissive = glm::vec3(0.2f, 1.2f, 0.4f);
        if (PB("heal")) if (auto* h = other.TryGet<HealthComponent>()) h->hp = h->maxHp;
    }
};
EMBER_BEHAVIOUR(Checkpoint,
    BehaviourInfo("Checkpoint", "Level", "When the player dies they come back here. Lights up when reached.", "flag")
        .Text("message", "Message", "Checkpoint!")
        .Bool("heal", "Refill health", true)
        .Setup([](Entity e) { SetupTrigger(e, 1.5f); }))

// ==================================================================== goal ===
class Goal : public Script {
public:
    void OnTrigger(Entity other) override {
        if (!IsPlayer(other)) return;
        Scene& w = World();
        int need = PI("needsCollectibles");
        if (need > 0 && w.game.collectiblesTaken < need) {
            w.ShowMessage(std::string(GT("Collect")) + " " + std::to_string(need - w.game.collectiblesTaken) + " " + GT("more first!"), 2.0f);
            return;
        }
        if (!PS("nextScene").empty()) { w.game.nextScene = PS("nextScene"); return; }
        w.Win(PS("message"));
    }
    void OnUpdate(float dt) override { Transform().rotation.y += P("spin") * dt; }
};
EMBER_BEHAVIOUR(Goal,
    BehaviourInfo("Goal / finish", "Level",
                  "Reaching it wins the game (or loads the next level). Can require collecting things first.", "trophy")
        .Text("message", "Win message", "Level complete!")
        .Int("needsCollectibles", "Needs collectibles", 0, 0, 1000, "0 = no requirement")
        .Text("nextScene", "Next level", "", "Scene file to load instead of winning (e.g. scenes/level2.scene.json)")
        .Float("spin", "Spin", 45.0f, 0.0f, 360.0f)
        .Setup([](Entity e) { SetupTrigger(e, 1.5f); }))

// ============================================================ damage zone ===
class DamageZone : public Script {
public:
    void OnUpdate(float dt) override {
        Scene& w = World();
        Entity p = w.Player();
        if (!p) return;
        // inside the zone (uses the collider shape)
        glm::vec3 pp = p.Transform().position + glm::vec3(0, 0.5f, 0);
        auto& tf = Transform();
        bool inside = false;
        if (auto* b = TryGet<BoxColliderComponent>()) {
            glm::mat3 R = glm::mat3_cast(glm::quat(glm::radians(tf.rotation)));
            glm::vec3 local = glm::transpose(R) * (pp - (tf.position + R * (b->offset * tf.scale)));
            glm::vec3 half = b->halfExtents * glm::abs(tf.scale) + 0.35f;
            inside = std::abs(local.x) < half.x && std::abs(local.y) < half.y && std::abs(local.z) < half.z;
        } else inside = glm::distance(pp, tf.position) < 1.5f * std::max(tf.scale.x, tf.scale.z);
        if (!inside) return;
        if (PB("instantKill")) w.Damage(p, 1e6f, tf.position);
        else w.Damage(p, P("damage"), tf.position);
        if (PB("bounce")) if (auto* rb = p.TryGet<RigidBodyComponent>()) rb->velocity.y = std::max(rb->velocity.y, 7.0f);
        (void)dt;
    }
};
EMBER_BEHAVIOUR(DamageZone,
    BehaviourInfo("Damage zone", "Level", "Lava, spikes, poison, fire pits: hurts the player inside it.", "skull")
        .Float("damage", "Damage per hit", 20.0f, 1.0f, 500.0f, "The player is briefly invulnerable after each hit")
        .Bool("instantKill", "Instant kill", false)
        .Bool("bounce", "Bounce the player up", true)
        .Setup([](Entity e) {
            auto& b = e.GetOrAdd<BoxColliderComponent>();
            b.isTrigger = true;
        }))

// ================================================================ jump pad ===
class JumpPad : public Script {
public:
    void OnTrigger(Entity other) override {
        auto* rb = other.TryGet<RigidBodyComponent>();
        if (!rb || rb->type != BodyType::Dynamic) return;
        float g = std::abs(World().gravity.y) * rb->gravityScale;
        rb->velocity.y = std::sqrt(2.0f * g * P("height"));
        rb->sleeping = false;
        Audio::Play("sounds/jump.wav", 0.7f);
        World().SpawnEffect("Dust", Transform().position, 0.6f);
    }
};
EMBER_BEHAVIOUR(JumpPad,
    BehaviourInfo("Jump pad", "Level", "Launches whatever touches it into the air.", "up")
        .Float("height", "Launch height", 6.0f, 0.5f, 60.0f, "Metres")
        .Setup([](Entity e) {
            auto& b = e.GetOrAdd<BoxColliderComponent>();
            b.isTrigger = true;
            b.halfExtents = {0.5f, 0.9f, 0.5f};
        }))

// ============================================================== teleporter ===
class Teleporter : public Script {
public:
    float cooldown = 0.0f;
    void OnUpdate(float dt) override { cooldown -= dt; Transform().rotation.y += 60.0f * dt; }
    void OnTrigger(Entity other) override {
        if (cooldown > 0.0f || !IsPlayer(other)) return;
        Entity target = World().FindByName(PS("target"));
        if (!target) { World().ShowMessage("Teleporter target '" + PS("target") + "' not found", 2.0f); return; }
        other.Transform().position = target.Transform().position + glm::vec3(0, 0.3f, 0);
        if (auto* rb = other.TryGet<RigidBodyComponent>()) rb->velocity = glm::vec3(0.0f);
        if (auto* t = FindBehaviour<Teleporter>(target, "Teleporter")) t->cooldown = 1.0f;
        World().SpawnEffect("Sparks", target.Transform().position + glm::vec3(0, 1, 0), 1.0f);
        Audio::Play("sounds/jump.wav", 0.6f);
    }
};
EMBER_BEHAVIOUR(Teleporter,
    BehaviourInfo("Teleporter", "Level", "Moves the player to another object (type its name).", "portal")
        .Text("target", "Destination object", "", "Name of the object to arrive at", ParamType::Entity)
        .Setup([](Entity e) { SetupTrigger(e, 1.0f); }))

// ================================================================= portal ===
// A ring you walk through to come out of another portal (keeps your speed and turns you the right way), or into
// another level. Portals named in each other's "Leads to" make a two-way pair.
class Portal : public Script {
public:
    float cooldown = 0.0f, t = 0.0f;
    Entity glow;   // light and sparks in the middle of the ring
    void OnCreate() override {
        auto& mr = entity.GetOrAdd<MeshRendererComponent>();
        if (mr.mesh.empty()) mr.mesh = "Portal";
        glm::vec3 c = glm::vec3(PC("color"));
        glow = World().CreateEntity("__portal_glow");
        glow.Get<TagComponent>().tag = "__internal";
        auto& pl = glow.Add<PointLightComponent>();
        pl.color = c;
        pl.intensity = 3.0f;
        pl.range = 8.0f;
        auto& pe = glow.Add<ParticleEmitterComponent>();
        ApplyParticlePreset(pe, "Portal");
        pe.startColor = glm::vec4(glm::mix(c, glm::vec3(1.0f), 0.4f), 1.0f);
        pe.endColor = glm::vec4(c, 0.0f);
    }
    void OnDestroy() override { if (glow) World().DestroyEntity(glow); }
    void OnUpdate(float dt) override {
        t += dt;
        cooldown -= dt;
        if (glow) {
            auto& tr = Transform();
            glow.Transform().position = tr.position + glm::vec3(0.0f, 1.6f * std::abs(tr.scale.y), 0.0f);
            glow.Transform().rotation = tr.rotation;
            if (auto* pl = glow.TryGet<PointLightComponent>()) pl->intensity = 3.0f + std::sin(t * 3.1f) * 0.6f + std::sin(t * 7.3f) * 0.3f;
        }
        if (cooldown > 0.0f) return;
        Scene& w = World();
        Entity p = w.Player();
        if (!p) return;
        auto& tr = Transform();
        glm::vec3 rel = p.Transform().position - tr.position;
        float yaw = glm::radians(tr.rotation.y);
        glm::vec3 right(std::cos(yaw), 0.0f, -std::sin(yaw)), fwd(-std::sin(yaw), 0.0f, -std::cos(yaw));
        float s = std::abs(tr.scale.x);
        if (std::abs(glm::dot(rel, right)) > 1.1f * s || std::abs(glm::dot(rel, fwd)) > 0.45f || rel.y < -0.5f || rel.y > 2.6f * s) return;
        Go(p, fwd);
    }
    void Go(Entity p, const glm::vec3& myFwd) {
        Scene& w = World();
        auto& tr = Transform();
        std::string level = PS("level");
        Entity dest = w.FindByName(PS("destination"));
        w.SpawnEffect("Sparks", tr.position + glm::vec3(0, 1.6f, 0), 1.0f);
        Audio::Play("sounds/jump.wav", 0.7f);
        if (!dest && !level.empty()) { w.game.nextScene = level; cooldown = 3.0f; return; }
        if (!dest) { w.ShowMessage("This portal leads nowhere yet: set \"Leads to\"", 2.0f); cooldown = 2.0f; return; }
        auto& dt = dest.Transform();
        float dYaw = glm::radians(dt.rotation.y);
        glm::vec3 dFwd(-std::sin(dYaw), 0.0f, -std::cos(dYaw));
        // come out on the side you were walking toward: you entered against my forward or along it
        glm::vec3 vel = p.Has<RigidBodyComponent>() ? p.Get<RigidBodyComponent>().velocity : glm::vec3(0.0f);
        float along = glm::dot(vel, myFwd);
        glm::vec3 out = along >= 0.0f ? dFwd : -dFwd;
        float turn = dt.rotation.y - tr.rotation.y;
        p.Transform().position = dt.position + out * 1.4f + glm::vec3(0, 0.15f, 0);
        p.Transform().rotation.y += turn;
        if (auto* rb = p.TryGet<RigidBodyComponent>()) {
            glm::quat q = glm::angleAxis(glm::radians(turn), glm::vec3(0, 1, 0));
            rb->velocity = PB("keepSpeed") ? q * rb->velocity : glm::vec3(0.0f);
        }
        if (auto* other = FindBehaviour<Portal>(dest, "Portal")) other->cooldown = 1.0f;
        if (auto* tp = FindBehaviour<Teleporter>(dest, "Teleporter")) tp->cooldown = 1.0f;
        cooldown = 1.0f;
        w.SpawnEffect("Sparks", dt.position + glm::vec3(0, 1.6f, 0), 1.2f);
        w.NotifyRules(entity, RuleTrigger::PlayerInteracts);
    }
};
EMBER_BEHAVIOUR(Portal,
    BehaviourInfo("Portal", "Level",
                  "Walk through the ring and come out of another portal (two portals that name each other make a pair), keeping "
                  "your speed. Or leave \"Leads to\" empty and choose a level to travel to another level.", "portal")
        .Text("destination", "Leads to", "", "Name of the other portal (or any object)", ParamType::Entity)
        .Text("level", "Or a level", "", "levels/forest.scene.json - used when \"Leads to\" is empty")
        .Color("color", "Glow colour", {0.4f, 0.6f, 1.0f, 1.0f})
        .Bool("keepSpeed", "Keep your speed", true))

// ================================================================ spinner ===
class Spinner : public Script {
public:
    Floaty f;
    void OnCreate() override { f.Init(Transform()); }
    void OnUpdate(float dt) override {
        glm::vec3 axis = PV("axisSpeed");
        Transform().rotation += axis * dt;
        if (P("bob") > 0.0f) { f.t += dt; Transform().position.y = f.baseY + std::sin(f.t * 2.6f) * P("bob"); }
    }
};
EMBER_BEHAVIOUR(Spinner,
    BehaviourInfo("Rotator", "Movement", "Rotates forever (fans, coins, windmills, planets). Optional bobbing.", "rotate")
        .Vec3("axisSpeed", "Rotation speed", {0, 120, 0}, "Degrees per second around X, Y, Z")
        .Float("bob", "Bob height", 0.0f, 0.0f, 2.0f))

// ========================================================= moving platform ===
class MovingPlatform : public Script {
public:
    glm::vec3 start{0.0f}, prev{0.0f};
    float time = 0.0f;
    void OnCreate() override { start = prev = Transform().position; }
    void OnUpdate(float dt) override {
        time += dt;
        float period = std::max(P("period"), 0.1f);
        float k = PB("pingPong") ? 0.5f - 0.5f * std::cos(time * 6.2831f / period) : std::fmod(time / period, 1.0f);
        glm::vec3 off = PV("offset");
        if (glm::length(off) < 1e-4f) off = {P("distance"), 0, 0};   // 2.x scenes
        glm::vec3 pos = start + off * k;
        glm::vec3 delta = pos - Transform().position;
        Transform().position = pos;
        if (auto* rb = TryGet<RigidBodyComponent>(); rb && rb->type != BodyType::Static) rb->velocity = delta / std::max(dt, 1e-4f);
        // carry whoever stands on top
        Scene& w = World();
        glm::vec3 half = glm::abs(Transform().scale) * 0.5f;
        for (auto [h, rb, tf, tag] : w.Registry().view<RigidBodyComponent, TransformComponent, TagComponent>().each()) {
            if (h == entity.Handle() || !tag.active || rb.type != BodyType::Dynamic || !rb.grounded) continue;
            glm::vec3 d = tf.position - pos;
            if (std::abs(d.x) <= half.x + 0.3f && std::abs(d.z) <= half.z + 0.3f && d.y > 0.0f && d.y < half.y + 0.6f)
                tf.position += delta;
        }
    }
};
EMBER_BEHAVIOUR(MovingPlatform,
    BehaviourInfo("Moving platform", "Movement", "Moves back and forth (lifts, platforms, sliding walls) and carries the player.", "move")
        .Vec3("offset", "Moves by", {4, 0, 0}, "Metres from the start position")
        .Float("period", "Time for a full trip", 4.0f, 0.2f, 60.0f, "Seconds")
        .Bool("pingPong", "Back and forth", true, "Off = loops from the start")
        .Float("distance", "Distance (legacy)", 0.0f, 0.0f, 50.0f)
        .Setup([](Entity e) {
            auto& rb = e.GetOrAdd<RigidBodyComponent>();
            rb.type = BodyType::Kinematic;
            if (!e.Has<BoxColliderComponent>()) e.Add<BoxColliderComponent>();
        }))

// ================================================================== flicker ===
class Flicker : public Script {
public:
    float base = -1.0f, t = 0.0f;
    void OnUpdate(float dt) override {
        auto* l = TryGet<PointLightComponent>();
        if (!l) return;
        if (base < 0.0f) base = l->intensity;
        t += dt * P("speed");
        float amt = P("amount");
        l->intensity = base * (1.0f - amt + amt * (0.5f + 0.5f * std::sin(t * 13.0f) * std::sin(t * 7.3f + 1.0f)));
    }
};
EMBER_BEHAVIOUR(Flicker,
    BehaviourInfo("Flickering light", "Effects", "Torches, fires, broken lamps: the light flickers.", "fire")
        .Float("amount", "Amount", 0.3f, 0.0f, 1.0f)
        .Float("speed", "Speed", 1.0f, 0.1f, 5.0f))

// ================================================================== spawner ===
class Spawner : public Script {
public:
    float timer = 0.0f;
    std::vector<Entity> alive;
    uint32_t rng = 1;
    void OnCreate() override { rng = (uint32_t)entity.ID() | 1u; timer = P("interval") * 0.5f; }
    void OnUpdate(float dt) override {
        Scene& w = World();
        alive.erase(std::remove_if(alive.begin(), alive.end(), [](Entity& e) { return !e.Valid(); }), alive.end());
        if ((int)alive.size() >= PI("maxAlive")) return;
        if (PI("total") > 0 && spawned >= PI("total")) return;
        timer -= dt;
        if (timer > 0.0f) return;
        timer = P("interval");
        Entity tpl = w.FindByName(PS("template"));
        if (!tpl) return;
        Entity c = w.Duplicate(tpl);
        c.Get<TagComponent>().active = true;
        rng = noise::Hash(rng);
        float a = noise::Rand01(rng) * 6.2831f;
        rng = noise::Hash(rng);
        float r = noise::Rand01(rng) * P("radius");
        glm::vec3 pos = Transform().position + glm::vec3(std::cos(a) * r, 0.0f, std::sin(a) * r);
        float g;
        if (w.TerrainHeight(pos.x, pos.z, g)) pos.y = std::max(pos.y, g);
        c.Transform().position = pos;
        alive.push_back(c);
        spawned++;
        if (!PS("effect").empty()) w.SpawnEffect(PS("effect"), pos + glm::vec3(0, 0.5f, 0), 0.8f);
    }
    int spawned = 0;
};
EMBER_BEHAVIOUR(Spawner,
    BehaviourInfo("Spawner", "Level",
                  "Creates copies of an object every few seconds (enemy waves, falling rocks, traffic). Tip: make the "
                  "original object inactive so only the copies appear.", "spawn")
        .Text("template", "Object to copy", "", "Name of the object", ParamType::Entity)
        .Float("interval", "Every (seconds)", 4.0f, 0.1f, 120.0f)
        .Int("maxAlive", "Max at once", 5, 1, 200)
        .Int("total", "Total (0 = endless)", 0, 0, 10000)
        .Float("radius", "Spread radius", 3.0f, 0.0f, 100.0f)
        .Text("effect", "Spawn effect", "Sparks"))

// ============================================================ legacy names ===
class Coin : public Collectible {};
EMBER_BEHAVIOUR(Coin, BehaviourInfo(*ScriptRegistry::Info("Collectible")).Hidden())
class Relic : public Collectible {};
EMBER_BEHAVIOUR(Relic, BehaviourInfo(*ScriptRegistry::Info("Collectible")).Hidden())
class ObjectiveTrigger : public Script {
public:
    void OnTrigger(Entity other) override {
        if (!IsPlayer(other)) return;
        int relics = (int)World().FindAllWithTag("Relic").size();
        if (relics > 0) World().hudObjective = "Collect the ancient relics (" + std::to_string(relics) + " left)";
        Destroy(entity);
    }
};
EMBER_BEHAVIOUR(ObjectiveTrigger, BehaviourInfo("Objective trigger (legacy)", "Level", "").Hidden())
