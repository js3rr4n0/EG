#pragma once
// Building blocks that combine into any kind of game (3.3):
//   Stats         - any number of values on any object (health, hunger, energy, mana, stamina...), rising or falling with time.
//   Items         - what an item is (price, stack size, what using it does), defined once for the whole game.
//   Inventory     - items and money on any object (the player's are game.items and the score).
//   Shop          - sells and buys items for money.
//   Interactable  - things anyone (the player or computer characters) can do with an object: conditions, cost,
//                   time it takes, stats it changes, actions when done. Fridges, beds, chests, levers, people to chat with.
//   Calendar      - days, seasons, sleeping until morning, passing out late at night.
#include "ember/Components.h"
#include "ember/Story.h"

#include <string>
#include <vector>

namespace ember {

// ------------------------------------------------------------------ stats ---
struct StatValue {
    std::string name = "Energy";
    float value = 100.0f;
    float min = 0.0f, max = 100.0f;    // max includes equipment bonuses while worn (bonus), saved without them
    float perSecond = 0.0f;            // change every second (- hunger, + regeneration)
    glm::vec3 color{0.45f, 0.7f, 1.0f};
    bool hud = true;                   // the player's stats show as bars
    // runtime
    bool wasEmpty = false, wasFull = false;
    float bonus = 0.0f;                // from equipment (3.8)
};
struct StatsComponent {
    std::vector<StatValue> stats;
    bool showMood = false;             // HUD: a mood line from the average of the stats (life sims)
};
struct StatChange {                    // a change to one stat (over the time an action takes, or at once)
    std::string stat;
    float amount = 0.0f;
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
    // 3.8
    std::string status;                // a status effect it gives what it hits (Poison, Burning, Slow, Stun...)
    float statusChance = 1.0f;         // 0..1
    std::string fromItem;              // runtime: given by this worn item (not saved; the item gives it again)
    // 4.0
    float hitDelay = 0.0f;             // seconds into the animation when it lands (the fist reaches, the bow lets go)
    std::string hitSound;              // heard where it hits ("a;b" = one of them)
};
// ------------------------------------------------------------------ items ---
struct ItemDef {
    std::string name;                  // also the id: "Potion", "Turnip seeds"
    std::string description;
    std::string category = "Misc";    // Seeds, Crops, Food, Keys, Potions...
    std::string icon;                  // optional picture (textures/...)
    glm::vec3 color{0.8f};
    int price = 10;                    // what shops ask; they pay sellPercent of it
    bool usable = false;               // can be used from the inventory (I)
    bool consumed = true;              // using it takes one away
    std::vector<StatChange> stats;     // what using it does to the user's stats
    std::vector<RuleStep> onUse;       // and any other actions (Give a status effect: poison, haste...)
    // equipment (3.8): worn in a slot (EquipSlotNames), gives these while worn
    std::string slot;                  // "" = not something to wear
    std::vector<StatChange> bonuses;   // more of a stat while worn: raises its most (Health 20, Mana 30, Stamina 15)
    float damage = 0.0f;               // added to every hit of the wearer's abilities
    float armor = 0.0f;                // taken off every hit the wearer gets
    float speed = 0.0f;                // 0.1 = moves 10% faster
    std::vector<AbilityDef> abilities; // abilities while worn (a sword's slash, a staff's fireball, a bow)
    std::string status;                // a status effect the wearer can't get (fire ring: Burning), "" none
    // 4.0: what it looks like on the wearer
    std::string part;                  // a part of the wearer's own model shown while worn ("1H_Sword", "Knight_Helmet")
    std::string model;                 // or a model held on a bone while worn (models/shovel.glb)
    std::string bone = "handslot.r";
    glm::vec3 modelOffset{0.0f}, modelRotation{0.0f};
    float modelScale = 1.0f;
};
struct ItemStack {
    std::string item;
    int count = 1;
};
struct InventoryComponent {            // chests, shopkeepers, other characters (the player uses game.items)
    std::vector<ItemStack> items;
    int money = 0;
};
struct ShopComponent {
    std::string name = "Shop";
    std::vector<std::string> sells;    // item names (prices from the item list)
    bool buysEverything = true;        // buys any item with a price; else only `buys`
    std::vector<std::string> buys;
    int sellPercent = 100;             // what the shop pays, % of the price
    bool limitedStock = false;         // sells only what its Inventory holds
};

// ----------------------------------------------------------- interactions ---
struct InteractionDef {
    std::string name = "Use";
    std::vector<StoryCondition> when;  // all must hold (items, flags, quests, stats, time of day)
    int cost = 0;                      // money (score) it takes
    std::string needsItem;             // the user must carry it...
    bool takesItem = false;            // ...and it is used up
    float duration = 0.0f;             // seconds; 0 = at once
    std::vector<StatChange> stats;     // to the user, spread over the duration
    std::vector<StatChange> objectStats;   // to the object (another character being talked to, a plant being watered)
    std::vector<RuleStep> effects;     // when it is done ("@other" = the user)
    std::string anim = "Idle";         // user's animation while doing it
    int pose = 0;                      // 0 stand facing it, 1 lie on it (beds, sofas)
    std::string particles;             // effect while doing it (Smoke, Splash...)
    std::string sound;                 // 4.0: heard while doing it, again and again (digging, sawing); ';' = one of several
    bool playerOnly = false, aiOnly = false;
};
struct InteractableComponent {
    std::string name;                  // shown in prompts and menus (empty = the object's name)
    std::vector<InteractionDef> actions;
    float range = 2.5f;                // how close the player must be to press E
    float spot = 0.45f;                // characters walking to it stand this far in front (-Z side)
    bool oneAtATime = true;
    bool holdsUser = false;            // characters: stop and face whoever interacts with them
};

// ---------------------------------------------------------------- calendar ---
struct CalendarSettings {
    bool enabled = false;              // days and seasons on screen, NewDay rules
    int daysPerSeason = 28;
    std::vector<std::string> seasons{"Spring", "Summer", "Fall", "Winter"};
    float wakeUpHour = 6.0f;           // sleeping ends here
    float passOutHour = -1.0f;         // the player faints at this hour (e.g. 2) and wakes up next morning; -1 never
    int passOutCost = 0;               // money lost when fainting
};

}   // namespace ember
