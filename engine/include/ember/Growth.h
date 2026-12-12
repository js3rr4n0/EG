#pragma once
// Things that change over time and on command (3.5):
//   Growth  - objects that go through stages (seedling, young, ripe...): crops, fruit trees, eggs that hatch, a house
//             being built. Kinds of growth are game data (Game data > Growth): their stages (model, colour, size), how
//             long each stage takes (days of the calendar or seconds), seasons, water, what harvesting gives and
//             whether it grows back. Farm fields plant them from seeds; rules and Interactions can harvest and water.
//   Forms   - transformations: a character changes into another form (werewolf, a ball, a car, a super mode) with its
//             own model, colour, size, abilities, speed and stat changes, on a key or from a rule, for a while or
//             until it changes back.
#include "ember/Combat.h"

#include <string>
#include <vector>

namespace ember {

// ----------------------------------------------------------------- growth ---
struct GrowthStage {
    std::string mesh;                   // model or shape (empty = keep)
    glm::vec4 color{1.0f};
    bool tint = false;                  // use the colour
    float scale = 1.0f;                 // size compared with the object's own
};
struct GrowthDef {
    std::string name = "Plant";
    std::vector<GrowthStage> stages;    // the last one is ripe
    float perStage = 1.0f;              // days per stage (or seconds, when byTime)
    bool byTime = false;
    bool needsWater = false;            // grows only on days it was watered (rain waters everything)
    std::vector<std::string> seasons;   // grows only in these (empty = always)
    std::string seed;                   // the item that plants it (farm fields)
    std::string harvest;                // the item it gives when ripe
    int harvestCount = 1;
    int regrowTo = -1;                  // after a harvest it goes back to this stage (-1 = it is gone)
};
struct GrowthComponent {
    std::string kind;                   // a GrowthDef by name
    int stage = 0;
    float progress = 0.0f;              // days (or seconds) into this stage
    bool watered = false;
    // runtime
    glm::vec3 baseScale{0.0f};
    int shown = -1;
};

// ------------------------------------------------------------------ forms ---
struct FormDef {
    std::string name = "Form";
    std::string key = "T";              // the player changes with it ("" = only rules)
    std::string mesh;                   // model or shape while in it (empty = keep)
    glm::vec4 color{1.0f};
    bool tint = false;
    float scale = 1.0f;                 // size compared with the normal one
    float speed = 1.0f;                 // movement speed (controllers that support it: hero, first person, top-down)
    bool replaceAbilities = false;      // while in it, these abilities instead of the normal ones
    std::vector<AbilityDef> abilities;
    std::vector<StatChange> stats;      // once, when it changes into it
    float duration = 0.0f;              // seconds, 0 = until it changes back
    float cooldown = 1.0f;              // before it can change again
    std::string costStat;               // spent to change (Mana, Energy...)
    float cost = 0.0f;
    std::string effect = "Sparks";      // where it changes
    std::string sound;
};
struct FormsComponent {
    std::vector<FormDef> forms;
    bool playerKeys = true;
    // runtime
    int current = -1;                   // -1 = its normal self
    float timeLeft = 0.0f, cooldown = 0.0f;
    bool saved = false;
    std::string baseMesh;
    glm::vec4 baseColor{1.0f};
    glm::vec3 baseScale{1.0f};
    std::vector<AbilityDef> baseAbilities;
};

}   // namespace ember
