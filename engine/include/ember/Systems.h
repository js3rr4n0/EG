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
    float min = 0.0f, max = 100.0f;
    float perSecond = 0.0f;            // change every second (- hunger, + regeneration)
    glm::vec3 color{0.45f, 0.7f, 1.0f};
    bool hud = true;                   // the player's stats show as bars
    // runtime
    bool wasEmpty = false, wasFull = false;
};
struct StatsComponent {
    std::vector<StatValue> stats;
    bool showMood = false;             // HUD: a mood line from the average of the stats (life sims)
};
struct StatChange {                    // a change to one stat (over the time an action takes, or at once)
    std::string stat;
    float amount = 0.0f;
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
    std::vector<RuleStep> onUse;       // and any other actions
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
