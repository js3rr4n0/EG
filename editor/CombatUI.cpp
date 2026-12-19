// Details sections for the combat building blocks (3.4): team, weaknesses and resistances, abilities, experience and
// levels - and the Combat tab of the Game data window (teams, damage types, lock-on).
#include "Editor.h"
#include "Icons.h"
#include "Lang.h"

#include <imgui.h>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <functional>

namespace editor {

namespace {

void Note(const char* text) {
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyle().Colors[ImGuiCol_TextDisabled]);
    ImGui::TextWrapped("%s", text);
    ImGui::PopStyleColor();
}

bool Changes(const char* id, std::vector<StatChange>& v, const char* addLabel) {
    bool changed = false;
    ImGui::PushID(id);
    int remove = -1;
    for (size_t i = 0; i < v.size(); ++i) {
        ImGui::PushID((int)i);
        ImGui::SetNextItemWidth(120.0f);
        changed |= TextField("##s", v[i].stat, "Health");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(90.0f);
        changed |= ImGui::DragFloat("##a", &v[i].amount, 0.5f, -10000.0f, 10000.0f, "%+.0f");
        ImGui::SameLine();
        if (ImGui::SmallButton(ICON_XMARK)) remove = (int)i;
        ImGui::PopID();
    }
    if (remove >= 0) { v.erase(v.begin() + remove); changed = true; }
    if (ImGui::SmallButton((std::string(ICON_PLUS "  ") + T(addLabel)).c_str())) { v.push_back({"Health", 10.0f}); changed = true; }
    ImGui::PopID();
    return changed;
}

// ---------------------------------------------------------------- presets ---
AbilityDef Ab(const char* name, AbilityKind kind, const char* key, float damage, float range, float cooldown) {
    AbilityDef a;
    a.name = name;
    a.kind = (int)kind;
    a.key = key;
    a.damage = damage;
    a.range = range;
    a.cooldown = cooldown;
    if (kind != AbilityKind::Melee) a.anim = kind == AbilityKind::Self || kind == AbilityKind::Area ? "Cast" : "";
    return a;
}
struct AbilityPreset { const char* name; std::function<AbilityDef()> make; };
const std::vector<AbilityPreset>& AbilityPresets() {
    static std::vector<AbilityPreset> p = {
        {"Sword slash", [] { auto a = Ab("Sword slash", AbilityKind::Melee, "Mouse Left", 20, 2.2f, 0.45f); a.sound = "sounds/land.wav"; return a; }},
        {"Heavy strike", [] { auto a = Ab("Heavy strike", AbilityKind::Melee, "Mouse Right", 40, 2.4f, 1.2f); a.costStat = "Stamina"; a.cost = 20;
             a.knockback = 9; a.power = 1.8f; return a; }},
        {"Punch", [] { auto a = Ab("Punch", AbilityKind::Melee, "Mouse Left", 10, 1.6f, 0.35f); a.anim = "Punch"; return a; }},
        {"Rifle", [] { auto a = Ab("Rifle", AbilityKind::Shot, "Mouse Left", 25, 80, 0.14f); a.hold = true; a.effect = "Sparks"; a.sound = "sounds/jump.wav";
             a.turnBased = false; return a; }},
        {"Pistol", [] { auto a = Ab("Pistol", AbilityKind::Shot, "Mouse Left", 30, 60, 0.35f); a.ammo = 12; a.effect = "Sparks"; a.sound = "sounds/jump.wav";
             a.turnBased = false; return a; }},
        {"Laser", [] { auto a = Ab("Laser", AbilityKind::Shot, "Mouse Left", 12, 60, 0.08f); a.hold = true; a.damageType = "Fire"; a.color = {1, 0.2f, 0.2f};
             a.turnBased = false; return a; }},
        {"Rocket launcher", [] { auto a = Ab("Rocket launcher", AbilityKind::Projectile, "Mouse Left", 70, 80, 1.2f); a.radius = 4; a.speed = 30;
             a.size = 0.3f; a.ammo = 10; a.damageType = "Fire"; a.color = {1, 0.55f, 0.2f}; a.turnBased = false; return a; }},
        {"Bow", [] { auto a = Ab("Bow", AbilityKind::Projectile, "Mouse Left", 30, 60, 0.6f); a.speed = 45; a.gravity = 0.35f; a.size = 0.08f;
             a.color = {0.55f, 0.4f, 0.25f}; return a; }},
        {"Grenade", [] { auto a = Ab("Grenade", AbilityKind::Projectile, "G", 60, 25, 2.0f); a.radius = 4; a.speed = 16; a.gravity = 1.0f; a.size = 0.18f;
             a.color = {0.25f, 0.4f, 0.2f}; a.turnBased = false; return a; }},
        {"Fireball", [] { auto a = Ab("Fireball", AbilityKind::Projectile, "Q", 25, 40, 0.8f); a.damageType = "Fire"; a.speed = 22; a.radius = 2;
             a.costStat = "Mana"; a.cost = 10; a.color = {1, 0.5f, 0.15f}; a.hitEffect = "Fire"; a.effect = "Fire"; a.power = 1.7f; return a; }},
        {"Ice shard", [] { auto a = Ab("Ice shard", AbilityKind::Projectile, "1", 20, 40, 0.6f); a.damageType = "Ice"; a.speed = 30; a.size = 0.15f;
             a.costStat = "Mana"; a.cost = 8; a.color = {0.6f, 0.85f, 1}; a.hitEffect = "Mist"; a.power = 1.6f; return a; }},
        {"Lightning", [] { auto a = Ab("Lightning", AbilityKind::Shot, "2", 35, 40, 1.5f); a.damageType = "Thunder"; a.costStat = "Mana"; a.cost = 15;
             a.color = {1, 0.95f, 0.5f}; a.sound = "sounds/thunder.wav"; a.power = 2.5f; return a; }},
        {"Drain life", [] { auto a = Ab("Drain life", AbilityKind::Shot, "", 15, 20, 2.0f); a.damageType = "Dark"; a.selfStats = {{"Health", 10}};
             a.costStat = "Mana"; a.cost = 10; a.color = {0.6f, 0.2f, 0.8f}; return a; }},
        {"Ground slam", [] { auto a = Ab("Ground slam", AbilityKind::Area, "R", 30, 4, 3.0f); a.radius = 4; a.knockback = 10; a.effect = "Debris Dust";
             a.anim = "Attack"; return a; }},
        {"Healing circle", [] { auto a = Ab("Healing circle", AbilityKind::Area, "3", -30, 4, 6.0f); a.radius = 4; a.damageType = "Holy";
             a.costStat = "Mana"; a.cost = 20; a.hitEffect = "Fireflies"; a.effect = "Fireflies"; a.power = 1.5f; return a; }},
        {"Heal", [] { auto a = Ab("Heal", AbilityKind::Self, "3", 0, 0, 4.0f); a.selfStats = {{"Health", 35}}; a.costStat = "Mana"; a.cost = 15;
             a.effect = "Fireflies"; a.hitEffect = ""; a.power = 1.5f; return a; }},
        {"Dash", [] { auto a = Ab("Dash", AbilityKind::Dash, "V", 0, 6, 1.2f); a.costStat = "Stamina"; a.cost = 15; a.effect = "Debris Dust";
             a.anim = "Run"; a.hitEffect = ""; a.turnBased = false; return a; }},
        {"Charge", [] { auto a = Ab("Charge", AbilityKind::Dash, "V", 25, 7, 3.0f); a.effect = "Debris Dust"; a.anim = "Run"; a.knockback = 8; return a; }},
    };
    return p;
}
// turn-based skills of older versions (BattleSkill in game/Battle.cpp)
std::vector<AbilityDef> BattleSkills() {
    auto mk = [](const char* name, AbilityKind k, float power, float mp, float dmg, const char* type, const char* fx) {
        AbilityDef a = Ab(name, k, "", dmg, k == AbilityKind::Shot ? 30.0f : 2.2f, 0.5f);
        a.power = power; a.costStat = "MP"; a.cost = mp; a.damageType = type; a.hitEffect = fx; a.realTime = false;
        if (k == AbilityKind::Area) a.radius = 4;
        return a;
    };
    return {mk("Power strike", AbilityKind::Melee, 1.8f, 4, 30, "Physical", "Sparks"), mk("Fire", AbilityKind::Projectile, 1.7f, 6, 25, "Fire", "Fire"),
            mk("Ice", AbilityKind::Projectile, 1.6f, 6, 22, "Ice", "Mist"), mk("Thunder", AbilityKind::Shot, 2.5f, 11, 40, "Thunder", "Sparks"),
            mk("Heal", AbilityKind::Area, 1.5f, 5, -30, "Holy", "Fireflies")};
}
[[maybe_unused]] const char* kAbilityTexts[] = {"Sword slash", "Heavy strike", "Punch", "Rifle", "Pistol", "Laser", "Rocket launcher", "Bow",
    "Grenade", "Fireball", "Ice shard", "Lightning", "Drain life", "Ground slam", "Healing circle", "Heal", "Dash", "Charge", "Power strike",
    "Fire", "Ice", "Thunder", "Melee", "Shot", "Projectile", "Area", "Self", "Dash", "Physical", "Poison", "Holy", "Dark", "Weak", "Resists",
    "Immune", "Absorbs", "Normal", "Player", "Enemy", "Neutral", "Fire creature", "Ice creature", "Undead", "Golem", "Machine"};

const char* kKeys[] = {"", "Mouse Left", "Mouse Right", "Mouse Middle", "Q", "R", "F", "G", "V", "Z", "X", "C", "1", "2", "3", "4", "5", "Shift",
                       "Space", "Tab"};
const char* kKindHelp[] = {"Hits what is in front, within its range", "Hits instantly along the aim (guns, lasers, lightning)",
                           "Something that flies (arrows, rockets, fireballs)", "Everything around the user (negative damage heals friends)",
                           "Only changes the user's stats (heals, buffs)", "A quick move along the aim; hurts what it passes"};

bool KeyCombo(const char* label, std::string& key) {
    bool changed = false;
    const char* shown = key.empty() ? T("(none)") : key.c_str();
    if (ImGui::BeginCombo(label, shown)) {
        for (const char* k : kKeys)
            if (ImGui::Selectable(*k ? k : T("(none)"), key == k)) { key = k; changed = true; }
        ImGui::EndCombo();
    }
    return changed;
}

bool TypeCombo(const char* label, std::string& type, const Scene& s) {
    bool changed = false;
    if (ImGui::BeginCombo(label, type.empty() ? T("(none)") : T(type.c_str()))) {
        for (auto& t : s.combat.damageTypes)
            if (ImGui::Selectable(T(t.c_str()), t == type)) { type = t; changed = true; }
        ImGui::EndCombo();
    }
    return changed;
}

bool EffectCombo(const char* label, std::string& fx) {
    bool changed = false;
    if (ImGui::BeginCombo(label, fx.empty() ? T("(none)") : fx.c_str())) {
        if (ImGui::Selectable(T("(none)"), fx.empty())) { fx.clear(); changed = true; }
        for (auto& p : ParticlePresets()) if (ImGui::Selectable(p.c_str(), p == fx)) { fx = p; changed = true; }
        ImGui::EndCombo();
    }
    return changed;
}

std::vector<std::string> TeamNames(const Scene& s) {
    std::vector<std::string> v;
    for (auto& t : s.combat.teams) v.push_back(t.name);
    for (const char* d : {"Player", "Enemy"}) if (std::find(v.begin(), v.end(), d) == v.end()) v.push_back(d);
    return v;
}

const char* MultiplierWord(float m) {
    return m < 0.0f ? "Absorbs" : m == 0.0f ? "Immune" : m > 1.01f ? "Weak" : m < 0.99f ? "Resists" : "Normal";
}

}   // namespace

