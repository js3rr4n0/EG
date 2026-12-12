#pragma once
// RPG systems (3.8), defined once for the whole game and usable by anything:
//   Equipment     - items worn in slots (weapon, head, body...) give stat bonuses, damage, armor, speed and abilities.
//   Status effects - poison, burning, regeneration, slow, haste, stun, weakness... with a duration; given by abilities,
//                   items, rules and brains.
//   Crafting      - recipes turn items into other items, anywhere or at a station (workbench, alchemy table, forge).
#include "ember/Combat.h"

#include <map>
#include <string>
#include <vector>

namespace ember {

// ------------------------------------------------------------------ equipment ---
// Slots an item can be worn in (ItemDef::slot).
const std::vector<const char*>& EquipSlotNames();   // Weapon, Shield, Head, Body, Hands, Feet, Neck, Ring
struct EquipmentComponent {
    std::map<std::string, std::string> slots;        // slot -> item worn there
    // runtime: what is applied right now (stat bonuses and abilities are taken off and put on again when it changes)
    std::vector<std::string> applied;
};

// ------------------------------------------------------------- status effects ---
struct StatusDef {
    std::string name = "Poison";
    glm::vec3 color{0.45f, 0.95f, 0.35f};
    float duration = 6.0f;                // seconds (getting it again starts the time over)
    float damagePerSecond = 0.0f;         // hurts with damageType (resistances apply); negative heals
    std::string damageType = "Poison";
    std::vector<StatChange> perSecond;    // other stats each second (Mana -5, Stamina +10...)
    float speed = 1.0f;                   // movement x (0.5 slow, 1.5 haste)
    float damageDealt = 1.0f;             // the hits it gives x (1.5 strength, 0.6 weakness)
    float damageTaken = 1.0f;             // the hits it gets x (0.5 shield, 1.5 vulnerable)
    bool stun = false;                    // can't move or use abilities
    std::string effect;                   // particles while it lasts (Fire, Sparks, Smoke...)
};
struct StatusComponent {
    struct Active {
        std::string name;
        float timeLeft = 0.0f;
        float tick = 0.0f;                // runtime: next damage tick
        entt::entity source = entt::null;
        entt::entity particles = entt::null;
    };
    std::vector<Active> list;
};
// Ready-made effects to start from (Game data > Status effects > Add).
const std::vector<StatusDef>& StatusPresets();

// ------------------------------------------------------------------ crafting ---
struct RecipeDef {
    std::string result = "Healing potion";
    int count = 1;
    std::vector<ItemStack> needs;         // used up
    std::string station;                  // "" anywhere (the bag), else only at that station ("Workbench", "Alchemy table")
    std::string needsFlag;                // known only when this story flag is set ("" always)
};

}   // namespace ember
