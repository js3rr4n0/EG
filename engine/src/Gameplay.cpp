// Game state shared by every genre (score, health, items, win / lose) and the visual Rules system.
#include "ember/Scene.h"
#include "ember/GameText.h"
#include "ember/Script.h"
#include "ember/Audio.h"
#include "ember/Core.h"
#include "ember/Window.h"
#include "ember/Shapes.h"
#include "ember/Assets.h"
#include "ember/Model.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <glm/gtx/quaternion.hpp>

namespace ember {

Entity Scene::Player() {
    for (auto [h, tag] : m_registry.view<TagComponent>().each())
        if (tag.tag == "Player" && tag.active) return {h, this};
    return {};
}

const std::vector<Scene::CharacterClass>& Scene::DefaultClasses() {
    static std::vector<CharacterClass> list = [] {
        std::vector<CharacterClass> v(5);
        v[0].name = "Adventurer"; v[0].description = "Balanced. Climbs, glides, swims and fights with fists.";
        v[0].color = {0.47f, 0.78f, 0.51f, 1.0f};
        v[1].name = "Warrior"; v[1].description = "Sword & shield. Heavy combos, blocks with right click.";
        v[1].hp = 160; v[1].stamina = 120; v[1].speed = 0.95f; v[1].damage = 32; v[1].attackSpeed = 0.9f;
        v[1].weaponRight = "Sword"; v[1].weaponLeft = "Shield"; v[1].color = {0.86f, 0.35f, 0.27f, 1.0f};
        v[2].name = "Archer"; v[2].description = "Bow. Right click to aim, left click to shoot.";
        v[2].stamina = 110; v[2].speed = 1.05f; v[2].attack = 1; v[2].canBlock = false; v[2].spellDamage = 34;
        v[2].weaponLeft = "Bow"; v[2].color = {0.47f, 0.78f, 0.35f, 1.0f};
        v[3].name = "Mage"; v[3].description = "Fireballs that set things ablaze. Q heals.";
        v[3].hp = 85; v[3].stamina = 90; v[3].mana = 100; v[3].damage = 10; v[3].attack = 2; v[3].canBlock = false;
        v[3].healSpell = true; v[3].weaponRight = "Staff"; v[3].color = {0.39f, 0.59f, 1.0f, 1.0f};
        v[4].name = "Rogue"; v[4].description = "Fast, double jump, cheap dodges (C).";
        v[4].hp = 90; v[4].stamina = 150; v[4].speed = 1.25f; v[4].damage = 18; v[4].attackSpeed = 1.45f; v[4].jumps = 2;
        v[4].canBlock = false; v[4].dodgeCost = 10; v[4].weaponRight = "Sword"; v[4].color = {0.78f, 0.63f, 1.0f, 1.0f};
        return v;
    }();
    return list;
}

bool Scene::Raycast(const glm::vec3& origin, const glm::vec3& dirIn, float maxDist, RayHit& hit, Entity ignore) {
    if (glm::length(dirIn) < 1e-6f) return false;
    glm::vec3 dir = glm::normalize(dirIn);
    float best = maxDist;
    bool found = false;
    auto consider = [&](entt::entity h, float t, const glm::vec3& n) {
        if (t >= 0.0f && t < best) { best = t; hit.entity = {h, this}; hit.normal = n; hit.terrain = false; found = true; }
    };
    auto rayBox = [&](entt::entity h, const glm::mat3& R, const glm::vec3& center, const glm::vec3& half) {
        glm::vec3 o = glm::transpose(R) * (origin - center), d = glm::transpose(R) * dir;
        float tmin = 0.0f, tmax = best;
        int axis = -1; float sign = 1.0f;
        for (int a = 0; a < 3; ++a) {
            if (std::abs(d[a]) < 1e-8f) { if (std::abs(o[a]) > half[a]) return; continue; }
            float t1 = (-half[a] - o[a]) / d[a], t2 = (half[a] - o[a]) / d[a];
            float s = -1.0f;
            if (t1 > t2) { std::swap(t1, t2); s = 1.0f; }
            if (t1 > tmin) { tmin = t1; axis = a; sign = s; }
            tmax = std::min(tmax, t2);
            if (tmin > tmax) return;
        }
        if (axis < 0) return;   // origin inside the box
        glm::vec3 nl(0.0f); nl[axis] = sign;
        consider(h, tmin, glm::normalize(R * nl));
    };
    for (auto [h, sh, tf, tag] : m_registry.view<ShapeComponent, TransformComponent, TagComponent>().each()) {
        if (!tag.active || !sh.collision || (ignore.Valid() && h == ignore.Handle())) continue;
        if (m_registry.any_of<BoxColliderComponent, SphereColliderComponent>(h)) continue;
        auto* mr = m_registry.try_get<MeshRendererComponent>(h);
        if (!mr || !ShapeRegistry::IsShape(mr->mesh)) continue;
        glm::mat3 R = glm::mat3_cast(glm::quat(glm::radians(tf.rotation)));
        for (auto& lb : ShapeRegistry::PhysicsOf(mr->mesh).colliders)
            rayBox(h, R * glm::mat3_cast(glm::quat(glm::radians(lb.rotation))), tf.position + R * (lb.center * tf.scale),
                   lb.half * glm::abs(tf.scale));
    }
    for (auto [h, c, tf, tag] : m_registry.view<BoxColliderComponent, TransformComponent, TagComponent>().each()) {
        if (!tag.active || c.isTrigger || (ignore.Valid() && h == ignore.Handle())) continue;
        glm::mat3 R = glm::mat3_cast(glm::quat(glm::radians(tf.rotation)));
        glm::vec3 center = tf.position + R * (c.offset * tf.scale);
        glm::vec3 half = c.halfExtents * glm::abs(tf.scale);
        glm::vec3 o = glm::transpose(R) * (origin - center), d = glm::transpose(R) * dir;
        float tmin = 0.0f, tmax = best;
        int axis = -1; float sign = 1.0f;
        bool miss = false;
        for (int a = 0; a < 3; ++a) {
            if (std::abs(d[a]) < 1e-8f) { if (std::abs(o[a]) > half[a]) { miss = true; break; } continue; }
            float t1 = (-half[a] - o[a]) / d[a], t2 = (half[a] - o[a]) / d[a];
            float s = -1.0f;
            if (t1 > t2) { std::swap(t1, t2); s = 1.0f; }
            if (t1 > tmin) { tmin = t1; axis = a; sign = s; }
            tmax = std::min(tmax, t2);
            if (tmin > tmax) { miss = true; break; }
        }
        if (miss || axis < 0) continue;   // axis < 0: origin inside the box
        glm::vec3 nl(0.0f); nl[axis] = sign;
        consider(h, tmin, glm::normalize(R * nl));
    }
    for (auto [h, c, tf, tag] : m_registry.view<SphereColliderComponent, TransformComponent, TagComponent>().each()) {
        if (!tag.active || c.isTrigger || (ignore.Valid() && h == ignore.Handle())) continue;
        float r = c.radius * std::max({std::abs(tf.scale.x), std::abs(tf.scale.y), std::abs(tf.scale.z)});
        glm::vec3 center = tf.position + glm::mat3_cast(glm::quat(glm::radians(tf.rotation))) * (c.offset * tf.scale);
        glm::vec3 oc = origin - center;
        float b = glm::dot(oc, dir), cc = glm::dot(oc, oc) - r * r, disc = b * b - cc;
        if (disc < 0.0f) continue;
        float t = -b - std::sqrt(disc);
        if (t < 0.0f) continue;
        consider(h, t, glm::normalize(origin + dir * t - center));
    }
    // terrain: march, then refine
    float th;
    if (TerrainHeight(origin.x, origin.z, th)) {
        float step = 0.5f, prevT = 0.0f;
        for (float t = 0.0f; t < best; t += step) {
            glm::vec3 p = origin + dir * t;
            float g;
            if (!TerrainHeight(p.x, p.z, g)) break;
            if (p.y < g) {
                float lo = prevT, hi = t;
                for (int i = 0; i < 8; ++i) {
                    float mid = (lo + hi) * 0.5f;
                    glm::vec3 q = origin + dir * mid;
                    float gq; TerrainHeight(q.x, q.z, gq);
                    if (q.y < gq) hi = mid; else lo = mid;
                }
                best = hi; found = true; hit.entity = {}; hit.terrain = true; hit.normal = glm::vec3(0, 1, 0);
                break;
            }
            prevT = t;
            step = std::min(2.0f, 0.5f + t * 0.02f);
        }
    }
    if (!found) return false;
    hit.distance = best;
    hit.point = origin + dir * best;
    return true;
}

void Scene::ShowMessage(const std::string& text, float seconds) {
    game.message = text;
    game.messageTime = seconds;
}

void Scene::AddScore(int amount) { game.score += amount; }

void Scene::GiveItem(const std::string& item) {
    if (!item.empty()) game.items.push_back(item);   // items stack: "Potion x3", "Turnip seeds x8"
}
bool Scene::TakeItem(const std::string& item) {
    auto it = std::find(game.items.begin(), game.items.end(), item);
    if (it == game.items.end()) return false;
    game.items.erase(it);
    return true;
}
bool Scene::HasItem(const std::string& item) const {
    return std::find(game.items.begin(), game.items.end(), item) != game.items.end();
}

void Scene::Win(const std::string& text) {
    if (game.result) return;
    game.result = 1;
    game.resultText = text.empty() ? "You win!" : text;
    Audio::Play("sounds/coin.wav", 0.8f);
}
void Scene::Lose(const std::string& text) {
    if (game.result) return;
    game.result = 2;
    game.resultText = text.empty() ? "Game over" : text;
}

void Scene::Respawn() {
    Entity p = Player();
    if (!p) return;
    p.Transform().position = game.checkpoint;
    if (auto* rb = p.TryGet<RigidBodyComponent>()) rb->velocity = glm::vec3(0.0f);
    if (auto* h = p.TryGet<HealthComponent>()) { h->hp = h->maxHp; h->dead = false; h->invulnerable = 1.5f; }
    ShowMessage("Back to the checkpoint", 2.0f);
}

bool Scene::Damage(Entity target, float amount, const glm::vec3& from) {
    if (!target.Valid()) return false;
    auto* h = target.TryGet<HealthComponent>();
    if (!h) {
        if (amount > 0.0f && target.Has<DestructibleComponent>()) Break(target, from, amount * 0.2f);
        return false;
    }
    if (h->dead) return false;
    if (amount > 0.0f && h->invulnerable > 0.0f) return false;
    bool isPlayer = target.Get<TagComponent>().tag == "Player";
    if (isPlayer && amount > 0.0f && game.godMode) { h->hitFlash = 0.2f; return false; }
    if (amount > 0.0f) amount *= h->damageScale;
    h->hp = glm::clamp(h->hp - amount, 0.0f, h->maxHp);
    if (amount > 0.0f) {
        h->invulnerable = h->invulnerableTime;
        h->hitFlash = 0.25f;
        if (isPlayer) { game.damageFlash = 0.6f; Shake(0.3f); }
        if (auto* rb = target.TryGet<RigidBodyComponent>(); rb && rb->type == BodyType::Dynamic && from != glm::vec3(0.0f)) {
            glm::vec3 away = target.Transform().position - from;
            away.y = 0.0f;
            if (glm::length(away) > 1e-3f) rb->velocity += glm::normalize(away) * 5.0f + glm::vec3(0, 3.5f, 0);
        }
    }
    if (h->hp > 0.0f) return false;
    h->dead = true;
    if (auto* sc = target.TryGet<ScriptComponent>())
        for (size_t i = 0; i < sc->slots.size(); ++i) {
            if (sc->slots[i].instance) sc->slots[i].instance->OnDeath();
            sc = target.Valid() ? target.TryGet<ScriptComponent>() : nullptr;
            if (!sc) break;
        }
    if (!target.Valid()) return true;
    NotifyRules(target, RuleTrigger::Dies);
    if (!target.Valid()) return true;
    if (game.lockTarget == target.Handle()) game.lockTarget = entt::null;
    if (auto* pr = target.TryGet<ProgressionComponent>(); pr && (pr->xpGives > 0 || pr->moneyGives != 0)) {   // rewards for whoever beat it
        Entity killer(h->lastAttacker, this);
        if (killer.Valid() && killer != target) {
            int xp = pr->xpGives, money = pr->moneyGives;
            if (xp > 0) GiveXP(killer, xp);
            if (money != 0) AddMoney(killer, money);
        }
    }
    if (!target.Valid()) return true;
    if (isPlayer) {
        if (h->onDeath == 1) Lose("You died");
        else Respawn();
        return true;
    }
    if (h->scoreOnDeath) AddScore(h->scoreOnDeath);
    glm::vec3 pos = target.Transform().position;
    // characters fall as ragdolls, thrown away from the hit, and fade out of the world a little later
    if (h->ragdoll) {
        glm::vec3 away = from != glm::vec3(0.0f) ? pos - from : glm::vec3(0.0f);
        away.y = 0.0f;
        glm::vec3 push = glm::length(away) > 1e-3f ? glm::normalize(away) * 3.5f + glm::vec3(0, 2.0f, 0) : glm::vec3(0, 1.0f, 0);
        if (StartRagdoll(target, push)) {
            if (auto* rb = target.TryGet<RigidBodyComponent>()) { rb->type = BodyType::Static; rb->velocity = glm::vec3(0.0f); }
            if (auto* bc = target.TryGet<BoxColliderComponent>()) bc->isTrigger = true;   // nothing bumps into the body
            if (h->destroyOnDeath) m_corpses.push_back({target.Handle(), game.time + 12.0f});
            return true;
        }
    }
    // 4.0: no ragdoll, but the model has a "Die" clip: it plays once, the body stays a while, then goes
    if (auto* an = target.TryGet<AnimatorComponent>(); an && !h->ragdoll && target.Has<MeshRendererComponent>()) {
        Model* m = Assets::GetModel(target.Get<MeshRendererComponent>().mesh);
        for (const char* clip : {"Die", "Death"})
            if (m && m->FindClip(clip, an->clipMap) >= 0) {
                an->clip = clip; an->loop = false; an->speed = 1.0f; an->playing = true; an->blendTime = 0.15f;
                if (auto* rb = target.TryGet<RigidBodyComponent>()) { rb->type = BodyType::Static; rb->velocity = glm::vec3(0.0f); }
                if (auto* bc = target.TryGet<BoxColliderComponent>()) bc->isTrigger = true;
                if (!h->deathEffect.empty()) SpawnEffect(h->deathEffect, pos + glm::vec3(0, 0.5f, 0), 0.8f);
                if (h->destroyOnDeath) m_corpses.push_back({target.Handle(), game.time + 6.0f});
                return true;
            }
    }
    if (!h->deathEffect.empty()) SpawnEffect(h->deathEffect, pos + glm::vec3(0, 0.5f, 0), 1.0f);
    if (h->destroyOnDeath) {
        if (target.Has<DestructibleComponent>()) Break(target, from == glm::vec3(0.0f) ? pos + glm::vec3(0, 1, 0) : from);
        else DestroyEntity(target);
    }
    return true;
}

void Scene::Tween(Entity e, const glm::vec3& moveBy, const glm::vec3& rotateBy, float seconds) {
    if (!e.Valid()) return;
    auto& t = e.Transform();
    // continue from an unfinished tween on the same object
    for (auto it = m_tweens.begin(); it != m_tweens.end(); ++it)
        if (it->e == e.Handle()) { t.position = it->toPos; t.rotation = it->toRot; m_tweens.erase(it); break; }
    m_tweens.push_back({e.Handle(), t.position, t.position + moveBy, t.rotation, t.rotation + rotateBy, 0.0f, std::max(seconds, 0.01f)});
}

std::vector<Entity> Scene::ResolveTargets(Entity self, const std::string& target) {
    std::vector<Entity> out;
    if (target.empty() || target == "@self") { if (self.Valid()) out.push_back(self); return out; }
    if (target == "@player") { if (Entity p = Player()) out.push_back(p); return out; }
    if (target.rfind("name:", 0) == 0) {
        std::string n = target.substr(5);
        for (auto [h, tag] : m_registry.view<TagComponent>().each()) if (tag.name == n) out.push_back({h, this});
        return out;
    }
    if (target.rfind("tag:", 0) == 0) return FindAllWithTag(target.substr(4));
    if (Entity e = FindByName(target)) out.push_back(e);
    return out;
}

int KeyFromName(std::string k) {   // also used by abilities (Combat.cpp)
    std::transform(k.begin(), k.end(), k.begin(), [](unsigned char c) { return (char)std::toupper(c); });
    if (k.size() == 1 && k[0] >= 'A' && k[0] <= 'Z') return Key::A + (k[0] - 'A');
    if (k.size() == 1 && k[0] >= '0' && k[0] <= '9') return Key::D0 + (k[0] - '0');
    if (k == "SPACE") return Key::Space;
    if (k == "ESCAPE") return Key::Escape;
    if (k == "ENTER") return Key::Enter;
    if (k == "SHIFT") return Key::LeftShift;
    if (k == "TAB") return Key::Tab;
    if (k == "UP") return Key::Up;
    if (k == "DOWN") return Key::Down;
    if (k == "LEFT") return Key::Left;
    if (k == "RIGHT") return Key::Right;
    if (k.size() >= 2 && k[0] == 'F') { int n = std::atoi(k.c_str() + 1); if (n >= 1 && n <= 12) return Key::F1 + n - 1; }
    return Key::E;
}

void Scene::NotifyRules(Entity e, RuleTrigger trigger, Entity other, const std::string& arg) {
    if (!e.Valid() || !m_running) return;
    auto* rc = e.TryGet<RulesComponent>();
    if (!rc) return;
    bool filtered = trigger == RuleTrigger::StatEmpty || trigger == RuleTrigger::NewDay || trigger == RuleTrigger::ActionDone ||
                    trigger == RuleTrigger::ItemUsed || trigger == RuleTrigger::LevelUp || trigger == RuleTrigger::GetsHit ||
                    trigger == RuleTrigger::Grows || trigger == RuleTrigger::ChangesForm;   // the rule's text narrows it down (which stat, season, action, item, level, damage type)
    for (size_t i = 0; i < rc->rules.size(); ++i) {
        Rule& r = rc->rules[i];
        if (r.trigger != trigger) continue;
        if (filtered && !r.arg.empty() && r.arg != arg) continue;
        if (r.once && r.fired) continue;
        if (!r.requires.empty() && !HasItem(r.requires)) {
            if (trigger == RuleTrigger::PlayerTouches || trigger == RuleTrigger::PlayerInteracts)
                ShowMessage(std::string(GT("You need:")) + " " + GT(r.requires), 2.0f);
            continue;
        }
        r.fired++;
        std::vector<RuleStep> steps = r.steps;   // copy: actions may modify the rules list
        RunSteps(e, other, steps);
        rc = e.Valid() ? e.TryGet<RulesComponent>() : nullptr;
        if (!rc) return;
    }
}

void Scene::RunSteps(Entity self, Entity other, const std::vector<RuleStep>& steps, size_t first) {
    float wait = 0.0f;
    for (size_t i = first; i < steps.size(); ++i) {
        wait += std::max(steps[i].delay, 0.0f);
        if (wait > 0.0f) m_pendingSteps.push_back({self.Handle(), other.Handle(), steps[i], wait});
        else DoStep(self, other, steps[i]);
    }
}

void Scene::DoStep(Entity self, Entity other, const RuleStep& st) {
    auto targets = [&]() {
        if (st.target == "@other") { std::vector<Entity> v; if (other.Valid()) v.push_back(other); return v; }
        return ResolveTargets(self, st.target);
    };
    glm::vec3 here = self.Valid() ? self.Transform().position : glm::vec3(0.0f);
    switch (st.action) {
        case RuleAction::ShowMessage: ShowMessage(st.text, st.value > 0.0f ? st.value : 3.0f); break;
        case RuleAction::SetObjective: hudObjective = st.text; break;
        case RuleAction::PlaySound:
            if (st.text.empty()) {   // no file: the target's own sound plays (its Sound section)
                for (auto& t : targets()) if (auto* a = t.TryGet<AudioSourceComponent>()) a->timer = 0.0f;
                break;
            }
            if (st.target.empty()) Audio::Play(st.text, st.value > 0.0f ? std::min(st.value, 1.0f) : 1.0f);
            else for (auto& t : targets()) Audio::PlayAt(st.text, t.Transform().position + st.vec, st.value > 0.0f ? std::min(st.value, 1.0f) : 1.0f, 40.0f);
            break;
        case RuleAction::PlayMusic:   // the level's music from now on ("" = silence)
            sound.music = st.text;
            sound.nightMusic.clear();
            if (st.value > 0.0f) sound.musicVolume = std::min(st.value, 1.0f);
            break;
        case RuleAction::SpawnEffect:
            for (auto& t : targets()) SpawnEffect(st.text.empty() ? "Sparks" : st.text, t.Transform().position + st.vec, st.value > 0.0f ? st.value : 1.0f);
            break;
        case RuleAction::Destroy: for (auto& t : targets()) DestroyEntity(t); break;
        case RuleAction::Break: for (auto& t : targets()) Break(t, t.Transform().position + glm::vec3(0, 1, 1), st.value > 0.0f ? st.value : -1.0f); break;
        case RuleAction::Enable: for (auto& t : targets()) t.Get<TagComponent>().active = true; break;
        case RuleAction::Disable: for (auto& t : targets()) t.Get<TagComponent>().active = false; break;
        case RuleAction::Move: for (auto& t : targets()) Tween(t, st.vec, glm::vec3(0.0f), st.value); break;
        case RuleAction::Rotate: for (auto& t : targets()) Tween(t, glm::vec3(0.0f), st.vec, st.value); break;
        case RuleAction::TeleportPlayer: {
            auto t = targets();
            if (Entity p = Player(); p && !t.empty()) {
                p.Transform().position = t[0].Transform().position + st.vec + glm::vec3(0, 0.1f, 0);
                if (auto* rb = p.TryGet<RigidBodyComponent>()) rb->velocity = glm::vec3(0.0f);
            }
            break;
        }
        case RuleAction::AddScore: AddScore((int)std::lround(st.value)); break;
        case RuleAction::DamagePlayer: if (Entity p = Player()) Damage(p, std::abs(st.value), here); break;
        case RuleAction::HealPlayer: if (Entity p = Player()) Damage(p, -std::abs(st.value)); break;
        case RuleAction::GiveItem: GiveItem(st.text); ShowMessage(std::string(GT("Got:")) + " " + GT(st.text), 2.5f); break;
        case RuleAction::Win: Win(st.text); break;
        case RuleAction::Lose: Lose(st.text); break;
        case RuleAction::PlayCinematic:
            for (auto& t : targets()) if (t.Has<CinematicComponent>()) { PlayCinematic(t); break; }
            break;
        case RuleAction::LoadScene: game.nextScene = st.text; break;
        case RuleAction::Push:
            for (auto& t : targets())
                if (auto* rb = t.TryGet<RigidBodyComponent>()) { rb->velocity += st.vec; rb->sleeping = false; }
            break;
        case RuleAction::SpawnCopy:
            for (auto& t : targets()) {
                Entity c = Duplicate(t);
                c.Get<TagComponent>().active = true;
                c.Transform().position = here + st.vec;
            }
            break;
        case RuleAction::Checkpoint:
            game.checkpoint = here + glm::vec3(0, 0.2f, 0);
            game.hasCheckpoint = true;
            ShowMessage(st.text.empty() ? "Checkpoint" : st.text, 2.0f);
            break;
        case RuleAction::ShakeCamera: Shake(st.value > 0.0f ? st.value : 0.5f); break;
        case RuleAction::Ignite: for (auto& t : targets()) Ignite(t); break;
        case RuleAction::Extinguish: for (auto& t : targets()) Extinguish(t); break;
        case RuleAction::SetWeather: environment.weather = glm::clamp((int)std::lround(st.value), 0, 5); break;
        case RuleAction::SetTime: environment.dayNight = true; environment.timeOfDay = std::fmod(std::max(st.value, 0.0f), 24.0f); break;
        case RuleAction::TakeItem: {
            auto& items = game.items;
            auto it = std::find(items.begin(), items.end(), st.text);
            if (it != items.end()) items.erase(it);
            break;
        }
        case RuleAction::StartQuest: StartQuest(st.text); break;
        case RuleAction::QuestStep: AdvanceQuest(st.text); break;
        case RuleAction::CompleteQuest: CompleteQuest(st.text); break;
        case RuleAction::StartConversation: {
            std::vector<Entity> targets = ResolveTargets(self, st.target);
            StartConversation(st.text, targets.empty() ? self : targets.front());
            break;
        }
        case RuleAction::SetFlag: SetFlag(st.text, (int)std::lround(st.value)); break;
        case RuleAction::ChangeStat: case RuleAction::SetStat: {
            std::vector<Entity> ts = st.target.empty() ? std::vector<Entity>{self} : targets();
            for (auto& t : ts) {
                if (st.action == RuleAction::ChangeStat) ChangeStat(t, st.text, st.value);
                else SetStat(t, st.text, st.value);
            }
            break;
        }
        case RuleAction::SleepUntil: SleepUntil(st.value); break;
        case RuleAction::SkipTime: SkipTime(st.value); break;
        case RuleAction::OpenShop: {
            std::vector<Entity> ts = st.target.empty() ? std::vector<Entity>{self} : targets();
            for (auto& t : ts) if (t.Valid() && t.TryGet<ShopComponent>()) { OpenShop(t); break; }
            break;
        }
        case RuleAction::OpenInventory: OpenInventory(); break;
        case RuleAction::Hurt: {   // value: amount (negative heals), text: damage type; "Whatever touched it" is the attacker
            std::vector<Entity> ts = st.target.empty() ? std::vector<Entity>{self} : targets();
            for (auto& t : ts) Hurt(t, st.value, st.text, other.Valid() && other != t ? other : Entity(), self.Valid() ? self.Transform().position : glm::vec3(0.0f));
            break;
        }
        case RuleAction::GiveXP: {
            std::vector<Entity> ts = st.target.empty() ? std::vector<Entity>{Player()} : targets();
            for (auto& t : ts) GiveXP(t, (int)st.value);
            break;
        }
        case RuleAction::UseAbility: {   // text: the ability's name; aims at "Whatever touched it" when there is one
            std::vector<Entity> ts = st.target.empty() ? std::vector<Entity>{self} : targets();
            for (auto& t : ts) {
                int i = FindAbility(t, st.text);
                if (i >= 0) UseAbility(t, i, other.Valid() && other != t ? other : Entity());
            }
            break;
        }
        case RuleAction::Harvest: {   // the target is harvested by "Whatever touched it" (or the player)
            std::vector<Entity> ts = st.target.empty() ? std::vector<Entity>{self} : targets();
            for (auto& t : ts) Harvest(t, other.Valid() ? other : Player());
            break;
        }
        case RuleAction::Water: {
            std::vector<Entity> ts = st.target.empty() ? std::vector<Entity>{self} : targets();
            for (auto& t : ts) Water(t);
            break;
        }
        case RuleAction::ChangeForm: {   // text: the form's name, empty = back to normal
            std::vector<Entity> ts = st.target.empty() ? std::vector<Entity>{self} : targets();
            for (auto& t : ts) ChangeForm(t, st.text.empty() ? -1 : FindForm(t, st.text));
            break;
        }
        case RuleAction::GiveStatus: {   // text: the status effect, value: seconds (0 = its own)
            std::vector<Entity> ts = st.target.empty() ? std::vector<Entity>{self} : targets();
            for (auto& t : ts) ApplyStatus(t, st.text, self, st.value > 0.0f ? st.value : -1.0f);
            break;
        }
        case RuleAction::CureStatus: {   // text: which one, empty = all
            std::vector<Entity> ts = st.target.empty() ? std::vector<Entity>{self} : targets();
            for (auto& t : ts) RemoveStatus(t, st.text);
            break;
        }
        case RuleAction::OpenCrafting: OpenCrafting(st.text); break;
        case RuleAction::Equip: {        // text: the item (it must be in the bag)
            std::vector<Entity> ts = st.target.empty() ? std::vector<Entity>{Player()} : targets();
            for (auto& t : ts) Equip(t, st.text);
            break;
        }
        case RuleAction::SaveGame: SaveGame(st.text.empty() ? "slot1" : st.text); break;
        case RuleAction::LoadGame: LoadGame(st.text.empty() ? "slot1" : st.text); break;
        case RuleAction::SetBrainState: {   // text: the state's name
            std::vector<Entity> ts = st.target.empty() ? std::vector<Entity>{self} : targets();
            for (auto& t : ts) SetBrainState(t, st.text);
            break;
        }
        case RuleAction::SetTeam: {
            std::vector<Entity> ts = st.target.empty() ? std::vector<Entity>{self} : targets();
            for (auto& t : ts) {
                if (st.text.empty()) t.Remove<TeamComponent>();
                else t.GetOrAdd<TeamComponent>().team = st.text;
            }
            break;
        }
        default: break;
    }
}

static bool InsideBounds(entt::registry& reg, entt::entity h, const glm::vec3& p) {
    auto& t = reg.get<TransformComponent>(h);
    if (auto* b = reg.try_get<BoxColliderComponent>(h)) {
        glm::mat3 R = glm::mat3_cast(glm::quat(glm::radians(t.rotation)));
        glm::vec3 c = t.position + R * (b->offset * t.scale);
        glm::vec3 local = glm::transpose(R) * (p - c);
        glm::vec3 half = b->halfExtents * glm::abs(t.scale) + 0.3f;
        return std::abs(local.x) <= half.x && std::abs(local.y) <= half.y && std::abs(local.z) <= half.z;
    }
    if (auto* s = reg.try_get<SphereColliderComponent>(h)) {
        float r = s->radius * std::max({std::abs(t.scale.x), std::abs(t.scale.y), std::abs(t.scale.z)}) + 0.3f;
        return glm::distance(p, t.position + s->offset * t.scale) <= r;
    }
    return glm::distance(p, t.position) <= 1.5f;
}

void Scene::UpdateGame(float dt) {
    game.time += dt;
    UpdateTalk(dt);
    UpdateChoiceMenu();
    UpdateBag();
    UpdateRPG(dt);
    UpdateSystems(dt);
    UpdateCombat(dt);
    UpdateBrains(dt);
    UpdateChanges(dt);
    for (size_t i = 0; i < m_corpses.size();) {   // fallen characters leave after a while
        if (game.time >= m_corpses[i].removeAt) {
            if (m_registry.valid(m_corpses[i].e)) DestroyEntity(Entity(m_corpses[i].e, this));
            m_corpses.erase(m_corpses.begin() + i);
        } else ++i;
    }
    if (game.messageTime > 0.0f) game.messageTime -= dt;
    if (game.damageFlash > 0.0f) game.damageFlash = std::max(0.0f, game.damageFlash - dt * 1.5f);
    for (auto [h, hp] : m_registry.view<HealthComponent>().each()) {
        hp.invulnerable = std::max(0.0f, hp.invulnerable - dt);
        hp.hitFlash = std::max(0.0f, hp.hitFlash - dt);
    }
    Entity player = Player();
    glm::vec3 pp = player ? player.Transform().position : glm::vec3(1e9f);
    // falling out of the world counts as a death
    if (player && pp.y < -60.0f) {
        if (auto* h = player.TryGet<HealthComponent>()) { h->invulnerable = 0.0f; Damage(player, h->maxHp * 10.0f); }
        else { player.Transform().position = game.checkpoint; if (auto* rb = player.TryGet<RigidBodyComponent>()) rb->velocity = glm::vec3(0); }
    }

    // tweens (doors, lifts)
    for (auto it = m_tweens.begin(); it != m_tweens.end();) {
        if (!m_registry.valid(it->e)) { it = m_tweens.erase(it); continue; }
        it->t += dt;
        float k = glm::clamp(it->t / it->duration, 0.0f, 1.0f);
        float s = k * k * (3.0f - 2.0f * k);
        auto& tf = m_registry.get<TransformComponent>(it->e);
        tf.position = glm::mix(it->fromPos, it->toPos, s);
        tf.rotation = glm::mix(it->fromRot, it->toRot, s);
        if (k >= 1.0f) it = m_tweens.erase(it); else ++it;
    }

    // delayed rule steps
    if (!m_pendingSteps.empty()) {
        std::vector<PendingStep> due;
        for (auto it = m_pendingSteps.begin(); it != m_pendingSteps.end();) {
            it->time -= dt;
            if (it->time <= 0.0f) { due.push_back(*it); it = m_pendingSteps.erase(it); } else ++it;
        }
        for (auto& d : due) {
            Entity self = m_registry.valid(d.self) ? Entity(d.self, this) : Entity();
            Entity other = m_registry.valid(d.other) ? Entity(d.other, this) : Entity();
            DoStep(self, other, d.step);
        }
    }

    // polled triggers
    std::vector<entt::entity> ruled;
    for (auto h : m_registry.view<RulesComponent>()) ruled.push_back(h);
    for (auto h : ruled) {
        if (!m_registry.valid(h) || !m_registry.get<TagComponent>(h).active) continue;
        Entity e(h, this);
        auto rules = m_registry.get<RulesComponent>(h).rules.size();
        for (size_t i = 0; i < rules; ++i) {
            if (!m_registry.valid(h)) break;
            auto& list = m_registry.get<RulesComponent>(h).rules;
            if (i >= list.size()) break;
            Rule& r = list[i];
            if (r.once && r.fired) continue;
            bool fire = false;
            switch (r.trigger) {
                case RuleTrigger::EveryNSeconds:
                    r.timer += dt;
                    if (r.timer >= std::max(r.value, 0.05f)) { r.timer = 0.0f; fire = true; }
                    break;
                case RuleTrigger::AfterNSeconds:
                    r.timer += dt;
                    fire = r.timer >= r.value;
                    break;
                case RuleTrigger::KeyPressed: fire = Input::KeyPressed(KeyFromName(r.arg.empty() ? "E" : r.arg)); break;
                case RuleTrigger::PlayerInteracts: {
                    float radius = r.value > 0.1f ? r.value : 2.5f;
                    if (player && glm::distance(pp, m_registry.get<TransformComponent>(h).position) <= radius) {
                        hudPrompt = "E   " + (r.arg.empty() ? std::string("Interact") : r.arg);
                        fire = Input::KeyPressed(Key::E);
                    }
                    break;
                }
                case RuleTrigger::ScoreReaches: fire = game.score >= (int)r.value; break;
                case RuleTrigger::AllCollected: {
                    size_t count = 0;
                    for (auto& t : FindAllWithTag(r.arg.empty() ? "Collectible" : r.arg)) if (t.Get<TagComponent>().active) ++count;
                    if (count > 0) r.inside = true;
                    fire = r.inside && count == 0;
                    break;
                }
                case RuleTrigger::PlayerLeaves: {
                    bool in = player && InsideBounds(m_registry, h, pp);
                    fire = r.inside && !in;
                    r.inside = in;
                    break;
                }
                default: break;
            }
            if (!fire) continue;
            if (!r.requires.empty() && !HasItem(r.requires)) continue;
            r.fired++;
            std::vector<RuleStep> steps = r.steps;
            RunSteps(e, player, steps);
        }
    }
}

} // namespace ember
