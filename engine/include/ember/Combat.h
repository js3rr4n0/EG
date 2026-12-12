#pragma once
// Combat building blocks (3.4). Like the 3.3 systems, none of them is tied to one kind of game:
//   Teams        - who fights whom. Objects without a Team use their tag (Player / Enemy).
//   Resistances  - weaknesses and resistances per damage type (Fire x2, Ice x0.5, Poison x0 immune, Holy x-1 heals).
//   Abilities    - anything a character can do in a fight: sword swings, guns, arrows, fireballs, blasts around itself,
//                  heals, dashes. Each has a key, a cost, a cooldown, a damage type, and unlocks at a level.
//                  The player uses them with their keys, computer characters and turrets with UseAbility, and
//                  turn-based battles list them as skills.
//   Progression  - experience and levels; each level raises stats, defeated foes give experience and money.
//   Lock-on      - the player locks onto a foe (Tab by default): the camera keeps it in view and abilities aim at it.
#include "ember/Systems.h"

#include <entt/entt.hpp>
#include <string>
#include <vector>

namespace ember {

// ------------------------------------------------------------------ teams ---
struct TeamDef {
    std::string name = "Player";
    glm::vec3 color{0.35f, 0.65f, 1.0f};
    std::vector<std::string> friends;  // teams it never attacks (and that never attack it)
    bool peaceful = false;             // attacks nobody and nobody attacks it (villagers, animals, shopkeepers)
};
struct TeamComponent {
    std::string team = "Player";
};

// ---------------------------------------------------------- damage types ---
struct Resistance {
    std::string type = "Fire";
    float multiplier = 2.0f;           // 2 weak, 0.5 resists, 0 immune, negative absorbs (heals)
};
struct ResistancesComponent {
    std::vector<Resistance> list;
    float armor = 0.0f;                // taken off every hit (before the multiplier)
};

// --------------------------------------------------------------- abilities ---
enum class AbilityKind {
    Melee = 0,      // hits what is in front, within range and a wide arc
    Shot,           // instant hit along the aim (rifles, lasers, lightning)
    Projectile,     // something that flies (arrows, rockets, fireballs, grenades with gravity)
    Area,           // everything around the user (stomp, nova, healing circle with negative damage)
    Self,           // only changes the user's stats (heal, drink, focus)
    Dash,           // a quick move along the aim; hurts what it passes through when it has damage
    Count
};
const char* AbilityKindName(AbilityKind k);

struct AbilityDef {
    std::string name = "Attack";
    int kind = 0;                      // AbilityKind
    std::string key = "Mouse Left";    // "", "Mouse Left", "Mouse Right", "Mouse Middle" or a key: Q, R, F, 1, Shift...
    bool hold = false;                 // repeats while the key is held (automatic guns)
    float damage = 20.0f;              // negative heals whoever it hits
    std::string damageType = "Physical";
    float range = 2.2f;                // reach, shot range or dash distance
    float radius = 0.0f;               // area size; explosion size for shots and projectiles (0 none)
    float cooldown = 0.5f;             // seconds before it can be used again
    std::string costStat;              // stat it spends (Mana, Stamina...), empty = free
    float cost = 0.0f;
    int ammo = 0;                      // uses before it runs out (0 = never); refilled by the Refill ability action
    std::string needsItem;             // the user must carry it (arrows, bombs)...
    bool usesItem = false;             // ...and each use takes one
    int minLevel = 1;                  // unlocked at this level (Progression)
    std::string needsFlag;             // or when this story flag is set
    float speed = 30.0f;               // projectiles
    float gravity = 0.0f;
    float size = 0.2f;
    glm::vec3 color{1.0f, 0.75f, 0.3f};
    float knockback = 4.0f;
    std::vector<StatChange> selfStats;     // to the user (heals, buffs, stamina)
    std::vector<StatChange> targetStats;   // to everything it hits (drains, poison)
    std::string anim = "Attack";
    std::string effect;                // on the user when used (Fire, Sparks...)
    std::string hitEffect = "Sparks";  // where it hits
    std::string sound;
    // turn-based battles
    float power = 1.0f;                // multiplies attack (melee) or magic (everything else)
    bool realTime = true, turnBased = true;
};
struct AbilitiesComponent {
    std::vector<AbilityDef> list;
    bool playerKeys = true;            // the player uses them with their keys
    // runtime
    std::vector<float> cooldown;
    std::vector<int> ammo;
    float busy = 0.0f;                 // a short pause after using one (its animation)
};

// One flying shot made by a Projectile ability.
struct ProjectileComponent {
    float damage = 10.0f;
    std::string type = "Physical";
    entt::entity attacker = entt::null;
    std::string team;
    glm::vec3 velocity{0.0f};
    float gravity = 0.0f;
    float life = 3.0f;
    float explosion = 0.0f;
    float knockback = 4.0f;
    std::string hitEffect = "Sparks";
    std::vector<StatChange> targetStats;
};

// ------------------------------------------------------------- progression ---
struct ProgressionComponent {
    int level = 1;
    int maxLevel = 50;
    int xp = 0;                        // towards the next level
    int xpFirst = 100;                 // needed from level 1 to 2
    float xpGrowth = 1.35f;            // each level needs this many times more
    std::vector<StatChange> perLevel;  // the max of these stats goes up every level (Health +10, Mana +5)
    int xpGives = 0;                   // what whoever defeats it earns
    int moneyGives = 0;
};

// ------------------------------------------------------- whole-game settings ---
struct CombatSettings {
    std::vector<TeamDef> teams;            // empty = Player vs Enemy, everything else left alone
    std::vector<std::string> damageTypes{"Physical", "Fire", "Ice", "Thunder", "Poison", "Holy", "Dark"};
    bool lockOn = true;
    std::string lockKey = "Tab";
    float lockRange = 25.0f;
    bool numbers = false;                  // damage numbers pop up over what is hit
    bool friendlyFire = false;             // abilities also hurt friends
};

// Damage popups over the world (all real-time hits; battles have their own).
struct DamagePopup {
    glm::vec3 pos{0.0f};
    std::string text;
    glm::vec3 color{1.0f};
    float time = 0.0f;
};

}   // namespace ember
