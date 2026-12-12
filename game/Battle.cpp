// Turn-based RPG battles (Final Fantasy / Octopath style).
//   Battler - a hero, an ally or an enemy with HP, MP, attack, defence, magic, speed, level and skills.
//             Touching an enemy Battler starts a battle right there: the party lines up on one side, the enemies on
//             the other, the camera moves to a side view and everyone takes turns by speed.
//   Commands: Attack, Skills, Items (Potion, Ether, Phoenix feather), Defend, Run.
//   Skills are the Battler's abilities (Abilities component, 3.4) that can be used in turn-based battles: their power,
//   MP cost, damage type (the target's weaknesses and resistances apply) and the level they are learned at.
//   Winning gives experience (levels up, on the Progression component when it has one), gold (score) and sometimes an item.
#include "Common.h"

#include <algorithm>
#include <cmath>

using namespace ember;
using namespace ember::game;

namespace {

// A skill as a battle sees it, read from an ability.
struct Skill { std::string name; int mp = 0; float power = 1.0f; int kind = 0; std::string fx, type; };   // kind 0 physical, 1 magic, 2 heal
Skill SkillOf(const AbilityDef& a) {
    Skill k;
    k.name = a.name;
    k.mp = a.costStat.empty() ? 0 : (int)std::round(a.cost);
    k.power = a.power;
    k.kind = (a.damage < 0.0f || (AbilityKind)a.kind == AbilityKind::Self) ? 2 : (AbilityKind)a.kind == AbilityKind::Melee || (AbilityKind)a.kind == AbilityKind::Dash ? 0 : 1;
    k.fx = a.hitEffect.empty() ? (k.kind == 2 ? "Fireflies" : "Sparks") : a.hitEffect;
    k.type = a.damageType;
    return k;
}
// The five skills of older versions (and the ones a new Battler starts with), as abilities.
const char* kOldSkills[] = {"powerStrike", "fire", "ice", "thunder", "heal"};
AbilityDef BattleSkill(const std::string& key) {
    AbilityDef a;
    a.key = "";
    a.costStat = "MP";
    a.realTime = false;
    if (key == "powerStrike") { a.name = "Power strike"; a.kind = (int)AbilityKind::Melee; a.power = 1.8f; a.cost = 4; a.damage = 30; }
    else if (key == "fire") { a.name = "Fire"; a.kind = (int)AbilityKind::Projectile; a.power = 1.7f; a.cost = 6; a.damage = 25; a.damageType = "Fire"; a.hitEffect = "Fire"; a.color = {1.0f, 0.5f, 0.15f}; }
    else if (key == "ice") { a.name = "Ice"; a.kind = (int)AbilityKind::Projectile; a.power = 1.6f; a.cost = 6; a.damage = 22; a.damageType = "Ice"; a.hitEffect = "Mist"; a.color = {0.6f, 0.85f, 1.0f}; }
    else if (key == "thunder") { a.name = "Thunder"; a.kind = (int)AbilityKind::Shot; a.power = 2.5f; a.cost = 11; a.damage = 40; a.damageType = "Thunder"; a.hitEffect = "Sparks"; a.range = 30; a.color = {1.0f, 0.95f, 0.5f}; }
    else { a.name = "Heal"; a.kind = (int)AbilityKind::Area; a.power = 1.5f; a.cost = 5; a.damage = -30; a.radius = 4; a.damageType = "Holy"; a.hitEffect = "Fireflies"; }
    return a;
}
const char* kItems[] = {"Potion", "Ether", "Phoenix feather"};
const char* kItemInfo[] = {"Restores 45% HP", "Restores 40% MP", "Brings a fallen ally back"};

uint32_t g_rng = 12345u;
float Rnd() { g_rng = g_rng * 1664525u + 1013904223u; return (g_rng >> 8) / 16777216.0f; }

}   // namespace

class Battler : public Script {
public:
    float hp = -1.0f, mp = 0.0f;
    int level = 1, xp = 0;
    bool defending = false, inBattle = false, ragdolled = false;
    float cooldown = 0.0f, bob = 0.0f;
    glm::vec3 home{0.0f}, slot{0.0f};
    float homeYaw = 0.0f, slotYaw = 0.0f;
    glm::vec3 offset{0.0f};                  // lunges during an attack
    float flinch = 0.0f;
    bool scheduledRevive = false;

    bool Party() { return PI("side") == 0; }
    bool Alive() { return hp > 0.0f; }
    float Grow() { return 1.0f + 0.11f * (level - 1); }
    float MaxHp() { return std::round(P("hp") * Grow()); }
    float MaxMp() { return std::round(P("mp") * (1.0f + 0.08f * (level - 1))); }
    float Atk() { return P("attack") * Grow(); }
    float Def() { return P("defense") * Grow(); }
    float Mag() { return P("magic") * Grow(); }
    float Spd() { return P("speed") * (1.0f + 0.05f * (level - 1)); }
    std::string Name() { std::string n = PS("name"); return n.empty() ? entity.Name() : n; }
    // The abilities usable in battles that it has learned (by level), as indexes into its Abilities list.
    std::vector<int> Skills() {
        std::vector<int> v;
        auto* c = TryGet<AbilitiesComponent>();
        if (!c) return v;
        Scene& w = World();
        for (size_t i = 0; i < c->list.size(); ++i) {
            const AbilityDef& a = c->list[i];
            if (!a.turnBased || a.minLevel > level || (!a.needsFlag.empty() && !w.Flag(a.needsFlag))) continue;
            v.push_back((int)i);
        }
        return v;
    }
    Skill SkillAt(int i) {
        auto* c = TryGet<AbilitiesComponent>();
        return c && i >= 0 && i < (int)c->list.size() ? SkillOf(c->list[i]) : Skill();
    }

