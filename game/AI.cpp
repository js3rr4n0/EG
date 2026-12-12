// Characters controlled by the game: animals, enemies, turrets, people to talk to, pedestrians.
#include "Common.h"

using namespace ember;
using namespace ember::game;

namespace {
float Rand(uint32_t& rng) { rng = noise::Hash(rng + 0x9e3779b9u); return noise::Rand01(rng); }

// Steering for ground characters without a navmesh: go toward a point, slide around obstacles.
glm::vec3 Steer(Scene& w, Entity self, const glm::vec3& from, const glm::vec3& to, float probe) {
    glm::vec3 d = to - from;
    d.y = 0.0f;
    if (glm::length(d) < 1e-3f) return glm::vec3(0.0f);
    d = glm::normalize(d);
    Scene::RayHit hit;
    glm::vec3 eye = from + glm::vec3(0, 0.6f, 0);
    if (!w.Raycast(eye, d, probe, hit, self) || hit.terrain || (hit.entity.Valid() && hit.entity.Has<RigidBodyComponent>() &&
                                                               hit.entity.Get<RigidBodyComponent>().type == BodyType::Dynamic))
        return d;
    // try 45 / 90 degrees left and right
    for (float a : {45.0f, -45.0f, 90.0f, -90.0f, 135.0f, -135.0f}) {
        glm::vec3 alt = glm::rotate(glm::quat(glm::radians(glm::vec3(0, a, 0))), d);
        if (!w.Raycast(eye, alt, probe, hit, self)) return alt;
    }
    return -d;
}

bool CanSee(Scene& w, Entity self, Entity target, float range) {
    glm::vec3 a = self.Transform().position + glm::vec3(0, 1.2f, 0), b = target.Transform().position + glm::vec3(0, 1.0f, 0);
    float d = glm::distance(a, b);
    if (d > range) return false;
    Scene::RayHit hit;
    if (!w.Raycast(a, b - a, d, hit, self)) return true;
    return hit.entity == target;
}

// Objects face -Z; imported models that face +Z are turned by the renderer (MeshRenderer::front).
float FacingFor(Entity, const glm::vec3& dir) { return YawOf(dir); }
} // namespace

// ================================================================ wanderer ===
class Wanderer : public Script {
public:
    glm::vec3 home{0.0f}, goal{0.0f};
    float wait = 0.0f, facing = 0.0f;
    uint32_t rng = 1;
    void OnCreate() override { home = goal = Transform().position; rng = (uint32_t)entity.ID() | 1u; facing = Transform().rotation.y; }
    void OnUpdate(float dt) override {
        auto& t = Transform();
        glm::vec3 to = goal - t.position;
        to.y = 0.0f;
        if (glm::length(to) < 0.4f || wait > 0.0f) {
            PlayAnim(entity, {PS("animIdle").c_str(), "Idle", "Survey"});
            wait -= dt;
            if (wait <= 0.0f && glm::length(to) < 0.4f) {
                wait = 1.5f + Rand(rng) * P("pause");
                float a = Rand(rng) * 6.2831f, r = Rand(rng) * P("radius");
                goal = home + glm::vec3(std::cos(a) * r, 0.0f, std::sin(a) * r);
            }
        } else {
            glm::vec3 d = glm::normalize(to);
            facing += Wrap180(FacingFor(entity, d) - facing) * std::min(1.0f, 5.0f * dt);
            t.position += d * P("speed") * dt;
            PlayAnim(entity, {PS("animWalk").c_str(), "Walk"});
        }
        t.rotation.y = facing;
        float ground;
        if (World().TerrainHeight(t.position.x, t.position.z, ground)) t.position.y = ground;
    }
};
EMBER_BEHAVIOUR(Wanderer,
    BehaviourInfo("Wandering animal", "Characters", "Walks around its starting point, stops, looks around. For animals and ambient life.", "paw")
        .Float("radius", "Wander radius", 12.0f, 1.0f, 100.0f)
        .Float("speed", "Speed", 1.4f, 0.1f, 10.0f)
        .Float("pause", "Pause time", 4.0f, 0.0f, 30.0f)
        .Text("animWalk", "Walk animation", "Walk")
        .Text("animIdle", "Idle animation", "Survey"))

