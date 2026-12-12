// Old weapons (now abilities), the hero's arrows and fireballs, and explosives.
#include "Common.h"

using namespace ember;
using namespace ember::game;

// ============================================================== projectile ===
// Arrows and fireballs of the third-person hero (and shots saved by older versions). Abilities make their own shots
// (ProjectileComponent); this one stays for those. It hurts on behalf of whoever fired it, so teams and experience work.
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
    Entity Shooter() {
        if (!slot || !slot->params.num.count("attacker")) return {};
        Entity a((entt::entity)(uint32_t)P("attacker"), &World());
        return a.Valid() ? a : Entity();
    }
    void Hit(Entity other) {
        if (done) return;
        Scene& w = World();
        Entity shooter = Shooter();
        if (other == shooter) return;
        if (other.Has<ScriptComponent>() && other.Get<ScriptComponent>().Has("Projectile")) return;
        auto& tag = other.Get<TagComponent>().tag;
        if (shooter) {   // flies past friends
            if (other.Has<HealthComponent>() && !w.TeamOf(other).empty() && !w.TeamOf(shooter).empty() && !w.Hostile(shooter, other)) return;
        } else {
            bool fromEnemy = PB("fromEnemy");
            if (fromEnemy && tag == "Enemy") return;
            if (!fromEnemy && tag == "Player") return;
        }
        if (auto* col = other.TryGet<SphereColliderComponent>(); col && col->isTrigger && !other.Has<HealthComponent>()) return;
        if (auto* col = other.TryGet<BoxColliderComponent>(); col && col->isTrigger && !other.Has<HealthComponent>()) return;
        done = true;
        glm::vec3 p = Transform().position;
        std::string type = PS("damageType").empty() ? "Physical" : PS("damageType");
        if (P("explosion") > 0.0f) Explode(w, p, P("explosion"), P("damage"), shooter, type);
        else {
            glm::vec3 from = p - glm::normalize(TryGet<RigidBodyComponent>() ? TryGet<RigidBodyComponent>()->velocity + glm::vec3(1e-4f) : glm::vec3(0, 0, 1));
            if (other.Has<HealthComponent>()) w.Hurt(other, P("damage"), type, shooter, from);
            else w.Damage(other, P("damage"), from);
        }
        w.SpawnEffect("Sparks", p, 0.5f);
        Destroy(entity);
    }
    static void Explode(Scene& w, const glm::vec3& p, float radius, float damage, Entity attacker = {}, const std::string& type = "Fire") {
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
            if (e.Has<HealthComponent>()) w.Hurt(e, damage * k, type, attacker, p);
            else if (e.Has<DestructibleComponent>()) w.Break(e, p, 4.0f + 10.0f * k);
            if (!e.Valid()) continue;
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
// Before 3.4 guns were this behaviour. Now they are abilities (Abilities component): when the game starts, an old
// Weapon becomes one, so saved games keep shooting the same way.
class Weapon : public Script {
public:
    void OnCreate() override {
        AbilityDef a;
        bool hitscan = PI("type") == 0;
        a.name = hitscan ? "Gun" : P("explosion") > 0.0f ? "Rocket" : "Shot";
        a.kind = (int)(hitscan ? AbilityKind::Shot : AbilityKind::Projectile);
        a.key = "Mouse Left";
        a.hold = PB("automatic");
        a.damage = P("damage");
        a.range = P("range");
        a.cooldown = 1.0f / std::max(P("fireRate"), 0.01f);
        a.ammo = PI("ammo");
        a.radius = P("explosion");
        a.speed = P("projectileSpeed");
        a.gravity = P("gravity");
        a.size = P("size");
        a.color = glm::vec3(PC("color"));
        a.sound = PS("sound");
        a.anim = "";
        a.effect = "Sparks";
        a.turnBased = false;
        auto& c = entity.GetOrAdd<AbilitiesComponent>();
        for (auto& x : c.list) if (x.name == a.name) return;
        c.list.insert(c.list.begin(), a);
        c.cooldown.clear();
        c.ammo.clear();
    }
};
EMBER_BEHAVIOUR(Weapon,
    BehaviourInfo("Weapon (old)", "Combat",
                  "From older versions: becomes a Shot or Projectile ability on the Abilities component when the game starts. "
                  "New games: use Abilities (Add more > Combat).", "gun")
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
        .Text("sound", "Sound", "sounds/jump.wav", "", ParamType::Sound)
        .Hidden())

// =============================================================== explosive ===
class Explosive : public Script {
public:
    bool exploded = false;
    void OnDeath() override {
        if (exploded) return;
        exploded = true;
        Entity by(TryGet<HealthComponent>() ? Get<HealthComponent>().lastAttacker : entt::null, &World());
        Projectile::Explode(World(), Transform().position, P("radius"), P("damage"), by.Valid() ? by : Entity());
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