bool Editor::StatusCombo(const char* label, std::string& status, const char* none) {
    bool changed = false;
    std::vector<std::string> names;
    for (auto& d : m_scene->statusDefs) names.push_back(d.name);
    for (auto& d : StatusPresets()) if (std::find(names.begin(), names.end(), d.name) == names.end()) names.push_back(d.name);
    if (ImGui::BeginCombo(label, status.empty() ? none : T(status.c_str()))) {
        if (ImGui::Selectable(none, status.empty())) { status.clear(); changed = true; }
        for (auto& n : names) if (ImGui::Selectable(T(n.c_str()), n == status)) { status = n; changed = true; }
        ImGui::EndCombo();
    }
    return changed;
}

// The list of abilities of an object, a form or a worn item (3.8: shared). True when abilities were added, removed or moved.
bool Editor::AbilityList(std::vector<AbilityDef>& list) {
    Scene& s = *m_scene;
    bool changed = false;
    int remove = -1, moveUp = -1;
    for (size_t i = 0; i < list.size(); ++i) {
        auto& a = list[i];
        ImGui::PushID((int)i);
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.13f, 0.15f, 0.18f, 1.0f));
        ImGui::BeginChild("##ab", {0, 0}, ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
        int kind = std::clamp(a.kind, 0, (int)AbilityKind::Count - 1);
        std::string head = a.name + "   (" + T(AbilityKindName((AbilityKind)kind)) + (a.key.empty() ? "" : ", " + a.key) + ")";
        bool node = ImGui::TreeNodeEx("##n", ImGuiTreeNodeFlags_DefaultOpen * (list.size() < 3), "%s", head.c_str());
        float right = ImGui::GetContentRegionAvail().x;
        if (i > 0) {
            ImGui::SameLine(right - 30);
            if (ImGui::SmallButton(ICON_ARROW_UP)) moveUp = (int)i;
        }
        ImGui::SameLine(right - 4);
        if (ImGui::SmallButton(ICON_TRASH)) remove = (int)i;
        if (node) {
            ImGui::PushItemWidth(-150.0f);
            TextField(T("Name"), a.name);
            if (ImGui::BeginCombo(T("Kind"), T(AbilityKindName((AbilityKind)kind)))) {
                for (int k = 0; k < (int)AbilityKind::Count; ++k) {
                    if (ImGui::Selectable(T(AbilityKindName((AbilityKind)k)), k == kind)) a.kind = k;
                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T(kKindHelp[k]));
                }
                ImGui::EndCombo();
            }
            KeyCombo(T("Key"), a.key);
            ImGui::SameLine();
            ImGui::Checkbox(T("hold"), &a.hold);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Keeps going while the key is held (automatic guns)"));
            AbilityKind k = (AbilityKind)kind;
            if (k != AbilityKind::Self) {
                ImGui::DragFloat(T("Damage"), &a.damage, 0.5f, -10000.0f, 10000.0f, "%.0f");
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Negative heals whoever it hits"));
                TypeCombo(T("Damage type"), a.damageType, s);
            }
            if (k != AbilityKind::Self && k != AbilityKind::Area) ImGui::DragFloat(k == AbilityKind::Dash ? T("Distance") : T("Range"), &a.range, 0.1f, 0.3f, 1000.0f, "%.1f m");
            if (k == AbilityKind::Area || k == AbilityKind::Shot || k == AbilityKind::Projectile)
                ImGui::DragFloat(k == AbilityKind::Area ? T("Radius") : T("Explosion radius"), &a.radius, 0.1f, 0.0f, 50.0f, a.radius > 0.0f ? "%.1f m" : T("none"));
            ImGui::DragFloat(T("Cooldown"), &a.cooldown, 0.02f, 0.0f, 120.0f, "%.2f s");
            ImGui::SetNextItemWidth(110.0f);
            TextField("##cost", a.costStat, T("Mana, Stamina..."));
            ImGui::SameLine();
            ImGui::SetNextItemWidth(70.0f);
            ImGui::DragFloat(T("Cost"), &a.cost, 0.2f, 0.0f, 10000.0f, "%.0f");
            ImGui::DragInt(T("Ammo"), &a.ammo, 0.2f, 0, 9999, a.ammo > 0 ? "%d" : T("endless"));
            if (ImGui::BeginCombo(T("Needs item"), a.needsItem.empty() ? T("(none)") : a.needsItem.c_str())) {
                if (ImGui::Selectable(T("(none)"), a.needsItem.empty())) a.needsItem.clear();
                for (auto& d : s.itemDefs) if (ImGui::Selectable(d.name.c_str(), d.name == a.needsItem)) a.needsItem = d.name;
                ImGui::EndCombo();
            }
            if (!a.needsItem.empty()) { ImGui::SameLine(); ImGui::Checkbox(T("uses one"), &a.usesItem); }
            ImGui::DragInt(T("Unlocks at level"), &a.minLevel, 0.1f, 1, 100);
            TextField(T("Or when flag is set"), a.needsFlag, T("empty = always"));
            if (k == AbilityKind::Projectile) {
                ImGui::DragFloat(T("Speed"), &a.speed, 0.2f, 1.0f, 300.0f, "%.0f m/s");
                ImGui::DragFloat(T("Gravity"), &a.gravity, 0.01f, 0.0f, 3.0f, "%.2f");
                ImGui::DragFloat(T("Size"), &a.size, 0.005f, 0.02f, 3.0f, "%.2f m");
            }
            if (k == AbilityKind::Projectile || k == AbilityKind::Shot) ImGui::ColorEdit3(T("Colour"), glm::value_ptr(a.color));
            if (k != AbilityKind::Self) ImGui::DragFloat(T("Knockback"), &a.knockback, 0.1f, 0.0f, 50.0f, "%.1f");
            TextField(T("Animation"), a.anim, "Attack, Cast, Punch...");
            if (k != AbilityKind::Self) {
                ImGui::SliderFloat(T("Lands after"), &a.hitDelay, 0.0f, 1.5f, a.hitDelay > 0.0f ? "%.2f s" : T("at once"));
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Seconds into the animation when the hit lands: when the fist reaches, the sword swings through, the arrow leaves. Being stunned or knocked out before then cancels it."));
            }
            EffectCombo(T("Effect when used"), a.effect);
            if (k != AbilityKind::Self) EffectCombo(T("Effect where it hits"), a.hitEffect);
            TextField(T("Sound"), a.sound, "sounds/...");
            if (k != AbilityKind::Self) TextField(T("Sound when it hits"), a.hitSound, "sounds/hit_1.ogg; sounds/hit_2.ogg");
            ImGui::PopItemWidth();
            Note(T("Changes the user's stats when used:"));
            Changes("##self", a.selfStats, "Add a stat change");
            if (k != AbilityKind::Self) {
                Note(T("Changes the stats of what it hits:"));
                Changes("##tgt", a.targetStats, "Add a stat change");
                ImGui::PushItemWidth(-150.0f);
                StatusCombo(T("Status effect it gives"), a.status, T("(none)"));
                if (!a.status.empty()) ImGui::SliderFloat(T("Chance"), &a.statusChance, 0.05f, 1.0f, "%.2f");
                ImGui::PopItemWidth();
            }
            if (!a.fromItem.empty()) ImGui::TextDisabled("%s %s", T("Given by"), a.fromItem.c_str());
            ImGui::Checkbox(T("Real time"), &a.realTime);
            ImGui::SameLine();
            ImGui::Checkbox(T("Turn-based battles"), &a.turnBased);
            if (a.turnBased) {
                ImGui::SameLine();
                ImGui::SetNextItemWidth(80.0f);
                ImGui::DragFloat(T("Power"), &a.power, 0.02f, 0.1f, 10.0f, "x%.2f");
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("In battles: multiplies attack (melee) or magic (the rest)"));
            }
            ImGui::TreePop();
        }
        ImGui::EndChild();
        ImGui::PopStyleColor();
        ImGui::PopID();
    }
    if (remove >= 0) { list.erase(list.begin() + remove); changed = true; Snapshot(); }
    if (moveUp > 0) { std::swap(list[moveUp], list[moveUp - 1]); changed = true; Snapshot(); }
    if (ImGui::Button((std::string(ICON_PLUS "  ") + T("Add ability")).c_str())) ImGui::OpenPopup("##apreset");
    if (ImGui::BeginPopup("##apreset")) {
        for (auto& p : AbilityPresets())
            if (ImGui::MenuItem(T(p.name))) { list.push_back(p.make()); changed = true; Snapshot(); }
        if (ImGui::BeginMenu(T("For turn-based battles"))) {
            for (auto& a : BattleSkills()) if (ImGui::MenuItem(T(a.name.c_str()))) { list.push_back(a); Snapshot(); }
            ImGui::EndMenu();
        }
        ImGui::Separator();
        if (ImGui::MenuItem(T("Your own"))) { list.push_back(Ab("Ability", AbilityKind::Melee, "", 10, 2.0f, 0.5f)); Snapshot(); }
        ImGui::EndPopup();
    }
    return changed;
}