    void OnCreate() override {
        // saved before 3.4: the skills were switches on the behaviour; now they are abilities
        auto& c = entity.GetOrAdd<AbilitiesComponent>();
        bool any = false;
        for (auto& a : c.list) any |= a.turnBased;
        if (!any) {
            for (int k = 0; k < 5; ++k) {
                bool on = Script::slot && Script::slot->params.num.count(kOldSkills[k]) ? Script::slot->params.num.at(kOldSkills[k]) > 0.5f : k < 2;
                if (on) c.list.push_back(BattleSkill(kOldSkills[k]));
            }
            c.cooldown.clear();
            c.ammo.clear();
        }
        if (!IsPlayer(entity)) c.playerKeys = false;
        if (auto* pr = TryGet<ProgressionComponent>()) level = pr->level;
        else level = std::max(1, PI("level"));
        hp = MaxHp();
        mp = MaxMp();
        home = Transform().position;
        g_rng ^= (uint32_t)entity.ID() * 2654435761u;
    }
    void OnUpdate(float dt) override;
    void Pose(float dt);
    void Follow(float dt);
};

// ============================================================ the director ===
// One battle at a time; ticked once per frame by the first Battler that updates.
struct BattleDirector {
    enum Phase { None, Intro, NextTurn, Command, Act, Victory, Defeat, Escaped };
    Scene* scene = nullptr;
    Phase phase = None;
    float t = 0.0f, lastTick = -1.0f;
    std::vector<Entity> units;               // party first, then enemies
    std::vector<int> order;
    int actor = -1;
    // what the actor does
    int cmd = 0;                             // 0 attack, 1 skill, 2 item, 3 defend, 4 run
    int skill = -1, item = -1, target = -1;
    int menu = 0;                            // 0 main, 1 skills, 2 items, 3 target
    int sel = 0;
    bool hitDone = false;
    glm::vec3 centre{0.0f}, axis{1, 0, 0};
    int xpGain = 0, goldGain = 0;
    std::vector<std::string> drops;

    static BattleDirector& Get() { static BattleDirector d; return d; }
    Battler* B(int i) { return i >= 0 && i < (int)units.size() && units[i] ? FindBehaviour<Battler>(units[i], "Battler") : nullptr; }
    bool PartyIdx(int i) { auto* b = B(i); return b && b->Party(); }
    int AliveCount(bool party) {
        int n = 0;
        for (int i = 0; i < (int)units.size(); ++i) if (auto* b = B(i); b && b->Party() == party && b->Alive()) ++n;
        return n;
    }
    // top of a unit: from its model's size (a slime is low, a golem tall)
    static glm::vec3 Head(Entity e) {
        auto& t = e.Transform();
        float top = 1.9f;
        if (auto* mr = e.TryGet<MeshRendererComponent>()) if (Model* m = Assets::GetModel(mr->mesh)) top = m->boundsMax.y;
        return t.position + glm::vec3(0.0f, top * std::abs(t.scale.y) + 0.15f, 0.0f);
    }
    static float Lift(Entity e) {   // models centred on their middle (spheres) stand on the ground, not in it
        if (auto* mr = e.TryGet<MeshRendererComponent>()) if (Model* m = Assets::GetModel(mr->mesh); m && m->boundsMin.y < 0.0f)
            return -m->boundsMin.y * std::abs(e.Transform().scale.y);
        return 0.0f;
    }
    void Popup(Scene& w, int i, const std::string& text, glm::vec4 col) {
        auto* b = B(i);
        if (!b) return;
        glm::vec3 at = Head(units[i]) + glm::vec3(0, 0.3f, 0);
        for (auto& p : w.game.battle.popups) if (glm::length(glm::vec2(p.pos.x - at.x, p.pos.z - at.z)) < 0.3f && p.time < 0.8f) at.y += 0.45f;
        w.game.battle.popups.push_back({at, text, col, 0.0f});
    }