// =================================================================== enemy ===
// Patrols / wanders, chases the nearest foe of its team on sight (the player, for things tagged Enemy) and attacks.
// With an Abilities component it fights with those (swords, guns, spells); without one it hits up close.
class Enemy : public Script {
public:
    glm::vec3 home{0.0f}, goal{0.0f};
    float facing = 0.0f, attackTimer = 0.0f, wait = 0.0f, lostTimer = 0.0f, strike = 0.0f, look = 0.0f;
    bool chasing = false;
    Entity foe, seen;
    uint32_t rng = 1;
    void OnCreate() override {
        home = goal = Transform().position; rng = (uint32_t)entity.ID() | 1u; facing = Transform().rotation.y;
        look = (float)(rng % 10) * 0.02f;   // spread the looking over frames
    }
    // How close it wants to be: the longest reach of its abilities (or the attack range).
    float Reach(Scene& w) {
        auto* c = TryGet<AbilitiesComponent>();
        float r = 0.0f;
        if (c) for (size_t i = 0; i < c->list.size(); ++i) {
            const AbilityDef& a = c->list[i];
            if (!a.realTime || a.damage <= 0.0f || (AbilityKind)a.kind == AbilityKind::Self) continue;
            float ar = (AbilityKind)a.kind == AbilityKind::Area ? std::max(a.radius, 1.0f) : (AbilityKind)a.kind == AbilityKind::Dash ? a.range * 0.8f : a.range;
            r = std::max(r, std::min(ar, P("sightRange")));
        }
        (void)w;
        return r > 0.0f ? r * 0.85f : P("attackRange");
    }
    bool Attack(Scene& w, Entity target, float dist) {
        auto* c = TryGet<AbilitiesComponent>();
        if (!c || c->list.empty()) {
            if (attackTimer > 0.0f) return false;
            attackTimer = P("attackCooldown");
            w.Hurt(target, P("damage"), "Physical", entity, Transform().position);
            if (!PS("attackSound").empty()) Audio::Play(PS("attackSound"), 0.6f);
            return true;
        }
        if (c->busy > 0.0f) return false;
        for (size_t i = 0; i < c->list.size(); ++i) {
            const AbilityDef& a = c->list[i];
            if (!a.realTime || (AbilityKind)a.kind == AbilityKind::Self) continue;
            float reach = (AbilityKind)a.kind == AbilityKind::Area ? std::max(a.radius, 1.0f) : a.range;
            if (dist > reach + 0.3f || !w.CanUseAbility(entity, (int)i)) continue;
            return w.UseAbility(entity, (int)i, target);
        }
        // heal itself when hurt
        if (auto* h = TryGet<HealthComponent>(); h && h->hp < h->maxHp * 0.4f)
            for (size_t i = 0; i < c->list.size(); ++i)
                if ((AbilityKind)c->list[i].kind == AbilityKind::Self && w.CanUseAbility(entity, (int)i)) return w.UseAbility(entity, (int)i);
        return false;
    }
    void OnUpdate(float dt) override {
        Scene& w = World();
        auto& tf = Transform();
        auto* rb = TryGet<RigidBodyComponent>();
        if (auto* h = TryGet<HealthComponent>(); h && h->dead) return;
        if (w.Stunned(entity)) { if (rb) { rb->velocity.x = rb->velocity.z = 0.0f; } return; }   // stunned / frozen (3.8)
        if (auto* c = TryGet<AbilitiesComponent>()) c->playerKeys = false;
        if (foe && (!foe.Get<TagComponent>().active || (foe.TryGet<HealthComponent>() && foe.Get<HealthComponent>().dead) || !w.Hostile(entity, foe))) foe = {};
        // looking around casts rays: a few times a second is enough (3.6)
        if ((look -= dt) <= 0.0f) { look = 0.2f; seen = w.NearestHostile(entity, P("sightRange"), true); }
        if (seen && (!seen.Valid() || !seen.Get<TagComponent>().active || (seen.TryGet<HealthComponent>() && seen.Get<HealthComponent>().dead))) seen = {};
        if (seen) { foe = seen; chasing = true; lostTimer = 4.0f; }
        else if (chasing && (lostTimer -= dt) <= 0.0f) { chasing = false; foe = {}; goal = home; }
        // hit back at whoever hurt it, even from out of sight
        if (auto* h = TryGet<HealthComponent>(); h && !foe) {
            Entity by(h->lastAttacker, &w);
            if (by && w.Hostile(entity, by)) { foe = by; chasing = true; lostTimer = 4.0f; }
        }
        glm::vec3 target = goal;
        float speed = P("walkSpeed");
        attackTimer -= dt;
        strike -= dt;
        if (chasing && foe) {
            target = foe.Transform().position;
            speed = P("chaseSpeed");
            float d = glm::distance(tf.position, target);
            if (d < Reach(w)) {
                speed = 0.0f;
                if (Attack(w, foe, d)) strike = 0.5f;
            }
        } else {
            glm::vec3 to = goal - tf.position; to.y = 0.0f;
            if (glm::length(to) < 0.6f) {
                speed = 0.0f;
                wait -= dt;
                if (wait <= 0.0f) {
                    wait = 1.0f + Rand(rng) * 3.0f;
                    float a = Rand(rng) * 6.2831f, r = Rand(rng) * P("patrolRadius");
                    goal = home + glm::vec3(std::cos(a) * r, 0.0f, std::sin(a) * r);
                }
            }
        }
        glm::vec3 dir = speed > 0.0f ? Steer(w, entity, tf.position, target, 1.2f) : glm::vec3(0.0f);
        if (chasing && foe && speed == 0.0f) { dir = foe.Transform().position - tf.position; dir.y = 0.0f; }
        if (glm::length(dir) > 1e-3f) facing += Wrap180(FacingFor(entity, glm::normalize(dir)) - facing) * std::min(1.0f, 8.0f * dt);
        tf.rotation.y = facing;
        glm::vec3 v = (speed > 0.0f ? glm::normalize(dir + glm::vec3(1e-5f)) : glm::vec3(0.0f)) * speed;
        if (rb) { rb->velocity.x = v.x; rb->velocity.z = v.z; }
        else {
            tf.position += v * dt;
            float g;
            if (w.TerrainHeight(tf.position.x, tf.position.z, g)) tf.position.y = g;
        }
        if (strike > 0.0f) PlayAnim(entity, {"Attack", "Strike", "Punch"}, 1.0f, false);
        else if (speed > P("walkSpeed") * 1.2f) PlayAnim(entity, {"Run", "Walk"});
        else if (speed > 0.0f) PlayAnim(entity, {"Walk", "Run"});
        else PlayAnim(entity, {"Idle", "Survey"});
        if (auto* mr = TryGet<MeshRendererComponent>()) {   // red flash when hit
            auto* h = TryGet<HealthComponent>();
            float f = h ? h->hitFlash : 0.0f;
            mr->emissive = glm::vec3(f > 0.0f ? 3.0f : 0.0f, 0.0f, 0.0f) * (f / 0.25f);
        }
    }
};
EMBER_BEHAVIOUR(Enemy,
    BehaviourInfo("Fighter (chaser)", "Characters",
                  "Patrols around its spot, chases foes of its team when it sees them (the player, if it is tagged Enemy) and "
                  "attacks. Give it Abilities to fight with swords, guns or spells, and a Team to make it an ally. Has health: "
                  "defeat it with a weapon, a car or anything that does damage.", "enemy")
        .Float("walkSpeed", "Patrol speed", 1.5f, 0.0f, 10.0f)
        .Float("chaseSpeed", "Chase speed", 4.0f, 0.0f, 20.0f)
        .Float("sightRange", "Sight range", 15.0f, 1.0f, 100.0f)
        .Float("patrolRadius", "Patrol radius", 6.0f, 0.0f, 100.0f)
        .Float("attackRange", "Attack range (no abilities)", 1.6f, 0.3f, 10.0f)
        .Float("damage", "Damage (no abilities)", 15.0f, 0.0f, 500.0f)
        .Float("attackCooldown", "Seconds between attacks (no abilities)", 1.0f, 0.1f, 10.0f)
        .Text("attackSound", "Attack sound", "sounds/land.wav", "", ParamType::Sound)
        .Setup([](Entity e) {
            e.Get<TagComponent>().tag = "Enemy";
            SetupCharacter(e);
            auto& h = e.GetOrAdd<HealthComponent>();
            h.maxHp = h.hp = 60.0f; h.scoreOnDeath = 10; h.invulnerableTime = 0.15f;
            if (e.Has<MeshRendererComponent>()) e.GetOrAdd<AnimatorComponent>();
        }))