// ============================================================ Details ===
void Editor::DetailsCombat(Entity e) {
    Scene& s = *m_scene;
    // ---------------------------------------------------------------- team
    if (auto* tc = e.TryGet<TeamComponent>()) {
        if (ImGui::CollapsingHeader((std::string(ICON_USERS "  ") + T("Team") + "###team").c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::SetNextItemWidth(-140.0f);
            if (ImGui::BeginCombo(T("Team"), tc->team.c_str())) {
                for (auto& n : TeamNames(s)) if (ImGui::Selectable(n.c_str(), n == tc->team)) tc->team = n;   // names are data, like stat names
                ImGui::EndCombo();
            }
            ImGui::SetNextItemWidth(-140.0f);
            TextField(T("Or type one"), tc->team);
            Note(T("Teams decide who fights whom: abilities, turrets and chasers hurt foes and leave friends alone. Make teams and friendships in Game data > Combat. Without a Team, the tag decides (Player / Enemy)."));
            if (ImGui::SmallButton((std::string(ICON_TRASH "  ") + T("Remove team")).c_str())) { e.Remove<TeamComponent>(); Snapshot(); }
        }
    }
    // ---------------------------------------------------------------- resistances
    if (auto* rc = e.TryGet<ResistancesComponent>()) {
        bool open = ImGui::CollapsingHeader((std::string(ICON_SHIELD_HALVED "  ") + T("Weaknesses and resistances") + "###resist").c_str(), ImGuiTreeNodeFlags_DefaultOpen);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("How much of each damage type it takes: x2 weak, x0.5 resists, x0 immune, below 0 it heals."));
        if (open) {
            int remove = -1;
            for (size_t i = 0; i < rc->list.size(); ++i) {
                auto& r = rc->list[i];
                ImGui::PushID((int)i);
                ImGui::SetNextItemWidth(120.0f);
                TypeCombo("##t", r.type, s);
                ImGui::SameLine();
                ImGui::SetNextItemWidth(80.0f);
                ImGui::DragFloat("##m", &r.multiplier, 0.05f, -2.0f, 5.0f, "x%.2f");
                ImGui::SameLine();
                ImGui::TextDisabled("%s", T(MultiplierWord(r.multiplier)));
                ImGui::SameLine();
                if (ImGui::SmallButton(ICON_XMARK)) remove = (int)i;
                ImGui::PopID();
            }
            if (remove >= 0) { rc->list.erase(rc->list.begin() + remove); Snapshot(); }
            if (ImGui::SmallButton((std::string(ICON_PLUS "  ") + T("Add a damage type")).c_str())) { rc->list.push_back({"Fire", 2.0f}); Snapshot(); }
            ImGui::SameLine();
            if (ImGui::SmallButton((std::string(ICON_LAYER_GROUP "  ") + T("From a preset...")).c_str())) ImGui::OpenPopup("##rpreset");
            if (ImGui::BeginPopup("##rpreset")) {
                struct P { const char* name; std::vector<Resistance> list; };
                static const P presets[] = {
                    {"Fire creature", {{"Ice", 2.0f}, {"Fire", -1.0f}}}, {"Ice creature", {{"Fire", 2.0f}, {"Ice", 0.0f}}},
                    {"Undead", {{"Holy", 2.5f}, {"Poison", 0.0f}, {"Dark", 0.5f}}}, {"Golem", {{"Physical", 0.5f}, {"Thunder", 2.0f}}},
                    {"Machine", {{"Thunder", 2.0f}, {"Poison", 0.0f}}}};
                for (auto& p : presets) if (ImGui::MenuItem(T(p.name))) { rc->list = p.list; Snapshot(); }
                ImGui::EndPopup();
            }
            ImGui::SetNextItemWidth(120.0f);
            ImGui::DragFloat(T("Armour"), &rc->armor, 0.2f, 0.0f, 1000.0f, "%.0f");
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Taken off every hit"));
            if (ImGui::SmallButton((std::string(ICON_TRASH "  ") + T("Remove resistances")).c_str())) { e.Remove<ResistancesComponent>(); Snapshot(); }
        }
    }
    // ---------------------------------------------------------------- abilities
    if (auto* ac = e.TryGet<AbilitiesComponent>()) {
        bool open = ImGui::CollapsingHeader((std::string(ICON_BOLT "  ") + T("Abilities") + "###abil").c_str(), ImGuiTreeNodeFlags_DefaultOpen);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("What it can do in a fight: swords, guns, arrows, spells, heals, dashes. The player uses them with their keys; chasers and turrets on their own; turn-based battles list them as skills."));
        if (open) {
            ImGui::Checkbox(T("The player uses them with their keys"), &ac->playerKeys);
            if (AbilityList(ac->list)) { ac->cooldown.clear(); ac->ammo.clear(); }
            if (ImGui::SmallButton((std::string(ICON_TRASH "  ") + T("Remove abilities")).c_str())) { e.Remove<AbilitiesComponent>(); Snapshot(); }
        }
    }
    // ---------------------------------------------------------------- equipment (3.8)
    if (auto* eq = e.TryGet<EquipmentComponent>()) {
        bool open = ImGui::CollapsingHeader((std::string(ICON_USER_NINJA "  ") + T("Equipment") + "###equip").c_str(), ImGuiTreeNodeFlags_DefaultOpen);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("What it wears: bonuses, damage, armour and abilities of each item (Game data > Items > Worn). The player changes theirs in the bag."));
        if (open) {
            ImGui::PushItemWidth(-110.0f);
            for (const char* slot : EquipSlotNames()) {
                std::string& worn = eq->slots[slot];
                if (ImGui::BeginCombo(T(slot), worn.empty() ? "-" : worn.c_str())) {
                    if (ImGui::Selectable("-", worn.empty())) worn.clear();
                    for (auto& d : s.itemDefs) if (d.slot == slot && ImGui::Selectable(d.name.c_str(), d.name == worn)) worn = d.name;
                    ImGui::EndCombo();
                }
            }
            for (auto it = eq->slots.begin(); it != eq->slots.end();) it = it->second.empty() ? eq->slots.erase(it) : std::next(it);
            ImGui::PopItemWidth();
            if (ImGui::SmallButton((std::string(ICON_TRASH "  ") + T("Remove equipment")).c_str())) { e.Remove<EquipmentComponent>(); Snapshot(); }
        }
    }
    if (auto* st = e.TryGet<StatusComponent>(); st && !st->list.empty() && s.Running()) {
        ImGui::SeparatorText(T("Status effects"));
        for (auto& a : st->list) ImGui::BulletText("%s  %.1f s", T(a.name.c_str()), a.timeLeft);
    }
    // ---------------------------------------------------------------- progression
    if (auto* pc = e.TryGet<ProgressionComponent>()) {
        bool open = ImGui::CollapsingHeader((std::string(ICON_RANKING_STAR "  ") + T("Experience and levels") + "###prog").c_str(), ImGuiTreeNodeFlags_DefaultOpen);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Levels go up with experience; each level raises stats and can unlock abilities."));
        if (open) {
            ImGui::PushItemWidth(-170.0f);
            ImGui::DragInt(T("Level"), &pc->level, 0.1f, 1, std::max(1, pc->maxLevel));
            ImGui::DragInt(T("Max level"), &pc->maxLevel, 0.2f, 1, 999);
            ImGui::DragInt(T("Experience now"), &pc->xp, 1.0f, 0, 1000000);
            ImGui::DragInt(T("Experience for level 2"), &pc->xpFirst, 1.0f, 1, 1000000);
            ImGui::DragFloat(T("Each level needs"), &pc->xpGrowth, 0.01f, 1.0f, 5.0f, "x%.2f");
            ImGui::PopItemWidth();
            Note(T("Every level, the max of these stats goes up:"));
            Changes("##per", pc->perLevel, "Add a stat");
            ImGui::PushItemWidth(-170.0f);
            ImGui::DragInt(T("Experience it gives"), &pc->xpGives, 0.5f, 0, 1000000);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("To whoever defeats it"));
            ImGui::DragInt(T("Money it gives"), &pc->moneyGives, 0.5f, 0, 1000000);
            ImGui::PopItemWidth();
            if (ImGui::SmallButton((std::string(ICON_TRASH "  ") + T("Remove levels")).c_str())) { e.Remove<ProgressionComponent>(); Snapshot(); }
        }
    }
}