    void Begin(Scene& w, Battler* foe) {
        scene = &w;
        units.clear();
        Entity player = w.Player();
        if (!player) return;
        // the party: the player and every party Battler near it; the enemies: the one touched and its friends
        std::vector<Entity> party, enemies;
        auto* pb = FindBehaviour<Battler>(player, "Battler");
        if (!pb || !pb->Alive()) return;
        party.push_back(player);
        glm::vec3 pp = player.Transform().position, fp = foe->entity.Transform().position;
        for (auto [h, sc, tag] : w.Registry().view<ScriptComponent, TagComponent>().each()) {
            if (!tag.active || !sc.Has("Battler")) continue;
            Entity e(h, &w);
            auto* b = FindBehaviour<Battler>(e, "Battler");
            if (!b || e == player || b->hp <= 0.0f) continue;
            glm::vec3 p = e.Transform().position;
            if (b->Party() && glm::length(p - pp) < 30.0f && party.size() < 4) party.push_back(e);
            if (!b->Party() && (e == foe->entity || glm::length(p - fp) < foe->P("group")) && enemies.size() < 5) enemies.push_back(e);
        }
        if (enemies.empty()) return;
        units = party;
        units.insert(units.end(), enemies.begin(), enemies.end());
        // the arena: where they met, lined up face to face
        axis = fp - pp;
        axis.y = 0.0f;
        axis = glm::length(axis) > 0.01f ? glm::normalize(axis) : glm::vec3(1, 0, 0);
        centre = (pp + fp) * 0.5f;
        glm::vec3 side(-axis.z, 0.0f, axis.x);
        auto place = [&](std::vector<Entity>& list, float along, float face) {
            for (size_t i = 0; i < list.size(); ++i) {
                auto* b = FindBehaviour<Battler>(list[i], "Battler");
                b->inBattle = true;
                b->home = list[i].Transform().position;
                b->homeYaw = list[i].Transform().rotation.y;
                float across = ((float)i - (list.size() - 1) * 0.5f) * 1.9f;
                glm::vec3 s = centre + axis * along + side * across + axis * (std::abs(across) * 0.25f * (along < 0 ? -1.0f : 1.0f));
                float g;
                Scene::RayHit hit;
                if (w.Raycast(s + glm::vec3(0, 3, 0), {0, -1, 0}, 10.0f, hit, list[i])) s.y = hit.point.y;
                else if (w.TerrainHeight(s.x, s.z, g)) s.y = g;
                else s.y = list[i].Transform().position.y;
                s.y += Lift(list[i]);
                b->slot = s;
                b->slotYaw = YawOf(axis * face);
                b->defending = false;
                b->offset = glm::vec3(0.0f);
            }
        };
        place(party, -2.6f, 1.0f);
        place(enemies, 2.6f, -1.0f);
        auto& hud = w.game.battle;
        hud = Scene::GameState::BattleHud();
        hud.active = true;
        hud.banner = enemies.size() > 1 ? "ENEMIES APPEAR!" : "BATTLE!";
        hud.bannerTime = 0.0f;
        phase = Intro;
        t = 0.0f;
        order.clear();
        actor = -1;
        xpGain = goldGain = 0;
        drops.clear();
        float spread = std::max(party.size(), enemies.size()) * 1.9f;
        glm::vec3 camPos = centre - axis * 1.6f + side * (6.5f + spread * 0.8f) + glm::vec3(0, 2.6f, 0);
        w.SetCameraOverride(true, camPos, centre + glm::vec3(0, 0.7f, 0), 48.0f);
        Audio::Play("sounds/thunder.wav", 0.25f);
    }

    void End(Scene& w, bool escaped) {
        for (int i = 0; i < (int)units.size(); ++i) {
            auto* b = B(i);
            if (!b) continue;
            b->inBattle = false;
            b->offset = glm::vec3(0.0f);
            b->defending = false;
            if (b->ragdolled) { w.StopRagdoll(units[i]); b->ragdolled = false; }
            if (b->Party()) {
                if (!b->Alive()) b->hp = 1.0f;   // the fallen get up with 1 HP
                units[i].Transform().position = b->slot;
            } else if (!b->Alive()) {
                w.SpawnEffect("Debris Dust", units[i].Transform().position + glm::vec3(0, 0.5f, 0), 1.0f);
                w.NotifyRules(units[i], RuleTrigger::Dies);     // rules like "when it dies: win the game" still work
                units[i].Get<TagComponent>().active = false;   // defeated enemies leave the world
            } else if (escaped) {
                b->cooldown = 4.0f;
                units[i].Transform().position = b->home;
            }
            if (auto* rb = units[i].TryGet<RigidBodyComponent>()) rb->velocity = glm::vec3(0.0f);
        }
        if (escaped) if (Entity p = w.Player()) p.Transform().position = units.empty() ? p.Transform().position : p.Transform().position - axis * 2.0f;
        w.SetCameraOverride(false);
        w.game.battle.active = false;
        units.clear();
        phase = None;
    }