// ================================================================== turret ===
// Turns toward the nearest foe it can see and uses its abilities on it (a glowing shot by default).
static AbilityDef TurretShot() {
    AbilityDef a;
    a.name = "Turret shot";
    a.kind = (int)AbilityKind::Projectile;
    a.key = "";
    a.damage = 10.0f;
    a.damageType = "Fire";
    a.range = 25.0f;
    a.cooldown = 1.2f;
    a.speed = 18.0f;
    a.size = 0.25f;
    a.color = {1.0f, 0.35f, 0.15f};
    a.sound = "sounds/jump.wav";
    a.anim = "";
    a.turnBased = false;
    return a;
}

class Turret : public Script {
public:
    float yaw = 0.0f, warm = 0.0f, look = 0.0f;
    Entity target;
    float Old(const char* key, float def) { return slot && slot->params.num.count(key) ? slot->params.num.at(key) : def; }
    void OnCreate() override {
        yaw = Transform().rotation.y;
        auto& c = entity.GetOrAdd<AbilitiesComponent>();
        c.playerKeys = false;
        if (c.list.empty()) {   // saved before 3.4: the shot was set on the behaviour
            AbilityDef a = TurretShot();
            a.damage = Old("damage", a.damage);
            a.speed = Old("projectileSpeed", a.speed);
            a.size = Old("size", a.size);
            a.cooldown = Old("fireRate", a.cooldown);
            a.range = P("range");
            if (slot && slot->params.num.count("color.r")) a.color = {Old("color.r", 1), Old("color.g", 0.35f), Old("color.b", 0.15f)};
            if (slot && slot->params.text.count("sound")) a.sound = slot->params.text.at("sound");
            c.list.push_back(a);
        }
        warm = 0.8f;
    }
    void OnUpdate(float dt) override {
        Scene& w = World();
        if (auto* h = TryGet<HealthComponent>(); h && h->dead) return;
        if (w.Stunned(entity)) return;
        if ((look -= dt) <= 0.0f) { look = 0.2f; target = w.NearestHostile(entity, P("range"), true); }   // a few times a second
        if (target && (!target.Valid() || !target.Get<TagComponent>().active || (target.TryGet<HealthComponent>() && target.Get<HealthComponent>().dead))) target = {};
        Entity t = target;
        if (!t) return;
        glm::vec3 d = t.Transform().position - Transform().position;
        float aimYaw = YawOf(d);
        if (PB("rotate")) { yaw += Wrap180(aimYaw - yaw) * std::min(1.0f, 6.0f * dt); Transform().rotation.y = yaw; }
        if ((warm -= dt) > 0.0f) return;
        if (PB("rotate") && std::abs(Wrap180(aimYaw - yaw)) > 25.0f) return;   // still turning
        auto& c = Get<AbilitiesComponent>();
        for (size_t i = 0; i < c.list.size(); ++i) {
            if (!c.list[i].realTime || !w.CanUseAbility(entity, (int)i)) continue;
            if ((AbilityKind)c.list[i].kind != AbilityKind::Self && glm::length(d) > c.list[i].range + 0.5f) continue;
            w.UseAbility(entity, (int)i, t);
            if (PB("rotate")) Transform().rotation.y = yaw;
            break;
        }
    }
};
EMBER_BEHAVIOUR(Turret,
    BehaviourInfo("Turret / shooter", "Characters",
                  "Stands still, turns toward the nearest foe it can see and uses its Abilities on it (a glowing shot to start "
                  "with: change it, or add rockets, lasers or a heal in the Abilities section).", "turret")
        .Float("range", "Sight range", 25.0f, 2.0f, 200.0f)
        .Bool("rotate", "Turns toward its target", true)
        .Setup([](Entity e) {
            e.Get<TagComponent>().tag = "Enemy";
            if (!e.Has<BoxColliderComponent>()) e.Add<BoxColliderComponent>();
            auto& h = e.GetOrAdd<HealthComponent>();
            h.maxHp = h.hp = 80.0f; h.scoreOnDeath = 25;
            auto& c = e.GetOrAdd<AbilitiesComponent>();
            c.playerKeys = false;
            if (c.list.empty()) c.list.push_back(TurretShot());
        }))

