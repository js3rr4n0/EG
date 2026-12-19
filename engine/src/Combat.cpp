// Teams, damage types, abilities, projectiles, experience and lock-on (Combat.h). Behaviours, rules, the story and
// turn-based battles all use these, so a shooter can have levels, a farm can have fireballs and a sim can have a team.
#include "ember/Assets.h"
#include "ember/Audio.h"
#include "ember/Core.h"
#include "ember/Model.h"
#include "ember/Scene.h"
#include "ember/GameText.h"
#include "ember/Window.h"

#include <algorithm>
#include <cstdlib>
#include <cmath>

namespace ember {

int KeyFromName(std::string k);   // Gameplay.cpp

const char* AbilityKindName(AbilityKind k) {
    static const char* n[] = {"Melee", "Shot", "Projectile", "Area", "Self", "Dash"};
    int i = (int)k;
    return i >= 0 && i < (int)AbilityKind::Count ? n[i] : "?";
}

namespace {

bool IsPlayerE(Entity e) { return e.Valid() && e.Get<TagComponent>().tag == "Player"; }
glm::vec3 Fwd(float yawDeg) { float r = glm::radians(yawDeg); return {-std::sin(r), 0.0f, -std::cos(r)}; }
float YawOfDir(const glm::vec3& d) { return glm::degrees(std::atan2(-d.x, -d.z)); }

// The first clip the model has out of a list.
void PlayFirst(Entity e, std::initializer_list<std::string> names, bool loop) {
    auto* an = e.TryGet<AnimatorComponent>();
    auto* mr = e.TryGet<MeshRendererComponent>();
    if (!an || !mr) return;
    Model* m = Assets::GetModel(mr->mesh);
    if (!m) return;
    for (auto& n : names)
        if (!n.empty() && m->FindClip(n, an->clipMap) >= 0) { an->clip = n; an->loop = loop; an->speed = 1.0f; an->playing = true; return; }
}

float HeadOf(Entity e) {
    auto& t = e.Transform();
    float h = e.Has<AnimatorComponent>() ? 2.0f : 1.0f + 0.5f * std::abs(t.scale.y);
    return t.position.y + h;
}

bool MouseKey(const std::string& k, int& button) {
    if (k == "Mouse Left") { button = Mouse::Left; return true; }
    if (k == "Mouse Right") { button = Mouse::Right; return true; }
    if (k == "Mouse Middle") { button = Mouse::Middle; return true; }
    return false;
}

void EnsureRuntime(AbilitiesComponent& c) {
    if (c.cooldown.size() != c.list.size()) c.cooldown.resize(c.list.size(), 0.0f);
    if (c.ammo.size() != c.list.size()) {
        size_t old = c.ammo.size();
        c.ammo.resize(c.list.size());
        for (size_t i = old; i < c.list.size(); ++i) c.ammo[i] = c.list[i].ammo;
    }
}

int XpNeeded(const ProgressionComponent& p, int level) {
    return std::max(1, (int)std::round(p.xpFirst * std::pow(std::max(1.0f, p.xpGrowth), (float)(level - 1))));
}

}   // namespace

// ============================================================ damage types ===
float Scene::DamageMultiplier(Entity target, const std::string& type) const {
    if (!target.Valid() || type.empty()) return 1.0f;
    if (auto* r = target.TryGet<ResistancesComponent>())
        for (auto& x : r->list) if (x.type == type) return x.multiplier;
    return 1.0f;
}

void Scene::Popup(const glm::vec3& pos, const std::string& text, const glm::vec3& color) {
    DamagePopup p;
    p.pos = pos;
    p.text = text;
    p.color = color;
    if (game.popups.size() > 40) game.popups.erase(game.popups.begin());
    game.popups.push_back(p);
}

bool Scene::Hurt(Entity target, float amount, const std::string& type, Entity attacker, const glm::vec3& from) {
    if (!target.Valid()) return false;
    bool healing = amount < 0.0f;
    if (attacker.Valid() && attacker != target && !Affects(TeamOf(attacker), target, healing)) return false;
    auto* h = target.TryGet<HealthComponent>();
    float mult = healing ? 1.0f : DamageMultiplier(target, type);
    float a = amount;
    if (!healing) {
        float armor = EquipArmor(target);
        if (auto* r = target.TryGet<ResistancesComponent>()) armor += r->armor;
        a = std::max(0.0f, a - armor);
        a *= mult;
        // status effects (3.8): weakness / strength on the attacker, shields / frozen on the target
        a *= DamageTakenMultiplier(target) * (attacker.Valid() ? DamageDealtMultiplier(attacker) : 1.0f);
    }
    if (h && !h->dead) {
        bool lands = healing || a < 0.0f || h->invulnerable <= 0.0f;
        if (IsPlayerE(target) && game.godMode && a > 0.0f) lands = false;
        if (lands) {
            if (attacker.Valid() && attacker != target && !healing) h->lastAttacker = attacker.Handle();
            glm::vec3 at = target.Transform().position;
            at.y = HeadOf(target);
            bool weak = !healing && mult > 1.01f, resist = !healing && mult < 0.99f && mult > 0.0f;
            if (!healing && mult == 0.0f) Popup(at, "Immune", {0.75f, 0.75f, 0.8f});
            else if (!healing && mult < 0.0f) Popup(at, "Absorbed", {0.45f, 1.0f, 0.55f});
            else {
                if (weak) Popup(at + glm::vec3(0, 0.45f, 0), "Weak!", {1.0f, 0.6f, 0.15f});
                if (resist) Popup(at + glm::vec3(0, 0.45f, 0), "Resist", {0.7f, 0.75f, 0.85f});
                if (combat.numbers && std::abs(a) >= 0.5f)
                    Popup(at, (a < 0.0f ? "+" : "") + std::to_string((int)std::round(std::abs(a))),
                          a < 0.0f ? glm::vec3(0.45f, 1.0f, 0.55f) : weak ? glm::vec3(1.0f, 0.8f, 0.3f) : glm::vec3(1.0f));
            }
            if (!healing && a > 0.0f) NotifyRules(target, RuleTrigger::GetsHit, attacker, type);
            if (!target.Valid()) return true;
        }
    }
    return Damage(target, a, from);
}

// ================================================================== teams ===
std::string Scene::TeamOf(Entity e) const {
    if (!e.Valid()) return "";
    if (auto* t = e.TryGet<TeamComponent>()) return t->team;
    const std::string& tag = e.Get<TagComponent>().tag;
    if (tag == "Player" || tag == "Enemy") return tag;
    return "";
}

const TeamDef* Scene::FindTeam(const std::string& name) const {
    for (auto& t : combat.teams) if (t.name == name) return &t;
    return nullptr;
}

static bool TeamsHostile(const Scene& s, const std::string& ta, const std::string& tb) {
    if (ta.empty() || tb.empty() || ta == tb) return false;
    const TeamDef* da = s.FindTeam(ta);
    const TeamDef* db = s.FindTeam(tb);
    if ((da && da->peaceful) || (db && db->peaceful)) return false;
    auto isFriend = [](const TeamDef* d, const std::string& other) {
        return d && std::find(d->friends.begin(), d->friends.end(), other) != d->friends.end();
    };
    return !isFriend(da, tb) && !isFriend(db, ta);
}

bool Scene::Hostile(Entity a, Entity b) const {
    if (!a.Valid() || !b.Valid() || a == b) return false;
    return TeamsHostile(*this, TeamOf(a), TeamOf(b));
}

// Can something from this team hurt (or heal) the target? Things in no team (crates, barrels, wild animals) can be
// hurt by anyone; between teams only foes hurt each other (unless friendly fire is on) and only friends heal.
bool Scene::Affects(const std::string& team, Entity target, bool healing) const {
    std::string other = TeamOf(target);
    if (healing) return team.empty() || other.empty() || !TeamsHostile(*this, team, other);
    if (team.empty() || other.empty()) return true;
    if (combat.friendlyFire && team != other) return true;
    return TeamsHostile(*this, team, other);
}

Entity Scene::NearestHostile(Entity from, float range, bool needSight) const {
    Scene* self = const_cast<Scene*>(this);
    if (!from.Valid()) return {};
    glm::vec3 p = from.Transform().position;
    Entity best;
    float bestD = range;
    for (auto [h, hc, tag, tf] : self->m_registry.view<HealthComponent, TagComponent, TransformComponent>().each()) {
        if (!tag.active || hc.dead || h == from.Handle()) continue;
        Entity e(h, self);
        if (!Hostile(from, e)) continue;
        float d = glm::distance(p, tf.position);
        if (d >= bestD) continue;
        if (needSight) {
            glm::vec3 a = p + glm::vec3(0, 1.2f, 0), b = tf.position + glm::vec3(0, 1.0f, 0);
            RayHit hit;
            if (self->Raycast(a, b - a, glm::distance(a, b), hit, from) && hit.entity != e) continue;
        }
        best = e;
        bestD = d;
    }
    return best;
}

// ============================================================== abilities ===
int Scene::FindAbility(Entity user, const std::string& name) const {
    if (!user.Valid()) return -1;
    auto* c = user.TryGet<AbilitiesComponent>();
    if (!c) return -1;
    for (size_t i = 0; i < c->list.size(); ++i) if (c->list[i].name == name) return (int)i;
    return -1;
}

float Scene::AbilityCooldown(Entity user, int index) const {
    if (!user.Valid()) return 0.0f;
    auto* c = user.TryGet<AbilitiesComponent>();
    if (!c || index < 0 || index >= (int)c->cooldown.size()) return 0.0f;
    return std::max(0.0f, c->cooldown[index]);
}

bool Scene::CanUseAbility(Entity user, int index, std::string* whyNot) const {
    auto fail = [&](const std::string& why) { if (whyNot) *whyNot = why; return false; };
    if (!user.Valid()) return fail("");
    auto* c = user.TryGet<AbilitiesComponent>();
    if (!c || index < 0 || index >= (int)c->list.size()) return fail("");
    EnsureRuntime(*c);
    const AbilityDef& a = c->list[index];
    if (auto* h = user.TryGet<HealthComponent>(); h && h->dead) return fail("");
    if (Stunned(user)) return fail("");
    if (a.minLevel > 1 && LevelOf(user) < a.minLevel) return fail(GT(a.name) + " " + GT("unlocks at level") + " " + std::to_string(a.minLevel));
    if (!a.needsFlag.empty() && !Flag(a.needsFlag)) return fail(GT(a.name) + " " + GT("is locked"));
    if (c->cooldown[index] > 0.0f) return fail("");
    if (a.ammo > 0 && c->ammo[index] <= 0) return fail("Out of ammo");
    if (!a.costStat.empty() && a.cost > 0.0f && GetStat(user, a.costStat) < a.cost) return fail(std::string(GT("Not enough")) + " " + GT(a.costStat));
    if (!a.needsItem.empty() && CountItem(user, a.needsItem) <= 0) return fail(std::string(GT("You need:")) + " " + GT(a.needsItem));
    if (whyNot) whyNot->clear();
    return true;
}

glm::vec3 Scene::AimFor(Entity user, Entity target, glm::vec3& origin) {
    auto& tf = user.Transform();
    float chest = user.Has<AnimatorComponent>() ? 1.3f : 0.6f * std::max(0.5f, std::abs(tf.scale.y));
    origin = tf.position + glm::vec3(0, chest, 0);
    auto* sc = user.TryGet<ScriptComponent>();
    bool player = IsPlayerE(user);
    if (!target.Valid() && player) target = LockTarget();
    if (target.Valid() && target != user) {
        glm::vec3 to = target.Transform().position + glm::vec3(0, target.Has<AnimatorComponent>() ? 1.0f : 0.0f, 0);   // the chest of characters, the middle of shapes
        glm::vec3 d = to - origin;
        if (sc && sc->Has("PlatformerCharacter")) d.z = 0.0f;
        if (glm::length(d) > 1e-3f) return glm::normalize(d);
    }
    if (sc && sc->Has("PlatformerCharacter")) {
        float f = 1.0f;
        if (auto* sr = user.TryGet<SpriteRendererComponent>()) f = sr->flipX ? -1.0f : 1.0f;
        else f = std::sin(glm::radians(-tf.rotation.y)) >= 0.0f ? 1.0f : -1.0f;
        return {f, 0.0f, 0.0f};
    }
    if (player && sc && (sc->Has("FirstPersonCharacter") || sc->Has("ThirdPersonCharacter") || sc->Has("PlayerController3D"))) {
        if (Entity cam = PrimaryCamera()) {   // shoot at what the middle of the screen looks at
            glm::vec3 cpos = cam.Transform().position;
            glm::vec3 cdir = glm::quat(glm::radians(cam.Transform().rotation)) * glm::vec3(0, 0, -1);
            RayHit hit;
            glm::vec3 aim = cpos + cdir * 150.0f;
            if (Raycast(cpos + cdir * 0.3f, cdir, 150.0f, hit, user)) aim = hit.point;
            if (sc->Has("FirstPersonCharacter")) origin = cpos + cdir * 0.4f + glm::vec3(0, -0.15f, 0);
            glm::vec3 d = aim - origin;
            if (glm::length(d) > 1e-3f) return glm::normalize(d);
        }
    }
    return Fwd(tf.rotation.y);
}

bool Scene::UseAbility(Entity user, int index, Entity aimAt) {
    if (!user.Valid()) return false;
    glm::vec3 origin;
    glm::vec3 dir = AimFor(user, aimAt, origin);
    return UseAbilityFrom(user, index, origin, dir);
}

bool Scene::UseAbilityToward(Entity user, int index, const glm::vec3& direction) {
    if (!user.Valid() || glm::length(direction) < 1e-4f) return false;
    glm::vec3 origin;
    AimFor(user, {}, origin);
    return UseAbilityFrom(user, index, origin, glm::normalize(direction));
}

bool Scene::UseAbilityFrom(Entity user, int index, const glm::vec3& origin, const glm::vec3& dir) {
    std::string why;
    if (!CanUseAbility(user, index, &why)) {
        if (!why.empty() && IsPlayerE(user) && game.time - m_noticeTime > 0.5f) { ShowMessage(why, 1.2f); m_noticeTime = game.time; }
        return false;
    }
    auto& c = user.Get<AbilitiesComponent>();
    AbilityDef a = c.list[index];   // copy: rules run below may change the list
    c.cooldown[index] = a.cooldown;
    if (a.ammo > 0) --c.ammo[index];
    c.busy = std::max(std::min(0.45f, std::max(0.15f, a.cooldown * 0.8f)), a.hitDelay + 0.25f);   // the swing plays until the hit lands
    if (!a.costStat.empty() && a.cost > 0.0f) ChangeStat(user, a.costStat, -a.cost);
    if (!a.needsItem.empty() && a.usesItem) TakeItemFrom(user, a.needsItem, 1);
    for (auto& sc : a.selfStats) ChangeStat(user, sc.stat, sc.amount);
    if (IsPlayerE(user) && game.ammo >= 0 && a.ammo > 0) game.ammo = c.ammo[index];
    // turn toward the aim (not first-person: the camera is the aim already)
    auto* scr = user.TryGet<ScriptComponent>();
    bool fps = scr && scr->Has("FirstPersonCharacter");
    glm::vec3 flat(dir.x, 0.0f, dir.z);
    if (!fps && glm::length(flat) > 1e-3f && (AbilityKind)a.kind != AbilityKind::Self && !(scr && scr->Has("PlatformerCharacter")))
        user.Transform().rotation.y = YawOfDir(flat);
    if (!a.anim.empty()) PlayFirst(user, {a.anim, "Attack", "Attack1", "Punch", "Strike"}, false);
    if (!a.effect.empty()) SpawnEffect(a.effect, (AbilityKind)a.kind == AbilityKind::Self ? user.Transform().position + glm::vec3(0, 1, 0) : origin + dir * 0.5f, 0.5f);
    if (!a.sound.empty()) Audio::Play(a.sound, 0.55f);
    if (a.hitDelay > 0.0f && (AbilityKind)a.kind != AbilityKind::Self) {   // lands later, in step with the animation
        m_pendingHits.push_back({user.Handle(), a, origin - user.Transform().position, dir, a.hitDelay});
        return true;
    }
    DoAbility(user, a, origin, dir);
    return true;
}

void Scene::HitWith(Entity user, Entity target, const AbilityDef& a, const glm::vec3& from, float scale) {
    if (!target.Valid() || target == user) return;
    bool healing = a.damage < 0.0f;
    std::string team = TeamOf(user);
    if (!Affects(team, target, healing)) return;
    glm::vec3 tp = target.Transform().position;
    float dmg = a.damage > 0.0f ? a.damage + EquipDamage(user) : a.damage;   // worn weapons add to every hit (3.8)
    if (target.Has<HealthComponent>()) {
        if (std::abs(dmg) > 1e-4f) Hurt(target, dmg * scale, a.damageType, user, from);
    } else if (!healing && a.damage > 0.0f && target.Has<DestructibleComponent>()) {
        Break(target, from + glm::normalize(tp - from + glm::vec3(1e-4f)) * 0.5f, 6.0f);
        return;
    } else if (a.targetStats.empty()) return;
    if (!target.Valid()) return;
    for (auto& sc : a.targetStats) ChangeStat(target, sc.stat, sc.amount * scale);
    if (!a.status.empty() && target.Valid() && (a.statusChance >= 1.0f || (float)(std::rand() % 10000) / 10000.0f < a.statusChance))
        ApplyStatus(target, a.status, user);
    if (!target.Valid()) return;
    if (!healing && a.knockback > 0.0f)
        if (auto* rb = target.TryGet<RigidBodyComponent>(); rb && rb->type == BodyType::Dynamic) {
            glm::vec3 away = tp - from;
            away.y = 0.0f;
            if (glm::length(away) > 1e-3f) rb->velocity += glm::normalize(away) * a.knockback * scale + glm::vec3(0, a.knockback * 0.3f, 0);
            rb->sleeping = false;
        }
    if (!a.hitEffect.empty()) SpawnEffect(a.hitEffect, tp + glm::vec3(0, 1.0f, 0), 0.35f);
    if (!a.hitSound.empty()) {
        std::string pick = a.hitSound;
        if (size_t semi = pick.find(';'); semi != std::string::npos) {   // one of several
            std::vector<std::string> v;
            for (size_t s = 0, e; s <= a.hitSound.size(); s = e + 1) {
                e = a.hitSound.find(';', s);
                if (e == std::string::npos) e = a.hitSound.size();
                std::string f = a.hitSound.substr(s, e - s);
                while (!f.empty() && f.front() == ' ') f.erase(f.begin());
                if (!f.empty()) v.push_back(f);
            }
            pick = v.empty() ? "" : v[std::rand() % v.size()];
        }
        Audio::PlayAt(pick, tp + glm::vec3(0, 1.0f, 0), 0.85f, 35.0f, 0.9f + 0.2f * (float)(std::rand() % 100) / 100.0f);
    }
}

void Scene::DoAbility(Entity user, const AbilityDef& a, const glm::vec3& origin, const glm::vec3& dir) {
    AbilityKind kind = (AbilityKind)a.kind;
    glm::vec3 up = user.Transform().position;
    auto inReach = [&](const glm::vec3& centre, float radius, bool arc) {
        std::vector<Entity> out;
        glm::vec3 f(dir.x, 0.0f, dir.z);
        if (glm::length(f) > 1e-3f) f = glm::normalize(f);
        for (auto [h, tf, tag] : m_registry.view<TransformComponent, TagComponent>().each()) {
            if (!tag.active || h == user.Handle() || tag.tag == "__internal") continue;
            Entity e(h, this);
            if (!e.Has<HealthComponent>() && !e.Has<DestructibleComponent>() && a.targetStats.empty()) continue;
            if (!e.Has<HealthComponent>() && !e.Has<DestructibleComponent>() && !e.Has<StatsComponent>()) continue;
            glm::vec3 d = tf.position - centre;
            float reach = radius + 0.5f * std::max(std::abs(tf.scale.x), std::abs(tf.scale.z));
            float flatD = glm::length(glm::vec2(d.x, d.z));
            if (flatD > reach || d.y > 2.5f || d.y < -2.5f) continue;
            if (arc && flatD > 0.3f && glm::dot(glm::vec3(d.x, 0, d.z) / flatD, f) < 0.3f) continue;
            out.push_back(e);
        }
        return out;
    };
    switch (kind) {
    case AbilityKind::Melee: {
        bool any = false;
        for (auto& e : inReach(up, a.range, true)) { if (e.Valid()) { HitWith(user, e, a, up); any = true; } }
        if (any && a.damage > 0.0f) Shake(0.12f);
        break;
    }
    case AbilityKind::Shot: {
        RayHit hit;
        if (Raycast(origin, dir, a.range, hit, user)) {
            if (a.radius > 0.0f) {
                if (!a.hitEffect.empty()) SpawnEffect("Fire", hit.point, a.radius * 0.5f);
                Shake(std::min(1.0f, a.radius * 0.12f));
                for (auto& e : inReach(hit.point, a.radius, false)) if (e.Valid()) HitWith(user, e, a, hit.point, 1.0f);
            } else if (hit.entity.Valid()) {
                HitWith(user, hit.entity, a, origin);
            }
            SpawnEffect("Sparks", hit.point, 0.3f);
        }
        break;
    }
    case AbilityKind::Projectile: {
        Entity b = CreateEntity("Shot");
        b.Get<TagComponent>().tag = "__shot";
        b.Transform().position = origin + dir * 0.6f;
        b.Transform().scale = glm::vec3(a.size);
        auto& mr = b.Add<MeshRendererComponent>();
        mr.mesh = "Sphere";
        mr.color = glm::vec4(a.color, 1.0f);
        mr.emissive = a.color * 5.0f;
        mr.unlit = true;
        mr.castShadows = false;
        auto& p = b.Add<ProjectileComponent>();
        p.damage = a.damage;
        p.type = a.damageType;
        p.status = a.status;
        p.statusChance = a.statusChance;
        p.attacker = user.Handle();
        p.team = TeamOf(user);
        p.velocity = dir * a.speed;
        p.gravity = a.gravity;
        p.life = std::max(a.range, 4.0f) / std::max(a.speed, 1.0f) + 0.3f;
        p.explosion = a.radius;
        p.knockback = a.knockback;
        p.hitEffect = a.hitEffect;
        p.hitSound = a.hitSound;
        p.targetStats = a.targetStats;
        break;
    }
    case AbilityKind::Area: {
        float r = a.radius > 0.0f ? a.radius : a.range;
        for (auto& e : inReach(up, r, false)) if (e.Valid()) HitWith(user, e, a, up);
        if (a.damage > 0.0f) Shake(std::min(0.6f, r * 0.06f));
        break;
    }
    case AbilityKind::Self: break;   // its stat changes were already applied
    case AbilityKind::Dash: {
        glm::vec3 f(dir.x, 0.0f, dir.z);
        if (glm::length(f) < 1e-3f) break;
        f = glm::normalize(f);
        glm::vec3 start = up;
        float dist = a.range;
        RayHit hit;
        if (Raycast(start + glm::vec3(0, 0.9f, 0), f, a.range + 0.5f, hit, user) && !(hit.entity.Valid() && hit.entity.Has<HealthComponent>()))
            dist = std::max(0.0f, hit.distance - 0.6f);
        glm::vec3 end = start + f * dist;
        float g;
        if (TerrainHeight(end.x, end.z, g) && g > end.y - 1.0f && g < end.y + 1.0f) end.y = g;
        user.Transform().position = end;
        if (auto* rb = user.TryGet<RigidBodyComponent>()) rb->velocity = glm::vec3(0.0f);
        if (std::abs(a.damage) > 1e-4f || !a.targetStats.empty()) {   // hurts what it passes through
            for (auto [h, tf, tag] : m_registry.view<TransformComponent, TagComponent>().each()) {
                if (!tag.active || h == user.Handle()) continue;
                glm::vec3 q = tf.position - start;
                float t = glm::clamp(glm::dot(glm::vec3(q.x, 0, q.z), f), 0.0f, dist);
                glm::vec3 closest = start + f * t;
                if (glm::length(glm::vec2(tf.position.x - closest.x, tf.position.z - closest.z)) < 1.2f && std::abs(q.y) < 2.5f) {
                    Entity e(h, this);
                    if (e.Has<HealthComponent>()) HitWith(user, e, a, start);
                }
            }
        }
        break;
    }
    default: break;
    }
}

void Scene::UpdateProjectiles(float dt) {
    std::vector<entt::entity> gone;
    for (auto [h, p, tf] : m_registry.view<ProjectileComponent, TransformComponent>().each()) {
        p.life -= dt;
        if (p.life <= 0.0f) { gone.push_back(h); continue; }
        p.velocity.y -= 9.81f * p.gravity * dt;
        glm::vec3 step = p.velocity * dt;
        float len = glm::length(step);
        if (len < 1e-5f) continue;
        Entity attacker(p.attacker, this);
        RayHit hit;
        bool hits = Raycast(tf.position, step / len, len + tf.scale.x * 0.5f, hit, attacker.Valid() ? attacker : Entity());
        if (hits && hit.entity.Valid() && hit.entity.Has<HealthComponent>() && !Affects(p.team, hit.entity, p.damage < 0.0f)) hits = false;   // flies past friends
        if (hits && hit.entity.Valid() && hit.entity.Has<ProjectileComponent>()) hits = false;
        if (!hits) { tf.position += step; continue; }
        AbilityDef a;   // what the impact does
        a.damage = p.damage;
        a.damageType = p.type;
        a.knockback = p.knockback;
        a.hitEffect = p.hitEffect;
        a.hitSound = p.hitSound;
        a.targetStats = p.targetStats;
        a.status = p.status;
        a.statusChance = p.statusChance;
        glm::vec3 at = hit.point;
        Entity user = attacker;
        if (!user.Valid()) {   // the shooter is gone: hit on behalf of nobody, but keep the team
            user = CreateEntity("__shooter");
            user.Get<TagComponent>().active = false;
            if (!p.team.empty()) user.Add<TeamComponent>().team = p.team;
        }
        if (p.explosion > 0.0f) {
            SpawnEffect("Fire", at, p.explosion * 0.6f);
            SpawnEffect("Smoke", at, p.explosion * 0.5f);
            Shake(std::min(1.0f, p.explosion * 0.15f));
            Audio::Play("sounds/crumble.wav", 0.9f);
            std::vector<Entity> near;
            for (auto [h2, tf2, tag2] : m_registry.view<TransformComponent, TagComponent>().each()) {
                if (!tag2.active || h2 == h) continue;
                if (glm::distance(tf2.position, at) <= p.explosion + 0.5f) near.push_back(Entity(h2, this));
            }
            for (auto& e : near) {
                if (!e.Valid()) continue;
                float k = 1.0f - glm::clamp(glm::distance(e.Transform().position, at) / (p.explosion + 0.5f), 0.0f, 1.0f);
                HitWith(user, e, a, at, 0.35f + 0.65f * k);
            }
        } else if (hit.entity.Valid()) {
            HitWith(user, hit.entity, a, tf.position);
        }
        SpawnEffect("Sparks", at, 0.4f);
        if (user != attacker && user.Valid()) DestroyEntity(user);
        gone.push_back(h);
    }
    for (auto h : gone) if (m_registry.valid(h)) DestroyEntity(Entity(h, this));
}

// ============================================================= progression ===
int Scene::LevelOf(Entity e) const {
    if (!e.Valid()) return 1;
    if (auto* p = e.TryGet<ProgressionComponent>()) return p->level;
    return 1;
}

int Scene::XpToNext(Entity e) const {
    if (!e.Valid()) return 0;
    auto* p = e.TryGet<ProgressionComponent>();
    return p ? XpNeeded(*p, p->level) : 0;
}

void Scene::GiveXP(Entity e, int amount) {
    if (!e.Valid() || amount == 0) return;
    auto& p = e.GetOrAdd<ProgressionComponent>();
    bool player = IsPlayerE(e);
    if (player && amount > 0) {
        glm::vec3 at = e.Transform().position;
        at.y = HeadOf(e) + 0.3f;
        Popup(at, "+" + std::to_string(amount) + " XP", {0.55f, 0.8f, 1.0f});
    }
    p.xp = std::max(0, p.xp + amount);
    while (p.level < p.maxLevel && p.xp >= XpNeeded(p, p.level)) {
        p.xp -= XpNeeded(p, p.level);
        ++p.level;
        for (auto& sc : p.perLevel) {   // the max goes up and the gain is filled
            if (sc.stat == "Health") {
                if (auto* h = e.TryGet<HealthComponent>()) { h->maxHp += sc.amount; h->hp = std::min(h->maxHp, h->hp + sc.amount); }
            } else if (auto* st = e.TryGet<StatsComponent>()) {
                for (auto& s : st->stats)
                    if (s.name == sc.stat) { s.max += sc.amount; s.value = std::min(s.max, s.value + sc.amount); }
            }
        }
        if (player) {
            std::string msg = std::string(GT("Level")) + " " + std::to_string(p.level) + "!";
            if (auto* c = e.TryGet<AbilitiesComponent>())
                for (auto& a : c->list) if (a.minLevel == p.level) msg += std::string("  ") + GT("New:") + " " + GT(a.name);
            ShowMessage(msg, 2.5f);
            SpawnEffect("Fireflies", e.Transform().position + glm::vec3(0, 1, 0), 0.8f);
        }
        NotifyRules(e, RuleTrigger::LevelUp, {}, std::to_string(p.level));
        if (!e.Valid()) return;
    }
    if (p.level >= p.maxLevel) p.xp = 0;
}

// ================================================================= lock-on ===
Entity Scene::LockTarget() {
    Entity t(game.lockTarget, this);
    return t.Valid() ? t : Entity();
}

void Scene::SetLockTarget(Entity e) { game.lockTarget = e.Valid() ? e.Handle() : entt::null; }

// ============================================================ every frame ===
void Scene::PlayerAbilityInput() {
    Entity p = Player();
    if (!p) return;
    bool blocked = InDialog() || game.result != 0 || game.choosingClass || game.battle.active || game.choice.open ||
                   game.actionProgress >= 0.0f || (bool)ActiveCinematic();
    // lock-on: keep it valid, Tab (or the chosen key) picks the foe nearest the middle of the view
    if (Entity t = LockTarget()) {
        auto* h = t.TryGet<HealthComponent>();
        if (!t.Get<TagComponent>().active || (h && h->dead) || glm::distance(t.Transform().position, p.Transform().position) > combat.lockRange * 1.5f)
            SetLockTarget({});
    } else game.lockTarget = entt::null;
    if (combat.lockOn && !blocked && !combat.lockKey.empty()) {
        int button = -1;
        bool pressed = MouseKey(combat.lockKey, button) ? Input::MousePressed(button) : Input::KeyPressed(KeyFromName(combat.lockKey));
        if (pressed) {
            if (LockTarget()) SetLockTarget({});
            else {
                glm::vec3 eye = p.Transform().position + glm::vec3(0, 1.5f, 0), look = Fwd(p.Transform().rotation.y);
                if (Entity cam = PrimaryCamera()) {
                    eye = cam.Transform().position;
                    look = glm::quat(glm::radians(cam.Transform().rotation)) * glm::vec3(0, 0, -1);
                }
                Entity best;
                float bestScore = 1e9f;
                for (auto [h, hc, tag, tf] : m_registry.view<HealthComponent, TagComponent, TransformComponent>().each()) {
                    if (!tag.active || hc.dead || h == p.Handle()) continue;
                    Entity e(h, this);
                    if (!Hostile(p, e)) continue;
                    float d = glm::distance(tf.position, p.Transform().position);
                    if (d > combat.lockRange) continue;
                    glm::vec3 to = tf.position + glm::vec3(0, 1, 0) - eye;
                    float along = glm::dot(glm::normalize(to), look);
                    if (along < 0.2f) continue;   // behind the camera
                    RayHit hit;
                    if (Raycast(eye, to, glm::length(to), hit, p) && hit.entity != e && !hit.terrain) continue;
                    float score = (1.0f - along) * 40.0f + d;
                    if (score < bestScore) { bestScore = score; best = e; }
                }
                SetLockTarget(best);
                if (!best) ShowMessage("Nothing to lock onto", 1.0f);
            }
        }
    }
    // abilities on their keys
    auto* c = p.TryGet<AbilitiesComponent>();
    if (!c) return;
    EnsureRuntime(*c);
    auto* sc = p.TryGet<ScriptComponent>();
    bool shooterView = sc && (sc->Has("FirstPersonCharacter") || sc->Has("ThirdPersonCharacter"));
    int ammoShown = -1;
    for (size_t i = 0; i < c->list.size(); ++i) {
        const AbilityDef& a = c->list[i];
        if (!a.realTime) continue;
        if (shooterView && ((AbilityKind)a.kind == AbilityKind::Shot || (AbilityKind)a.kind == AbilityKind::Projectile)) game.crosshair = "cross";
        if (a.ammo > 0 && ammoShown < 0) ammoShown = c->ammo[i];
    }
    if (ammoShown >= 0) game.ammo = ammoShown;
    if (blocked || !c->playerKeys) return;
    for (size_t i = 0; i < c->list.size(); ++i) {
        const AbilityDef& a = c->list[i];
        if (!a.realTime || a.key.empty()) continue;
        int button = -1;
        bool pressed;
        if (MouseKey(a.key, button)) {
            if (game.freeMouse || game.clickToMove || (game.abilityKeysTaken && button != Mouse::Middle)) continue;
            bool canMouse = Input::CursorLocked();
            pressed = a.hold ? (canMouse && Input::MouseDown(button)) : (canMouse && Input::MousePressed(button));
            if (button == Mouse::Left)   // Ctrl fires too (laptops, no mouse lock)
                pressed = pressed || (a.hold ? Input::KeyDown(Key::LeftControl) : Input::KeyPressed(Key::LeftControl));
        } else {
            int k = KeyFromName(a.key);
            pressed = a.hold ? Input::KeyDown(k) : Input::KeyPressed(k);
        }
        if (!pressed) continue;
        if (a.hold && c->cooldown[i] > 0.0f) continue;   // quietly wait for the next shot
        UseAbility(p, (int)i);
        if (!p.Valid()) return;
        c = p.TryGet<AbilitiesComponent>();
        if (!c) return;
    }
}

void Scene::UpdateCombat(float dt) {
    for (auto [h, c] : m_registry.view<AbilitiesComponent>().each()) {
        EnsureRuntime(c);
        for (auto& cd : c.cooldown) cd -= dt;
        c.busy -= dt;
    }
    if (!m_pendingHits.empty()) {
        std::vector<PendingHit> due;
        for (auto& p : m_pendingHits) p.t -= dt;
        for (auto it = m_pendingHits.begin(); it != m_pendingHits.end();) {
            if (it->t > 0.0f) { ++it; continue; }
            due.push_back(*it);
            it = m_pendingHits.erase(it);
        }
        for (auto& p : due) {
            Entity u(p.user, this);
            if (!u.Valid() || !u.Get<TagComponent>().active || Stunned(u)) continue;   // knocked out of it
            if (auto* h = u.TryGet<HealthComponent>(); h && h->hp <= 0.0f) continue;
            DoAbility(u, p.a, u.Transform().position + p.offset, p.dir);
        }
    }
    UpdateProjectiles(dt);
    PlayerAbilityInput();
    game.abilityKeysTaken = false;
    for (auto& p : game.popups) { p.time += dt; p.pos.y += dt * 0.7f; }
    game.popups.erase(std::remove_if(game.popups.begin(), game.popups.end(), [](const DamagePopup& p) { return p.time > 1.3f; }), game.popups.end());
}

}   // namespace ember