    // -------------------------------------------------------------- menus ---
    void OpenMenu(Scene& w) {
        auto& hud = w.game.battle;
        auto* a = B(actor);
        hud.options.clear();
        hud.details.clear();
        hud.optionOk.clear();
        hud.menuOpen = true;
        if (menu == 0) {
            hud.title = a->Name();
            for (const char* o : {"Attack", "Skills", "Items", "Defend", "Run"}) { hud.options.push_back(o); hud.details.push_back(""); hud.optionOk.push_back(true); }
            hud.optionOk[1] = !a->Skills().empty();
        } else if (menu == 1) {
            hud.title = "Skills";
            for (int s : a->Skills()) {
                Skill k = a->SkillAt(s);
                hud.options.push_back(k.name);
                hud.details.push_back((k.mp ? std::to_string(k.mp) + " MP" : std::string("")) + (k.type.empty() || k.type == "Physical" ? "" : "   " + k.type));
                hud.optionOk.push_back(a->mp >= k.mp);
            }
        } else if (menu == 2) {
            hud.title = "Items";
            for (int k = 0; k < 3; ++k) {
                int n = (int)std::count(w.game.items.begin(), w.game.items.end(), std::string(kItems[k]));
                hud.options.push_back(kItems[k]);
                hud.details.push_back("x" + std::to_string(n) + "   " + kItemInfo[k]);
                hud.optionOk.push_back(n > 0);
            }
        } else {
            hud.title = "Choose a target";
            for (int i : Targets()) { hud.options.push_back(B(i)->Name()); hud.details.push_back(""); hud.optionOk.push_back(true); }
        }
        sel = std::clamp(sel, 0, std::max(0, (int)hud.options.size() - 1));
        hud.selected = sel;
    }
    // who the chosen command can be used on
    std::vector<int> Targets() {
        std::vector<int> v;
        bool friendly = (cmd == 1 && skill >= 0 && B(actor)->SkillAt(skill).kind == 2) || cmd == 2;
        bool revive = cmd == 2 && item == 2;
        for (int i = 0; i < (int)units.size(); ++i) {
            auto* b = B(i);
            if (!b) continue;
            if (friendly && b->Party() != B(actor)->Party()) continue;
            if (!friendly && b->Party() == B(actor)->Party()) continue;
            if (revive ? b->Alive() : !b->Alive()) continue;
            v.push_back(i);
        }
        return v;
    }
    int SkillIndexFromMenu(int m) {
        auto list = B(actor)->Skills();
        return m >= 0 && m < (int)list.size() ? list[m] : -1;
    }
    void Choose(Scene& w, int option) {
        auto& hud = w.game.battle;
        if (option < 0 || option >= (int)hud.options.size() || !hud.optionOk[option]) { Audio::Play("sounds/land.wav", 0.3f); return; }
        Audio::Play("sounds/coin.wav", 0.2f);
        if (menu == 0) {
            cmd = option;
            if (cmd == 0) { menu = 3; sel = 0; }
            else if (cmd == 1) { menu = 1; sel = 0; }
            else if (cmd == 2) { menu = 2; sel = 0; }
            else { StartAct(w); return; }
        } else if (menu == 1) {
            skill = SkillIndexFromMenu(option);
            menu = 3; sel = 0;
        } else if (menu == 2) {
            item = option;
            menu = 3; sel = 0;
        } else {
            auto tg = Targets();
            target = tg[option];
            StartAct(w);
            return;
        }
        if (menu == 3 && Targets().empty()) { menu = 0; sel = 0; }
        OpenMenu(w);
    }
    void Back(Scene& w) {
        if (menu == 0) return;
        menu = menu == 3 ? (cmd == 1 ? 1 : cmd == 2 ? 2 : 0) : 0;
        sel = 0;
        OpenMenu(w);
    }

    void CpuChoose() {
        auto* a = B(actor);
        cmd = 0; skill = -1; item = -1;
        // heal a hurt friend if it can
        for (int s : a->Skills()) {
            Skill k = a->SkillAt(s);
            if (k.kind != 2 || a->mp < k.mp) continue;
            for (int i = 0; i < (int)units.size(); ++i)
                if (auto* b = B(i); b && b->Party() == a->Party() && b->Alive() && b->hp < b->MaxHp() * 0.4f) { cmd = 1; skill = s; target = i; return; }
        }
        std::vector<int> foes;
        for (int i = 0; i < (int)units.size(); ++i) if (auto* b = B(i); b && b->Party() != a->Party() && b->Alive()) foes.push_back(i);
        if (foes.empty()) { cmd = 3; return; }
        target = foes[(size_t)(Rnd() * foes.size()) % foes.size()];
        if (Rnd() < 0.4f) {   // or a skill it can pay for
            std::vector<int> can;
            for (int s : a->Skills()) { Skill k = a->SkillAt(s); if (k.kind != 2 && a->mp >= k.mp) can.push_back(s); }
            // a foe's weakness is worth aiming at
            if (!can.empty() && target >= 0)
                for (int s : can) if (scene->DamageMultiplier(units[target], a->SkillAt(s).type) > 1.01f && Rnd() < 0.7f) { cmd = 1; skill = s; return; }
            if (!can.empty()) { cmd = 1; skill = can[(size_t)(Rnd() * can.size()) % can.size()]; }
        }
        if (Rnd() < 0.08f) cmd = 3;
    }

    void StartAct(Scene& w) {
        auto& hud = w.game.battle;
        hud.menuOpen = false;
        hud.options.clear();
        phase = Act;
        t = 0.0f;
        hitDone = false;
        auto* a = B(actor);
        a->defending = false;
        std::string who = a->Name();
        if (cmd == 0) hud.log = who + " attacks " + B(target)->Name() + "!";
        else if (cmd == 1) { Skill k = a->SkillAt(skill); hud.log = who + " uses " + k.name + "!"; a->mp -= k.mp; }
        else if (cmd == 2) {
            hud.log = who + " uses a " + std::string(kItems[item]) + ".";
            auto it = std::find(w.game.items.begin(), w.game.items.end(), std::string(kItems[item]));
            if (it != w.game.items.end()) w.game.items.erase(it);
        } else if (cmd == 3) { hud.log = who + " defends."; a->defending = true; }
        else hud.log = who + " tries to run...";
        Entity e = units[actor];
        bool melee = cmd == 0 || (cmd == 1 && a->SkillAt(skill).kind == 0);
        if (melee) PlayAnim(e, {"Run", "Walk"}, 1.3f);
        else if (cmd == 1 || cmd == 2) { PlayAnim(e, {"Cast", "Attack1", "Idle"}, 1.0f, false); }
        else if (cmd == 3) PlayAnim(e, {"Block", "Idle"});
    }