// ===================================================================== NPC ===
class NPC : public Script {
public:
    float facing = 0.0f;
    void OnCreate() override { facing = Transform().rotation.y; }
    void OnUpdate(float dt) override {
        Scene& w = World();
        Entity p = w.Player();
        if (!p) return;
        glm::vec3 d = p.Transform().position - Transform().position;
        d.y = 0.0f;
        float dist = glm::length(d);
        if (dist < P("radius") * 2.0f && dist > 0.1f && PB("lookAtPlayer")) {
            facing += Wrap180(FacingFor(entity, d / dist) - facing) * std::min(1.0f, 4.0f * dt);
            Transform().rotation.y = facing;
        }
        PlayAnim(entity, {"Idle", "Survey"});
        if (dist > P("radius") || w.InDialog() || Blocked(w)) return;
        w.hudPrompt = std::string("E   ") + GT("Talk to") + " " + GT(PS("name"));
        if (!Input::KeyPressed(Key::E)) return;
        // the player turns to the person
        glm::vec3 back = -d / dist;
        if (p.Has<ScriptComponent>()) p.Transform().rotation.y = FacingFor(p, back);
        // a conversation from the Story window: the first one in the list whose "only when" holds
        bool talked = false;
        std::string ids = PS("conversation"), cur;
        auto tryId = [&](const std::string& id) {
            if (talked || id.empty()) return;
            const Dialogue* dl = w.FindDialogue(id);
            if (dl && w.Check(dl->when)) talked = w.StartConversation(id, entity);
        };
        for (char c : ids) { if (c == '|') { tryId(cur); cur.clear(); } else if (c != ' ') cur += c; }
        tryId(cur);
        if (!talked) {
            std::vector<std::string> lines;
            std::string all = PS("lines");
            cur.clear();
            for (char c : all) { if (c == '|') { if (!cur.empty()) lines.push_back(cur); cur.clear(); } else cur += c; }
            if (!cur.empty()) lines.push_back(cur);
            w.StartDialog(PS("name"), lines);
        }
        if (!PS("givesItem").empty() && !w.HasItem(PS("givesItem"))) w.GiveItem(PS("givesItem"));
        w.NotifyRules(entity, RuleTrigger::PlayerInteracts, p);
    }
};
EMBER_BEHAVIOUR(NPC,
    BehaviourInfo("Person to talk to", "Characters",
                  "Talks when the player presses E nearby: simple lines, or a conversation with answers and quests from the Story window. Can give an item.", "talk")
        .Text("name", "Name", "Villager")
        .Text("lines", "Dialogue", "Hello, traveller!|The temple is to the north.|Be careful in the jungle.", "Each | starts a new box")
        .Text("conversation", "Conversation", "", "A conversation from the Story window (with answers and quests). Several: a|b|c, the first that is allowed plays")
        .Float("radius", "Talk distance", 2.5f, 0.5f, 10.0f)
        .Bool("lookAtPlayer", "Looks at the player", true)
        .Text("givesItem", "Gives item", "", "Optional")
        .Setup([](Entity e) {
            if (!e.Has<BoxColliderComponent>()) { auto& b = e.Add<BoxColliderComponent>(); b.halfExtents = {0.3f, 0.9f, 0.3f}; b.offset = {0, 0.9f, 0}; }
            if (e.Has<MeshRendererComponent>()) e.GetOrAdd<AnimatorComponent>();
        }))

