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

// abilities: AbilityKind and AbilityDef are in Systems.h (items can give them, 3.8)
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
    std::string hitSound;
    std::vector<StatChange> targetStats;
    std::string status;                // 3.8: given to what it hits
    float statusChance = 1.0f;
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