    float Duration() { bool melee = cmd == 0 || (cmd == 1 && B(actor)->SkillAt(skill).kind == 0); return melee ? 1.45f : cmd <= 2 ? 1.25f : 0.7f; }

    void Hit(Scene& w) {
        auto* a = B(actor);
        auto* d = target >= 0 ? B(target) : nullptr;
        if (cmd == 2 && d) {   // items
            if (item == 0) { float v = std::round(d->MaxHp() * 0.45f); d->hp = std::min(d->MaxHp(), d->hp + v); Popup(w, target, "+" + std::to_string((int)v), {0.4f, 1, 0.5f, 1}); }
            if (item == 1) { float v = std::round(d->MaxMp() * 0.4f); d->mp = std::min(d->MaxMp(), d->mp + v); Popup(w, target, "+" + std::to_string((int)v) + " MP", {0.4f, 0.7f, 1, 1}); }
            if (item == 2) {
                d->hp = std::round(d->MaxHp() * 0.4f);
                if (d->ragdolled) { w.StopRagdoll(units[target]); d->ragdolled = false; }
                Popup(w, target, "REVIVED", {1, 0.9f, 0.4f, 1});
            }
            w.SpawnEffect("Fireflies", units[target].Transform().position + glm::vec3(0, 1, 0), 0.6f);
            Audio::Play("sounds/coin.wav", 0.5f);
            return;
        }
        if (!d) return;
        Skill sk = cmd == 1 ? a->SkillAt(skill) : Skill();
        if (cmd == 1 && sk.kind == 2) {   // heal
            float v = std::round(a->Mag() * sk.power * (0.9f + 0.2f * Rnd()) + 8.0f);
            d->hp = std::min(d->MaxHp(), d->hp + v);
            Popup(w, target, "+" + std::to_string((int)v), {0.4f, 1, 0.5f, 1});
            w.SpawnEffect("Fireflies", units[target].Transform().position + glm::vec3(0, 1, 0), 0.8f);
            Audio::Play("sounds/coin.wav", 0.5f);
            return;
        }
        bool magic = cmd == 1 && sk.kind == 1;
        float power = cmd == 1 ? sk.power : 1.0f;
        std::string type = cmd == 1 && !sk.type.empty() ? sk.type : "Physical";
        float mult = w.DamageMultiplier(units[target], type);   // weaknesses and resistances (Resistances component)
        float dmg = magic ? a->Mag() * power * 1.5f - d->Def() * 0.5f : a->Atk() * power * (1.5f + 0.35f * Rnd()) - d->Def();
        dmg = std::max(1.0f, dmg * (0.9f + 0.2f * Rnd()));
        bool crit = !magic && Rnd() < 0.08f;
        if (crit) dmg *= 1.6f;
        if (d->defending) dmg *= 0.5f;
        dmg = std::round(dmg * mult);
        if (mult < 0.0f) {   // absorbs it
            d->hp = std::min(d->MaxHp(), d->hp - dmg);
            Popup(w, target, std::string(GT("ABSORBED")) + " +" + std::to_string((int)-dmg), {0.4f, 1, 0.5f, 1});
            return;
        }
        if (mult == 0.0f) { Popup(w, target, "IMMUNE", {0.75f, 0.75f, 0.8f, 1}); return; }
        d->hp = std::max(0.0f, d->hp - dmg);
        d->flinch = 1.0f;
        if (mult > 1.01f) Popup(w, target, "WEAK!", {1, 0.6f, 0.15f, 1});
        else if (mult < 0.99f) Popup(w, target, "RESIST", {0.7f, 0.75f, 0.85f, 1});
        Popup(w, target, (crit ? "CRITICAL " : "") + std::to_string((int)dmg), crit || mult > 1.01f ? glm::vec4(1, 0.8f, 0.2f, 1) : glm::vec4(1, 1, 1, 1));
        glm::vec3 at = units[target].Transform().position + glm::vec3(0, 1.1f, 0);
        if (magic) {
            w.SpawnEffect(sk.fx, at - glm::vec3(0, 0.8f, 0), sk.type == "Thunder" ? 1.5f : 1.0f);
            if (sk.type == "Thunder") { w.Shake(0.5f); Audio::Play("sounds/thunder.wav", 0.6f); }
            else if (sk.type == "Fire") Audio::Play("sounds/fire.wav", 0.6f);
        } else {
            w.SpawnEffect("Sparks", at, crit ? 0.9f : 0.5f);
            Audio::Play("sounds/crumble.wav", 0.4f);
            w.Shake(crit ? 0.35f : 0.15f);
        }
        if (!d->Alive()) {   // down: a ragdoll if it is an animated character, otherwise it sinks
            glm::vec3 push = glm::normalize(units[target].Transform().position - units[actor].Transform().position) * 3.0f + glm::vec3(0, 2, 0);
            d->ragdolled = w.StartRagdoll(units[target], push);
            Popup(w, target, d->Party() ? "KNOCKED OUT" : "DEFEATED", {1, 0.4f, 0.3f, 1});
            if (!d->Party()) {
                xpGain += d->PI("xp");
                goldGain += d->PI("gold");
                if (!d->PS("drop").empty() && Rnd() < d->P("dropChance")) drops.push_back(d->PS("drop"));
            }
        }
    }