// =============================================================== pedestrian ===
// City / village life: walks between random points, runs away from danger (fast cars, shooting).
class Pedestrian : public Script {
public:
    glm::vec3 home{0.0f}, goal{0.0f};
    float facing = 0.0f, fear = 0.0f, wait = 0.0f;
    uint32_t rng = 1;
    void OnCreate() override { home = goal = Transform().position; rng = (uint32_t)entity.ID() | 1u; facing = Transform().rotation.y; }
    void OnUpdate(float dt) override {
        Scene& w = World();
        auto& tf = Transform();
        auto* rb = TryGet<RigidBodyComponent>();
        if (auto* h = TryGet<HealthComponent>(); h && h->dead) return;
        Entity p = w.Player();
        glm::vec3 away(0.0f);
        if (p) {
            glm::vec3 d = tf.position - p.Transform().position;
            d.y = 0.0f;
            float dist = glm::length(d);
            auto* prb = p.TryGet<RigidBodyComponent>();
            float pspeed = prb ? glm::length(glm::vec2(prb->velocity.x, prb->velocity.z)) : 0.0f;
            bool danger = (dist < 9.0f && pspeed > 7.0f) || (dist < 15.0f && w.game.crosshair.size() && Input::MouseDown(Mouse::Left));
            if (danger) { fear = 4.0f; if (dist > 0.01f) away = d / dist; }
        }
        fear -= dt;
        float speed = 0.0f;
        glm::vec3 dir(0.0f);
        if (fear > 0.0f) {
            if (glm::length(away) > 0.0f) goal = tf.position + away * 12.0f;
            speed = P("runSpeed");
        } else {
            glm::vec3 to = goal - tf.position; to.y = 0.0f;
            if (glm::length(to) < 0.6f) {
                wait -= dt;
                if (wait <= 0.0f) {
                    wait = Rand(rng) * 4.0f;
                    float a = Rand(rng) * 6.2831f, r = 3.0f + Rand(rng) * P("radius");
                    goal = home + glm::vec3(std::cos(a) * r, 0.0f, std::sin(a) * r);
                }
            } else speed = P("walkSpeed");
        }
        if (speed > 0.0f) dir = Steer(w, entity, tf.position, goal, 1.5f);
        if (glm::length(dir) > 1e-3f) facing += Wrap180(FacingFor(entity, dir) - facing) * std::min(1.0f, 7.0f * dt);
        tf.rotation.y = facing;
        if (rb) { rb->velocity.x = dir.x * speed; rb->velocity.z = dir.z * speed; }
        if (speed > P("walkSpeed") * 1.2f) PlayAnim(entity, {"Run", "Walk"});
        else if (speed > 0.0f) PlayAnim(entity, {"Walk"});
        else PlayAnim(entity, {"Idle", "Survey"});
    }
};
EMBER_BEHAVIOUR(Pedestrian,
    BehaviourInfo("Pedestrian", "Characters",
                  "Ambient people for towns and cities: stroll around, run away from speeding cars and gunfire.", "walk")
        .Float("walkSpeed", "Walk speed", 1.3f, 0.2f, 5.0f)
        .Float("runSpeed", "Run speed", 4.5f, 1.0f, 12.0f)
        .Float("radius", "Wander radius", 20.0f, 2.0f, 200.0f)
        .Setup([](Entity e) {
            e.Get<TagComponent>().tag = "Pedestrian";
            SetupCharacter(e);
            auto& h = e.GetOrAdd<HealthComponent>();
            h.maxHp = h.hp = 30.0f;
            if (e.Has<MeshRendererComponent>()) e.GetOrAdd<AnimatorComponent>();
        }))

