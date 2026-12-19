#pragma once
// AI for any character (3.5): a "brain" made of states. In each state the character does one thing (wander, patrol,
// follow, fight, keep its distance, flee, look after its needs, use something...) and a list of "when this happens,
// go to that state" rules decides what it does next (it sees a foe, its health is low, it is late, it got hit...).
// The same brain runs guards, animals, companions, archers, villagers with a daily routine and sims with needs.
// Walking uses a path finder on a grid built from the colliders around, so characters go through doors and around
// furniture (the life sim of 3.2 moved here).
#include "ember/Systems.h"

#include <entt/entt.hpp>
#include <string>
#include <vector>

namespace ember {

class Scene;

// ------------------------------------------------------------------ paths ---
struct NavGrid {
    static constexpr int N = 192;      // cells per side
    float cell = 0.25f;                // metres per cell (0.25 indoors, larger for long walks)
    glm::vec3 origin{0.0f};
    std::vector<uint8_t> blocked;

    void Build(Scene& w, const glm::vec3& centre, float feetY, entt::entity self, float radius);
    bool Cell(const glm::vec3& p, int& x, int& z) const;
    bool Free(int x, int z) const { return x >= 0 && z >= 0 && x < N && z < N && !blocked[z * N + x]; }
    glm::vec3 Centre(int x, int z, float y) const;
    bool NearestFree(int& x, int& z, int maxRing = 12) const;
    bool LineFree(int ax, int az, int bx, int bz) const;
    bool FindPath(const glm::vec3& from, const glm::vec3& to, std::vector<glm::vec3>& out) const;
};

// A map of where characters can walk in the whole level (4.0), several floors high: baked once (World >
// Navigation, or when the game starts), then long walks and walks between floors use it instead of the
// small grid around the walker.
struct LevelNav {
    static constexpr int kFloors = 4;
    float cell = 0.5f, step = 0.45f;   // metres per cell; the most a walker climbs from one cell to the next
    glm::vec3 origin{0.0f};
    int nx = 0, nz = 0;
    std::vector<float> floors;         // nx * nz * kFloors heights; NaN = no floor
    int walkable = 0, layers = 0;      // what the bake found
    float bakeMs = 0.0f;

    bool Ready() const { return nx > 0 && nz > 0; }
    float Y(int x, int z, int f) const { return floors[((size_t)z * nx + x) * kFloors + f]; }
    bool Has(int x, int z, int f) const { return x >= 0 && z >= 0 && x < nx && z < nz && Y(x, z, f) == Y(x, z, f); }
    int FloorNear(int x, int z, float y, float tolerance) const;   // -1 none
    bool Cell(const glm::vec3& p, int& x, int& z) const;
    bool Nearest(const glm::vec3& p, int& x, int& z, int& f) const;   // the closest walkable spot
    void Bake(Scene& w, float cellSize, float radius = 0.3f);
    bool FindPath(const glm::vec3& from, const glm::vec3& to, std::vector<glm::vec3>& out) const;
};

// ------------------------------------------------------------------ brains ---
enum class BrainAction {
    Idle = 0,   // stands still
    Wander,     // walks to random spots around its home (radius)
    Patrol,     // walks from one object to the next whose names start with the target ("Waypoint")
    GoTo,       // walks to an object (target name, empty = its home) and stays there
    Follow,     // stays close to the target (empty = the player)
    Chase,      // runs to the nearest foe it sees
    Fight,      // chases the nearest foe and uses its abilities (or hits up close)
    KeepAway,   // keeps the radius between itself and the nearest foe and shoots
    Flee,       // runs away from the nearest foe (or the player)
    Needs,      // free will: walks to whatever Interaction best fills its lowest stats (life sims)
    Interact,   // walks to the target object and does its action named in "arg"
    Count
};
enum class BrainCondition {
    Always = 0,
    SeesFoe,        // a foe of its team within sight
    NoFoe,          // no foe in sight for "value" seconds
    HealthBelow,    // health below "value" percent
    HealthAbove,
    StatBelow,      // its stat "arg" below "value"
    StatAbove,
    InStateFor,     // "value" seconds in this state
    HourAfter,      // the clock is past "value"
    HourBefore,
    FlagSet,        // story flag "arg" is set
    PlayerNear,     // the player within "value" metres
    PlayerFar,      // the player further than "value" metres
    FarFromHome,    // further than "value" metres from where it started
    Arrived,        // it got where this state was taking it (or finished its action)
    GetsHit,        // it was just hurt
    Chance,         // "value" percent chance every second
    HourBetween,    // the clock is between "value" and "arg" (wraps past midnight: 22 to 6)
    HasStatus,      // 3.8: it has status effect "arg" (poisoned, burning... "" = any)
    Count
};
const char* BrainActionName(BrainAction a);
const char* BrainConditionName(BrainCondition c);

struct BrainRule {
    int when = 0;                      // BrainCondition
    std::string arg;
    float value = 0.0f;
    int to = 0;                        // the state it goes to
};
struct BrainState {
    std::string name = "Idle";
    int action = 0;                    // BrainAction
    std::string target;                // object name (GoTo, Follow, Interact) or the start of names (Patrol)
    std::string arg;                   // Interact: the action's name
    float speed = 2.0f;                // m/s
    float radius = 6.0f;               // wander area, distance to keep, how close to follow
    float damage = 10.0f;              // Fight without abilities: a hit up close
    std::string anim;                  // animation while in it ("" = walk / run / idle by itself)
    std::vector<BrainRule> next;       // checked in order, the first that holds wins
    std::vector<RuleStep> onEnter;     // actions when it enters ("Whatever touched it" = the foe)
};
struct BrainComponent {
    std::vector<BrainState> states;
    float sight = 15.0f;               // how far it notices foes
    bool paths = true;                 // finds its way around walls and furniture
    bool showState = false;            // shows the state's name over its head (testing)
    // runtime
    int current = -1;
    float time = 0.0f, wait = 0.0f, repath = 0.0f, noFoe = 0.0f, think = 0.0f, stuck = 0.0f, attack = 0.0f;
    glm::vec3 home{0.0f}, goal{0.0f}, pathGoal{1e9f}, lastPos{0.0f};
    bool homeSet = false, arrived = false, hit = false, acting = false, moving = false;
    float lastHp = -1.0f, facing = 0.0f;
    std::vector<glm::vec3> path;
    size_t pathIdx = 0;
    int patrolIdx = 0;
    entt::entity foe = entt::null, job = entt::null;
    int jobAction = -1;
    uint32_t rng = 1;
};

}   // namespace ember