    void Tick(Scene& w, float dt) {
        if (scene != &w || (phase != None && !w.game.battle.active)) { phase = None; units.clear(); scene = &w; }
        if (phase == None || lastTick == w.game.time) return;
        lastTick = w.game.time;
        auto& hud = w.game.battle;
        t += dt;
        hud.bannerTime += dt;
        for (auto& p : hud.popups) { p.time += dt; p.pos.y += dt * 0.6f; }
        while (!hud.popups.empty() && hud.popups.front().time > 1.6f) hud.popups.erase(hud.popups.begin());
        // status for the HUD
        hud.units.clear();
        for (int i = 0; i < (int)units.size(); ++i) {
            auto* b = B(i);
            if (!b) continue;
            Scene::GameState::BattleHud::Unit u;
            u.name = b->Name(); u.hp = b->hp; u.maxHp = b->MaxHp(); u.mp = b->mp; u.maxMp = b->MaxMp(); u.level = b->level;
            u.party = b->Party(); u.alive = b->Alive(); u.acting = i == actor; u.defending = b->defending;
            u.targeted = (phase == Command && menu == 3 && !Targets().empty() && Targets()[std::clamp(sel, 0, (int)Targets().size() - 1)] == i) ||
                         (phase == Act && i == target);
            u.head = Head(units[i]);
            hud.units.push_back(u);
        }
        hud.order.clear();
        for (int i : order) if (auto* b = B(i); b && b->Alive()) hud.order.push_back(b->Name());
        switch (phase) {
            case Intro:
                if (t > 1.4f) { hud.banner.clear(); phase = NextTurn; }
                break;
            case NextTurn: {
                if (AliveCount(false) == 0) { Finish(w, true); break; }
                if (AliveCount(true) == 0) { Finish(w, false); break; }
                while (!order.empty() && !(B(order.front()) && B(order.front())->Alive())) order.erase(order.begin());
                if (order.empty()) {   // a new round: the fastest go first
                    std::vector<std::pair<float, int>> sp;
                    for (int i = 0; i < (int)units.size(); ++i) if (auto* b = B(i); b && b->Alive()) sp.push_back({b->Spd() * (0.85f + 0.3f * Rnd()), i});
                    std::sort(sp.begin(), sp.end(), [](auto& x, auto& y) { return x.first > y.first; });
                    for (auto& p : sp) order.push_back(p.second);
                }
                actor = order.front();
                order.erase(order.begin());
                B(actor)->defending = false;
                t = 0.0f;
                if (B(actor)->Party() && B(actor)->PI("control") == 0) {
                    phase = Command; menu = 0; sel = 0; cmd = 0; skill = item = target = -1;
                    hud.log = "What will " + B(actor)->Name() + " do?";
                    OpenMenu(w);
                } else {
                    CpuChoose();
                    if (t >= 0.0f) StartAct(w);
                }
                break;
            }
            case Command: {
                int n = (int)hud.options.size();
                if (hud.hover >= 0 && hud.hover < n) sel = hud.hover;
                if (Input::KeyPressed(Key::W) || Input::KeyPressed(Key::Up) || Input::KeyPressed(Key::A) || Input::KeyPressed(Key::Left)) sel = (sel + n - 1) % std::max(n, 1);
                if (Input::KeyPressed(Key::S) || Input::KeyPressed(Key::Down) || Input::KeyPressed(Key::D) || Input::KeyPressed(Key::Right)) sel = (sel + 1) % std::max(n, 1);
                for (int k = 0; k < std::min(n, 9); ++k) if (Input::KeyPressed(Key::D1 + k)) { sel = k; Choose(w, k); break; }
                hud.selected = sel;
                if (phase != Command) break;
                if (hud.clicked >= 0) { int c = hud.clicked; hud.clicked = -1; sel = c; Choose(w, c); break; }
                if (t > 0.15f && (Input::KeyPressed(Key::Enter) || Input::KeyPressed(Key::E) || Input::KeyPressed(Key::Space))) Choose(w, sel);
                else if (Input::KeyPressed(Key::Backspace) || Input::KeyPressed(Key::Q) || Input::MousePressed(Mouse::Right)) Back(w);
                break;
            }
            case Act: {
                auto* a = B(actor);
                bool melee = cmd == 0 || (cmd == 1 && a->SkillAt(skill).kind == 0);
                if (melee && target >= 0) {   // run up, strike, run back
                    glm::vec3 to = units[target].Transform().position - a->slot;
                    to.y = 0.0f;
                    float dist = glm::length(to);
                    glm::vec3 dir = dist > 0.01f ? to / dist : axis;
                    float reach = std::max(0.0f, dist - 1.25f);
                    float k = t < 0.35f ? glm::smoothstep(0.0f, 0.35f, t) : t < 0.85f ? 1.0f : 1.0f - glm::smoothstep(0.85f, 1.25f, t);
                    a->offset = dir * reach * k;
                    if (t >= 0.35f && t < 0.4f) PlayAnim(units[actor], {skill == 0 ? "Attack2" : "Attack1", "Attack1", "Strike"}, 1.4f, false);
                    if (t >= 0.85f && t < 0.9f) PlayAnim(units[actor], {"Run", "Walk"}, 1.3f);
                    if (!hitDone && t >= 0.58f) { hitDone = true; Hit(w); }
                } else if (cmd == 1 || cmd == 2) {
                    if (!hitDone && t >= 0.55f) { hitDone = true; Hit(w); }
                } else if (cmd == 4 && !hitDone && t >= 0.5f) {
                    hitDone = true;
                    float mySpd = 0.0f, theirs = 0.0f;
                    for (int i = 0; i < (int)units.size(); ++i) if (auto* b = B(i); b && b->Alive()) (b->Party() ? mySpd : theirs) += b->Spd();
                    if (Rnd() < 0.45f + 0.25f * (mySpd - theirs) / std::max(1.0f, mySpd + theirs)) {
                        hud.banner = "ESCAPED"; hud.bannerTime = 0.0f; phase = Escaped; t = 0.0f; break;
                    }
                    hud.log = "Couldn't get away!";
                }
                if (t >= Duration()) {
                    a->offset = glm::vec3(0.0f);
                    if (a->Alive() && !a->ragdolled) PlayAnim(units[actor], {a->defending ? "Block" : "Idle", "Idle"});
                    phase = NextTurn;
                }
                break;
            }
            case Victory:
                if (t > 3.2f) End(w, false);
                break;
            case Defeat:
                if (t > 2.6f && w.game.result == 0) { End(w, false); w.Lose("Your party has fallen"); }
                break;
            case Escaped:
                if (t > 1.2f) End(w, true);
                break;
            default: break;
        }
    }