// ============================================================ Game data: Combat tab ===
void Editor::GameDataCombat() {
    Scene& s = *m_scene;
    auto& c = s.combat;
    ImGui::SeparatorText(T("Teams"));
    Note(T("Who fights whom. Friends never hurt each other; peaceful teams attack nobody and nobody attacks them. Objects without a Team use their tag (Player / Enemy)."));
    int remove = -1;
    for (size_t i = 0; i < c.teams.size(); ++i) {
        auto& t = c.teams[i];
        ImGui::PushID((int)i);
        ImGui::ColorEdit3("##c", glm::value_ptr(t.color), ImGuiColorEditFlags_NoInputs);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(110.0f);
        TextField("##n", t.name);
        ImGui::SameLine();
        ImGui::Checkbox(T("peaceful"), &t.peaceful);
        ImGui::SameLine();
        std::string fr = t.friends.empty() ? std::string(T("no friends")) : "";
        for (auto& f : t.friends) fr += (fr.empty() ? "" : ", ") + f;
        ImGui::SetNextItemWidth(std::max(80.0f, ImGui::GetContentRegionAvail().x - 30.0f));
        if (ImGui::BeginCombo("##fr", fr.c_str())) {
            for (auto& o : c.teams) {
                if (o.name == t.name) continue;
                bool on = std::find(t.friends.begin(), t.friends.end(), o.name) != t.friends.end();
                if (ImGui::Checkbox(o.name.c_str(), &on)) {
                    if (on) t.friends.push_back(o.name);
                    else t.friends.erase(std::remove(t.friends.begin(), t.friends.end(), o.name), t.friends.end());
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        if (ImGui::SmallButton(ICON_XMARK)) remove = (int)i;
        ImGui::PopID();
    }
    if (remove >= 0) c.teams.erase(c.teams.begin() + remove);
    if (ImGui::SmallButton((std::string(ICON_PLUS "  ") + T("Add team")).c_str())) {
        TeamDef t;
        t.name = "Team " + std::to_string(c.teams.size() + 1);
        t.color = {0.9f, 0.8f, 0.3f};
        c.teams.push_back(t);
    }
    if (c.teams.empty()) {
        ImGui::SameLine();
        if (ImGui::SmallButton(T("Player, Enemy and Neutral"))) {
            TeamDef p; p.name = "Player"; p.color = {0.35f, 0.65f, 1.0f};
            TeamDef en; en.name = "Enemy"; en.color = {1.0f, 0.35f, 0.3f};
            TeamDef n; n.name = "Neutral"; n.color = {0.7f, 0.7f, 0.7f}; n.peaceful = true;
            c.teams = {p, en, n};
        }
    }
    ImGui::SeparatorText(T("Damage types"));
    int removeT = -1;
    for (size_t i = 0; i < c.damageTypes.size(); ++i) {
        ImGui::PushID(1000 + (int)i);
        ImGui::SetNextItemWidth(150.0f);
        TextField("##t", c.damageTypes[i]);
        ImGui::SameLine();
        if (ImGui::SmallButton(ICON_XMARK)) removeT = (int)i;
        ImGui::PopID();
    }
    if (removeT >= 0) c.damageTypes.erase(c.damageTypes.begin() + removeT);
    if (ImGui::SmallButton((std::string(ICON_PLUS "  ") + T("Add damage type")).c_str())) c.damageTypes.push_back("Wind");
    ImGui::SeparatorText(T("Fighting"));
    ImGui::PushItemWidth(-170.0f);
    ImGui::Checkbox(T("Lock onto foes"), &c.lockOn);
    if (c.lockOn) {
        KeyCombo(T("Lock key"), c.lockKey);
        ImGui::SliderFloat(T("Lock range"), &c.lockRange, 3.0f, 100.0f, "%.0f m");
    }
    ImGui::Checkbox(T("Damage numbers"), &c.numbers);
    ImGui::Checkbox(T("Friendly fire"), &c.friendlyFire);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Abilities also hurt other teams that are friends"));
    ImGui::PopItemWidth();
}

}   // namespace editor