// ============================================================ route follower ===
// Traffic, patrols, racing rivals, boats, tour buses: drives / walks through numbered waypoints
// ("Route A 1", "Route A 2"...), slows down for whatever is in front and loops.
class FollowRoute : public Script {
public:
    std::vector<Entity> points;
    int next = 0, dirSign = 1;
    float speed = 0.0f, facing = 0.0f, wait = 0.0f, rescan = 0.0f, honk = 0.0f;
    void Collect() {
        points.clear();
        std::string prefix = PS("route");
        if (prefix.empty()) return;
        std::vector<std::pair<int, Entity>> found;
        World().Each([&](Entity e) {
            const std::string& n = e.Get<TagComponent>().name;
            if (n.size() <= prefix.size() || n.compare(0, prefix.size(), prefix) != 0) return;
            const char* rest = n.c_str() + prefix.size();
            while (*rest == ' ' || *rest == '#' || *rest == '_') ++rest;
            if (*rest < '0' || *rest > '9') return;
            found.push_back({std::atoi(rest), e});
        });
        std::sort(found.begin(), found.end(), [](auto& a, auto& b) { return a.first < b.first; });
        for (auto& f : found) points.push_back(f.second);
    }
    void OnCreate() override {
        facing = Transform().rotation.y;
        Collect();
        // start toward the closest point ahead
        float best = 1e9f;
        for (size_t i = 0; i < points.size(); ++i) {
            float d = glm::distance(points[i].Transform().position, Transform().position);
            if (d < best) { best = d; next = (int)i; }
        }
        if (!points.empty() && best < 3.0f) next = (next + 1) % (int)points.size();
    }
    void OnUpdate(float dt) override {
        Scene& w = World();
        if (Blocked(w) && w.game.result != 0) return;
        if ((rescan -= dt) <= 0.0f) { rescan = 2.0f; if (points.empty()) Collect(); }
        if (points.empty()) return;
        if (!points[next].Valid()) { Collect(); next = 0; return; }
        auto& tf = Transform();
        auto* rb = TryGet<RigidBodyComponent>();
        glm::vec3 target = points[next].Transform().position;
        glm::vec3 to = target - tf.position;
        to.y = 0.0f;
        float dist = glm::length(to);
        if (wait > 0.0f) { wait -= dt; speed = 0.0f; }
        else if (dist < P("reach")) {
            wait = P("waitTime");
            int n = (int)points.size();
            if (PB("pingPong")) {
                if (next + dirSign >= n || next + dirSign < 0) dirSign = -dirSign;
                next += dirSign;
            } else next = (next + 1) % n;
        }
        // look ahead for obstacles (player, pedestrians, other cars)
        float want = wait > 0.0f ? 0.0f : P("speed");
        glm::vec3 fwd = YawForward(facing);
        if (PB("stopForObstacles") && want > 0.0f) {
            Scene::RayHit hit;
            float look = 3.0f + speed * 0.9f;
            if (w.Raycast(tf.position + glm::vec3(0, 0.8f, 0) + fwd * 1.0f, fwd, look, hit, entity) && !hit.terrain && hit.entity.Valid() &&
                (hit.entity.Has<RigidBodyComponent>() || hit.entity.Get<TagComponent>().tag == "Player")) {
                want *= glm::clamp((hit.distance - 2.5f) / look, 0.0f, 1.0f);
                if (want < 0.5f && (honk -= dt) <= 0.0f && PB("honk")) { Audio::Play("sounds/land.wav", 0.25f); honk = 3.0f; }
            }
        }
        // slow for sharp turns
        if (dist > 0.1f) {
            float turnNeed = std::abs(Wrap180(YawOf(to / dist) - facing));
            want *= glm::mix(1.0f, 0.35f, glm::clamp((turnNeed - 20.0f) / 70.0f, 0.0f, 1.0f));
            facing += Wrap180(YawOf(to / dist) - facing) * std::min(1.0f, P("turnSpeed") / 45.0f * dt);
        }
        speed += (want - speed) * std::min(1.0f, P("acceleration") * dt / std::max(P("speed"), 0.1f));
        fwd = YawForward(facing);
        tf.rotation.y = facing;
        if (rb && rb->type == BodyType::Dynamic) { rb->velocity.x = fwd.x * speed; rb->velocity.z = fwd.z * speed; }
        else {
            tf.position += fwd * speed * dt;
            float g;
            if (PB("followGround") && w.TerrainHeight(tf.position.x, tf.position.z, g)) tf.position.y = std::max(tf.position.y, g);
        }
        if (entity.Has<AnimatorComponent>()) {
            if (speed > P("speed") * 0.6f && P("speed") > 3.0f) PlayAnim(entity, {"Run", "Walk"});
            else if (speed > 0.2f) PlayAnim(entity, {"Walk", "Run"});
            else PlayAnim(entity, {"Idle", "Survey"});
        }
    }
};
EMBER_BEHAVIOUR(FollowRoute,
    BehaviourInfo("Follow a route", "Movement",
                  "Moves through numbered waypoints: make empty objects called \"Route A 1\", \"Route A 2\"... and type \"Route A\". "
                  "For traffic, patrols, racing rivals, boats and tours. Slows down for things in front.", "route")
        .Text("route", "Route name", "Route A", "Waypoints are objects named <route name> 1, 2, 3...")
        .Float("speed", "Speed", 8.0f, 0.2f, 80.0f, "Metres per second")
        .Float("acceleration", "Acceleration", 6.0f, 0.5f, 60.0f)
        .Float("turnSpeed", "Turning", 90.0f, 10.0f, 720.0f, "Degrees per second")
        .Float("reach", "Waypoint radius", 3.0f, 0.3f, 30.0f)
        .Float("waitTime", "Wait at each point", 0.0f, 0.0f, 60.0f)
        .Bool("pingPong", "Back and forth", false, "Off = loops from the last point to the first")
        .Bool("stopForObstacles", "Stops for obstacles", true)
        .Bool("honk", "Honks", true)
        .Bool("followGround", "Follows the ground", true))