    void Finish(Scene& w, bool won) {
        auto& hud = w.game.battle;
        hud.menuOpen = false;
        t = 0.0f;
        hud.bannerTime = 0.0f;
        if (!won) { phase = Defeat; hud.banner = "DEFEAT"; return; }
        phase = Victory;
        hud.banner = "VICTORY";
        // rewards: experience for the standing party (levels up), gold, items
        std::string text = "+" + std::to_string(xpGain) + " XP   +" + std::to_string(goldGain) + " gold";
        int standing = std::max(1, AliveCount(true));
        for (int i = 0; i < (int)units.size(); ++i) {
            auto* b = B(i);
            if (!b || !b->Party() || !b->Alive()) continue;
            int gain = xpGain / standing + 1, before = b->level;
            auto known = b->Skills();
            if (auto* pr = units[i].TryGet<ProgressionComponent>()) {   // shared with the rest of the game (real-time fights, rules)
                w.GiveXP(units[i], gain);
                b->level = pr->level;
            } else {
                b->xp += gain;
                while (b->xp >= (int)(30.0f * std::pow((float)b->level, 1.5f))) {
                    b->xp -= (int)(30.0f * std::pow((float)b->level, 1.5f));
                    ++b->level;
                }
            }
            if (b->level > before) {
                b->hp = std::min(b->MaxHp(), b->hp + b->MaxHp() * 0.3f);
                b->mp = std::min(b->MaxMp(), b->mp + b->MaxMp() * 0.3f);
                Popup(w, i, std::string(GT("LEVEL UP!")) + " " + std::to_string(b->level), {1, 0.85f, 0.3f, 1});
                text += "   " + b->Name() + " reached level " + std::to_string(b->level);
                for (int s : b->Skills())
                    if (std::find(known.begin(), known.end(), s) == known.end()) text += " and learned " + b->SkillAt(s).name;
            }
            PlayAnim(units[i], {"Cast", "Idle"}, 1.0f, false);
        }
        if (goldGain) w.AddScore(goldGain);
        for (auto& d : drops) { w.GiveItem(d); text += "   " + d; }
        hud.rewards = text;
        Audio::Play("sounds/coin.wav", 0.5f);
    }
};

void Battler::OnUpdate(float dt) {
    if (auto* pr = TryGet<ProgressionComponent>(); pr && pr->level != level) {   // levels earned elsewhere (real-time fights, rules)
        level = pr->level;
        hp = std::min(hp, MaxHp());
    }
    Scene& w = World();
    auto& dir = BattleDirector::Get();
    dir.Tick(w, dt);
    cooldown -= dt;
    if (inBattle && dir.phase != BattleDirector::None) { Pose(dt); return; }
    inBattle = false;
    if (!Party()) {
        // an enemy that touches the player starts the battle
        Entity p = w.Player();
        if (Alive() && PB("startsBattle") && cooldown <= 0.0f && p && dir.phase == BattleDirector::None && !Blocked(w) && w.game.result == 0) {
            glm::vec3 d = p.Transform().position - Transform().position;
            if (glm::length(glm::vec2(d.x, d.z)) < P("touch") && std::abs(d.y) < 2.0f) dir.Begin(w, this);
        }
        if (!entity.Has<AnimatorComponent>()) {   // no skeleton (slimes...): squash and stretch
            bob += dt * 3.0f;
            float s = std::sin(bob);
            auto& sc = Transform().scale;
            float base = P("size");
            sc = glm::vec3(base * (1.0f + 0.06f * s), base * (1.0f - 0.08f * s), base * (1.0f + 0.06f * s));
        }
    } else if (entity != w.Player()) {
        Follow(dt);
    }
}

// In a battle: stand in the slot (plus the lunge), flinch when hit.
void Battler::Pose(float dt) {
    auto& t = Transform();
    if (ragdolled) return;
    flinch = std::max(0.0f, flinch - dt * 4.0f);
    glm::vec3 want = slot + offset;
    float k = 1.0f - std::exp(-dt * 10.0f);
    t.position = glm::mix(t.position, want, k);
    glm::vec3 face = glm::length(offset) > 0.2f ? offset : glm::vec3(0.0f);
    float yaw = glm::length(face) > 0.0f ? YawOf(face) : slotYaw;
    if (BattleDirector::Get().phase == BattleDirector::Act && glm::length(offset) > 0.2f && BattleDirector::Get().t > 0.85f) yaw = YawOf(-offset);
    float diff = std::fmod(yaw - t.rotation.y + 540.0f, 360.0f) - 180.0f;
    t.rotation.y += diff * std::min(1.0f, dt * 12.0f);
    t.rotation.x = flinch * 14.0f;
    if (auto* rb = entity.TryGet<RigidBodyComponent>()) rb->velocity = glm::vec3(0.0f);
    if (!entity.Has<AnimatorComponent>()) {
        bob += dt * 6.0f;
        float base = P("size"), s = std::sin(bob);
        t.scale = glm::vec3(base * (1.0f + 0.08f * s), base * (1.0f - 0.1f * s), base * (1.0f + 0.08f * s));
        if (!Alive()) t.scale.y = base * 0.2f;
    } else if (BattleDirector::Get().phase == BattleDirector::Intro || (BattleDirector::Get().phase == BattleDirector::Command && Alive())) {
        if (auto* an = entity.TryGet<AnimatorComponent>(); an && (an->clip == "Walk" || an->clip == "Run" || an->clip.empty())) PlayAnim(entity, {"Idle"});
    }
}

// Allies walk behind the player when it gets away.
void Battler::Follow(float dt) {
    Scene& w = World();
    Entity p = w.Player();
    if (!p || p == entity) return;
    auto& t = Transform();
    glm::vec3 d = p.Transform().position - t.position;
    d.y = 0.0f;
    float dist = glm::length(d);
    if (dist > 2.8f && !Blocked(w)) {
        glm::vec3 dirv = d / dist;
        float sp = dist > 6.0f ? 5.5f : 3.0f;
        t.position += dirv * sp * dt;
        float g;
        Scene::RayHit hit;
        if (w.Raycast(t.position + glm::vec3(0, 2, 0), {0, -1, 0}, 6.0f, hit, entity)) t.position.y = hit.point.y;
        else if (w.TerrainHeight(t.position.x, t.position.z, g)) t.position.y = g;
        t.rotation.y = YawOf(dirv);
        PlayAnim(entity, {dist > 6.0f ? "Run" : "Walk", "Walk"});
        if (dist > 25.0f) t.position = p.Transform().position - dirv * 2.0f;   // fell far behind: catch up
    } else {
        PlayAnim(entity, {"Idle"});
    }
}

// HUD clicks reach the director through the scene's battle state (see GameHud).
EMBER_BEHAVIOUR(Battler,
    BehaviourInfo("Battler (turn-based)", "Characters",
                  "Takes part in turn-based RPG battles. Heroes: the player and allies that follow it. Enemies: touching one "
                  "starts a battle with it and its friends nearby. Commands: Attack, Skills, Items, Defend, Run; winning gives "
                  "experience, levels, gold and items. Its skills are its Abilities that can be used in battles (learned at "
                  "their level); weaknesses come from its Resistances.", "shield-halved")
        .Choice("side", "Side", "Hero party|Enemy", 0)
        .Choice("control", "Who decides", "The player chooses|The computer", 0)
        .Text("name", "Name", "")
        .Int("level", "Level", 1, 1, 99)
        .Float("hp", "HP", 80.0f, 1.0f, 9999.0f)
        .Float("mp", "MP", 24.0f, 0.0f, 999.0f)
        .Float("attack", "Attack", 14.0f, 1.0f, 999.0f)
        .Float("defense", "Defence", 6.0f, 0.0f, 999.0f)
        .Float("magic", "Magic", 10.0f, 0.0f, 999.0f)
        .Float("speed", "Speed", 10.0f, 1.0f, 999.0f, "Who acts first")
        .Bool("startsBattle", "Enemy: touching it starts a battle", true)
        .Float("touch", "Enemy: touch distance", 1.6f, 0.3f, 10.0f)
        .Float("group", "Enemy: friends within", 6.0f, 0.0f, 50.0f, "Enemies this close join the battle")
        .Int("xp", "Enemy: experience it gives", 12, 0, 99999)
        .Int("gold", "Enemy: gold it gives", 8, 0, 99999)
        .Text("drop", "Enemy: item it may drop", "Potion")
        .Float("dropChance", "Enemy: drop chance", 0.3f, 0.0f, 1.0f)
        .Float("size", "Size (no skeleton)", 1.0f, 0.2f, 10.0f, "For blobs without a skeleton: they squash and stretch")
        .Setup([](Entity e) {
            auto& c = e.GetOrAdd<AbilitiesComponent>();
            bool any = false;
            for (auto& a : c.list) any |= a.turnBased;
            if (!any) { c.list.push_back(BattleSkill("powerStrike")); c.list.push_back(BattleSkill("fire")); }
        }))
