#pragma once
// All built-in components. Components are plain data; systems live in Scene.
#include <cmath>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtx/quaternion.hpp>

namespace ember {

class Script;

struct IDComponent { uint64_t id = 0; };

struct TagComponent {
    std::string name = "Entity";
    std::string tag;          // free-form group, e.g. "Player", "Coin"
    bool active = true;
};

struct TransformComponent {
    glm::vec3 position{0.0f};
    glm::vec3 rotation{0.0f};   // Euler angles in degrees
    glm::vec3 scale{1.0f};

    glm::mat4 Matrix() const {
        return glm::translate(glm::mat4(1.0f), position) *
               glm::toMat4(glm::quat(glm::radians(rotation))) *
               glm::scale(glm::mat4(1.0f), scale);
    }
    glm::vec3 Forward() const { return glm::quat(glm::radians(rotation)) * glm::vec3(0, 0, -1); }
    glm::vec3 Right() const { return glm::quat(glm::radians(rotation)) * glm::vec3(1, 0, 0); }
    glm::vec3 Up() const { return glm::quat(glm::radians(rotation)) * glm::vec3(0, 1, 0); }
};

struct MeshRendererComponent {
    std::string mesh = "Cube";         // built-in / procedural name, or a .gltf/.glb/.fbx/.obj path
    // 4.1, runtime (scripts): a picture on one part of the model (a monitor's glass), a part turned by hand (a dial's
    // needle, degrees around the model's axes), and the wear of this one object
    struct PartLook { std::string part; glm::vec3 color{1.0f}; float emit = 1.0f; float rough = -1.0f; };   // one part: tint, its own light x emit, roughness
    std::vector<PartLook> looks;      // (running)
    float emit = 1.0f;                // what the model itself gives off: 0 a lamp that is off, 8 a bright one
    struct PartSkin { std::string part, texture; float glow = 0.0f; };
    struct PartTurn { std::string part; glm::vec3 turn{0.0f}; };
    struct PartPose { std::string part; glm::quat turn{1, 0, 0, 0}; float weight = 1.0f; int node = -1; };   // 4.2: a bone turned by a script in its own space (each finger), mixed with the animation
    std::vector<PartSkin> partSkins;
    std::vector<PartTurn> partTurns;
    std::vector<PartPose> partPoses;
    std::shared_ptr<struct ObjectWear> wear;
    std::vector<std::string> hiddenParts;   // 4.0: parts of the model not drawn (spare weapons, a second hat...)
    std::string surface;                    // 4.0: what footsteps on it sound like (Grass, Dirt, Stone, Wood, Water...), "" = default
    glm::vec4 color{1.0f};
    std::string texture;               // albedo, relative to assets/
    std::string normalMap;
    std::string ormMap;                // R = AO, G = roughness, B = metallic
    glm::vec2 tiling{1.0f};
    glm::vec2 uvOffset{0.0f};          // sprite sheets: shifts the texture (frame of an animation)
    bool pixelArt = false;             // sharp pixels (no smoothing) for pixel-art textures
    float metallic = 0.0f;
    float roughness = 0.6f;
    float normalStrength = 1.0f;
    glm::vec3 emissive{0.0f};
    float alphaCutoff = 0.0f;
    bool doubleSided = false;
    bool unlit = false;
    bool castShadows = true;
    bool triplanar = false;            // world-space texturing, no stretching on scaled blocks
    float triplanarScale = 0.25f;
    float moss = 0.0f;
    float wind = 0.0f;
    float translucency = 0.0f;
    bool useModelMaterials = true;     // imported/procedural models keep their own materials (tinted by color)
    // style of this object (3.7): mix a cartoon hero into a realistic world, outline what can be picked up...
    int shading = 0;                   // 0 realistic, 1 toon (cel bands), 2 flat (no light; same as unlit)
    int toonBands = 3;                 // toon: how many steps of light
    float rim = 0.0f;                  // 0..1 glow along the edges seen against the camera (rim light)
    glm::vec3 rimColor{1.0f};
    float outline = 0.0f;              // outline width in pixels at 1080p (0 = none)
    glm::vec3 outlineColor{0.0f};
    float cutAbove = 1e9f;             // runtime, not saved: hides everything above this height (cut-away walls)
    int front = 0;                     // which way the model faces: 0 auto (glTF/FBX: +Z), 1 -Z, 2 +Z
    // True if the visible model has to be turned 180 degrees so it looks where the object goes (-Z).
    bool FacesBackward() const {
        if (front == 1) return false;
        if (front == 2) return true;
        auto has = [&](const char* ext) { return mesh.size() > 4 && mesh.find(ext) != std::string::npos; };
        return has(".glb") || has(".gltf") || has(".fbx") || has(".GLB") || has(".FBX");
    }
};

// Skeletal animation player for models with clips (glTF / FBX / Mixamo).
struct AnimatorComponent {
    std::string clip;                  // clip to play (name or part of it, e.g. "Walk")
    float speed = 1.0f;
    bool loop = true;
    bool playing = true;
    bool inPlace = true;               // strip root motion (Mixamo-style)
    float blendTime = 0.25f;
    bool keepPose = false;             // 4.1: pieces a clip does not move stay where the last clip left them (a box: cut the tape, then open it)
    // 4.0: what the engine's names mean for this model ("Walk" -> "mixamo.com|Walking_Fwd"); the systems ask for
    // Idle, Walk, Run, Jump, Attack... and get your clip
    std::vector<std::pair<std::string, std::string>> clipMap;
    // runtime
    std::string currentClip;
    float time = 0.0f;
    std::string prevClip;
    float prevTime = 0.0f, blend = 1.0f;
};

// Infinite procedural terrain with grass and scattered vegetation.
// Hand-sculpted changes on top of the procedural terrain (raise, lower, flatten, smooth brushes).
// Stored as 64 m tiles of height offsets; snapshots are immutable so the streaming thread can read
// them while the editor paints (each brush stroke makes a new snapshot sharing untouched tiles).
struct TerrainEdits {
    static constexpr int kRes = 65;          // samples per tile side (1 m apart)
    static constexpr float kTile = 64.0f;
    struct Tile { int tx = 0, tz = 0; std::vector<float> h; };
    std::unordered_map<int64_t, std::shared_ptr<const Tile>> tiles;
    static int64_t Key(int tx, int tz) { return ((int64_t)tx << 32) | (uint32_t)tz; }
    float Sample(float x, float z) const {
        float fx = x / kTile, fz = z / kTile;
        int tx = (int)std::floor(fx), tz = (int)std::floor(fz);
        auto it = tiles.find(Key(tx, tz));
        if (it == tiles.end()) return 0.0f;
        float lx = (fx - tx) * (kRes - 1), lz = (fz - tz) * (kRes - 1);
        int ix = std::min((int)lx, kRes - 2), iz = std::min((int)lz, kRes - 2);
        float ax = lx - ix, az = lz - iz;
        const auto& h = it->second->h;
        float a = h[iz * kRes + ix], b = h[iz * kRes + ix + 1], c = h[(iz + 1) * kRes + ix], d = h[(iz + 1) * kRes + ix + 1];
        return (a * (1 - ax) + b * ax) * (1 - az) + (c * (1 - ax) + d * ax) * az;
    }
};

// Footprint where no grass or plants grow (roads, plazas, buildings). Filled in automatically.
struct VegetationBlocker {
    glm::vec2 center{0.0f}, half{0.0f};
    float yaw = 0.0f;                  // radians
    bool operator==(const VegetationBlocker& o) const { return center == o.center && half == o.half && yaw == o.yaw; }
};

struct TerrainComponent {
    uint32_t seed = 1;
    float chunkSize = 48.0f;
    int resolution = 48;
    int viewChunks = 6;                // radius in chunks
    float heightScale = 22.0f;
    float frequency = 0.006f;
    int octaves = 6;
    glm::vec2 flatCenter{0.0f};
    float flatRadius = 0.0f;           // flattened area (for buildings)
    float flatHeight = 0.0f;
    glm::vec2 pondCenter{0.0f};
    float pondRadius = 0.0f;
    float pondDepth = 0.0f;
    float grassDensity = 1.0f;
    float treeDensity = 0.5f;
    int forest = 0;                    // 4.0: which trees grow: 0 leafy, 1 mixed, 2 pines and firs
    float rockDensity = 0.5f;
    float fernDensity = 0.6f;
    float bushDensity = 0.4f;
    glm::vec3 grassColorBase{0.10f, 0.20f, 0.05f};
    glm::vec3 grassColorTip{0.42f, 0.58f, 0.20f};
    float grassHeight = 0.55f;
    glm::vec3 tint{1.0f};
    // open worlds
    float islandRadius = 0.0f;         // > 0: the land sinks into the sea beyond this distance (island / coastline)
    glm::vec2 islandCenter{0.0f};
    float seaLevel = -1000.0f;         // beaches below +2 m, no plants under water (match your ocean's height)
    float snowHeight = 0.0f;           // > 0: snow-capped peaks above this height
    std::shared_ptr<const TerrainEdits> edits;   // sculpted changes (may be null)
    std::shared_ptr<const std::vector<VegetationBlocker>> blockers;   // runtime: built from the scene's objects
};

// CPU particle system (dust, smoke, fire, sparks, splashes, fireflies, leaves, rain...).
struct ParticleEmitterComponent {
    std::string preset = "Dust";
    std::string texture = "textures/fx/smoke.png";
    bool emitting = true;
    bool loop = true;
    float rate = 20.0f;               // particles per second
    int burst = 0;                    // particles emitted at once when it starts
    float lifetime = 2.0f, lifetimeVariance = 0.5f;
    float speed = 1.0f, speedVariance = 0.5f;
    glm::vec3 direction{0.0f, 1.0f, 0.0f};
    float spread = 30.0f;             // cone angle in degrees
    glm::vec3 spawnBox{0.0f};         // spawn volume (local half size)
    float gravity = 0.0f;             // multiplier of scene gravity
    float drag = 0.5f;
    float startSize = 0.3f, endSize = 1.0f;
    glm::vec4 startColor{1.0f}, endColor{1.0f, 1.0f, 1.0f, 0.0f};
    float spin = 30.0f;               // degrees / second (random sign)
    bool additive = false;            // glowing (fire, sparks, fireflies)
    bool lit = true;                  // affected by sun/ambient (smoke, dust)
    int maxParticles = 400;
    float duration = 0.0f;            // > 0: stop emitting after this many seconds
    bool destroyWhenDone = false;     // remove the entity when all particles died
    float wind = 0.0f;                // how much the scene wind pushes the particles
    float stretch = 0.0f;             // > 0: stretched along their motion (rain streaks, sparks)
};

// Fills an emitter with one of the built-in looks: Dust, Smoke, Fire, Sparks, Splash, Fireflies,
// Falling Leaves, Rain, Mist, Debris Dust.
void ApplyParticlePreset(ParticleEmitterComponent& e, const std::string& preset);
const std::vector<std::string>& ParticlePresets();

// Breaks into tumbling chunks with dust when Scene::Break() is called (or on hard impacts).
struct DestructibleComponent {
    int pieces = 3;                   // chunks per axis (scaled by the object's proportions)
    float force = 6.0f;
    float debrisLifetime = 12.0f;
    bool dust = true;
    bool breakOnImpact = true;
    float impactSpeed = 9.0f;         // m/s of the hitting body
    std::string sound = "sounds/crumble.wav";
};

// Destroys the entity after `remaining` seconds (debris, effects). Shrinks during the last second.
struct LifetimeComponent {
    float remaining = 5.0f;
    bool shrink = true;
    glm::vec3 startScale{0.0f};
};

struct CameraKey {
    float time = 0.0f;
    glm::vec3 position{0.0f};
    glm::vec3 rotation{0.0f};         // pitch, yaw, roll (degrees)
    float fov = 60.0f;
    float focusDistance = 0.0f;       // 0 = auto
    float aperture = 0.0f;            // depth of field strength
};

// Camera sequence for cutscenes / trailers. Record it from the editor's Cinematics panel.
struct CinematicComponent {
    std::vector<CameraKey> keys;
    float duration = 10.0f;
    bool playOnStart = false;
    bool loop = false;
    bool letterbox = true;
    bool skippable = true;
    std::string subtitle;             // shown at the bottom while playing
    // runtime
    bool playing = false;
    float time = 0.0f;
};

struct WaterComponent {             // unit plane on XZ, sized by Transform scale
    glm::vec3 shallowColor{0.24f, 0.36f, 0.26f};
    glm::vec3 deepColor{0.03f, 0.09f, 0.07f};
    float clarity = 1.6f;
    float waveStrength = 1.0f;
    bool ocean = false;                // infinite sea around the camera (ignores scale) with big waves
    float waveHeight = 0.6f;           // metres (ocean)
    float waveLength = 14.0f;          // metres (ocean)
};

// Keeps the object sitting on the terrain (placed automatically when the scene loads / plays).
struct GroundSnapComponent {
    float offset = 0.0f;               // metres above the ground
    bool align = false;                // tilt to the slope
};

// Fire that spreads: burning things set nearby flammable things on fire, hurt what has health,
// and burn out. Rain and water put it out. Explosions and torches start it.
struct FlammableComponent {
    bool burning = false;              // already on fire when the game starts
    float burnTime = 14.0f;            // seconds until burnt out
    float spreadRadius = 3.0f;         // metres the heat reaches
    float catchTime = 2.0f;            // seconds near a fire before catching
    float damage = 12.0f;              // per second to things with health in the flames
    bool destroyWhenBurnt = true;
    // runtime
    float heat = 0.0f, burned = 0.0f;
    bool burnt = false;
};

// Simulated fabric: flags, banners, curtains, capes, tents.
struct ClothComponent {
    float width = 2.0f, height = 3.0f;
    int columns = 14, rows = 20;
    int pin = 0;                       // 0 top edge, 1 top corners, 2 left edge (flag), 3 four corners (awning)
    float stiffness = 0.9f;            // 0..1
    float wind = 1.0f;                 // how much wind pushes it
    float gravity = 1.0f;
    glm::vec4 color{0.62f, 0.12f, 0.1f, 1.0f};
    std::string texture;
    bool collidePlayer = true;
};

// Physically simulated hair strands growing from a bone (head) of an animated character.
struct HairComponent {
    int style = 0;                     // 0 short, 1 long, 2 ponytail, 3 mohawk
    int strands = 140;
    float length = 0.22f;              // metres
    float width = 0.012f;              // strand ribbon width
    glm::vec3 color{0.16f, 0.1f, 0.06f};
    float stiffness = 0.55f;           // 0 floppy .. 1 stiff
    std::string bone = "Head";
    glm::vec3 offset{0.0f, 0.12f, 0.0f};   // head centre relative to the bone
    float radius = 0.11f;              // head size
};

struct DecalComponent {             // projected along the box's local -Y
    std::string texture;
    glm::vec4 color{1.0f};
    float roughness = 0.7f;
    float wetness = 0.0f;              // > 0 = puddle-like reflective film
};

struct SpriteRendererComponent {
    glm::vec4 color{1.0f};
    std::string texture;
    int order = 0;                     // higher draws on top
    bool flipX = false;
    bool pixelArt = true;              // nearest filtering
    glm::vec4 uvRect{0, 0, 1, 1};      // for sprite sheets
};

struct CameraComponent {
    bool primary = true;
    bool orthographic = false;
    float fov = 60.0f;                 // degrees, perspective
    float orthoSize = 10.0f;           // vertical size, orthographic
    float nearClip = 0.1f;
    float farClip = 500.0f;
    float aperture = 0.0f;             // depth of field strength (0 = off)
    float focusDistance = 0.0f;        // metres, 0 = auto-focus

    glm::mat4 Projection(float aspect) const {
        if (orthographic) {
            float h = orthoSize * 0.5f, w = h * aspect;
            return glm::ortho(-w, w, -h, h, -farClip, farClip);
        }
        return glm::perspective(glm::radians(fov), aspect, nearClip, farClip);
    }
};

struct PointLightComponent {
    glm::vec3 color{1.0f, 0.85f, 0.6f};
    float intensity = 1.5f;
    float range = 10.0f;
    bool nightOnly = false;            // street lamps, windows: switches on after sunset
    // 4.1: a cone instead of all around (flashlights, ceiling lamps). It points along the object's -Z (where a camera
    // or a character looks) or straight down. Cones can cast shadows when the sun doesn't (indoors): the 4 closest do.
    float cone = 0.0f;                 // degrees from edge to edge, 0 = all around
    bool down = false;                 // points down whatever the object's rotation (hanging lamps)
    bool shadows = false;
    // 4.2
    bool real = false;                 // strong close to the lamp and weak far from it, as real light
    float size = 0.06f;                // the lamp in metres: a tube gives softer shadows than a bulb
    float bounce = 0.0f;               // 0..1 light that comes back from what it hits (floor, wall)
    float air = 1.0f;                  // how much of its light is seen in the air (times Environment::volumetric), 0 = none
    glm::vec3 hit{0.0f}, hitFrom{1e9f}, hitWay{0.0f};   // (running) where its middle ray ends
    float hitAge = 1e9f;
};

enum class BodyType { Static = 0, Dynamic = 1, Kinematic = 2 };

struct RigidBodyComponent {
    BodyType type = BodyType::Dynamic;
    float mass = 1.0f;
    float gravityScale = 1.0f;
    float restitution = 0.0f;   // bounciness 0..1
    float friction = 0.5f;      // 0..1
    float linearDrag = 0.0f;
    bool lockZ = false;         // 2D games: keep the body on the XY plane
    float stepHeight = 0.0f;    // climb small ledges/stairs automatically (characters)
    float buoyancy = 1.0f;      // in water: > 1 floats, < 1 sinks, 0 ignores water
    bool freezeRotation = true; // false = tumbles (debris)
    bool ignoreDynamic = false; // only collides with static geometry (small fx chips)
    // runtime
    glm::vec3 angularVelocity{0.0f};   // degrees / second
    float submerged = 0.0f;            // 0..1 how deep in water
    float sleepTimer = 0.0f;
    bool sleeping = false;
    float speedBeforeStep = 0.0f;
    // runtime state
    glm::vec3 velocity{0.0f};
    bool grounded = false;
};

struct BoxColliderComponent {
    glm::vec3 halfExtents{0.5f};
    glm::vec3 offset{0.0f};
    bool isTrigger = false;
};

struct SphereColliderComponent {
    float radius = 0.5f;
    glm::vec3 offset{0.0f};
    bool isTrigger = false;
};

// Editable values of one behaviour (numbers incl. bools/vectors as key.x/.y/.z, and text).
struct BehaviourParams {
    std::map<std::string, float> num;
    std::map<std::string, std::string> text;
};
struct BehaviourSlot {
    std::string type;             // registered behaviour (see Script.h)
    BehaviourParams params;
    bool enabled = true;
    Script* instance = nullptr;   // runtime only
};

// Editable parametric model (building, stairs, road, car...). See Shapes.h. The model and its
// collision are rebuilt whenever a parameter changes.
struct ShapeComponent {
    std::string type = "Building";
    BehaviourParams params;
    bool collision = true;             // solid; ignored when the object has its own collider
    bool dirty = true;                 // runtime: parameters changed, rebuild
};

// "Behaviours" in the editor: what an object does (player controls, enemy AI, collectible...).
// Several behaviours can live on one object; each has its own parameters.
struct ScriptComponent {
    std::vector<BehaviourSlot> slots;
    BehaviourSlot* Find(const std::string& type) {
        for (auto& s : slots) if (s.type == type) return &s;
        return nullptr;
    }
    bool Has(const std::string& type) const {
        for (auto& s : slots) if (s.type == type) return true;
        return false;
    }
    BehaviourSlot& Add(const std::string& type) {
        if (auto* s = Find(type)) return *s;
        slots.push_back({});
        slots.back().type = type;
        return slots.back();
    }
};

// Hit points for players, enemies and breakable things. Scene::Damage() drives it.
struct HealthComponent {
    float hp = 100.0f;
    float maxHp = 100.0f;
    bool destroyOnDeath = true;     // non-players: removed (or broken if Destructible) at 0
    int scoreOnDeath = 0;
    std::string deathEffect = "Debris Dust";
    float invulnerableTime = 0.6f;  // seconds of protection after a hit
    int onDeath = 0;                // players: 0 respawn at the last checkpoint, 1 game over
    bool ragdoll = true;            // animated characters go limp and fall (removed a few seconds later)
    float damageScale = 1.0f;       // runtime: < 1 while blocking
    // runtime
    entt::entity lastAttacker = entt::null;   // who hurt it last (experience goes to them)
    float invulnerable = 0.0f;
    float hitFlash = 0.0f;
    bool dead = false;
    float equipBonus = 0.0f;        // runtime: maxHp raised by worn items (saved without it)
};

// --------------------------------------------------------------- rules ------
// Visual logic: "When <trigger> -> do <actions>". Targets are text:
//   ""  this object | "@player" | "name:Door" | "tag:Enemy"
enum class RuleTrigger {
    GameStart = 0, PlayerTouches, PlayerInteracts, KeyPressed, EveryNSeconds, AfterNSeconds, Dies, Destroyed,
    ScoreReaches, AllCollected, AnythingTouches, PlayerLeaves,
    StatEmpty, StatBelow, NewDay, TimeReaches, ActionDone, ItemUsed,   // 3.3: stats, calendar, interactions, items
    LevelUp, GetsHit,                                                   // 3.4: progression, combat
    Grows, ChangesForm, Count                                           // 3.5: growth stage reached, form changed
};
enum class RuleAction {
    ShowMessage = 0, SetObjective, PlaySound, SpawnEffect, Destroy, Break, Enable, Disable, Move, Rotate, TeleportPlayer,
    AddScore, DamagePlayer, HealPlayer, GiveItem, Win, Lose, PlayCinematic, LoadScene, Push, SpawnCopy, Checkpoint,
    ShakeCamera, Ignite, Extinguish, SetWeather, SetTime, TakeItem, StartQuest, QuestStep, CompleteQuest, StartConversation, SetFlag,
    ChangeStat, SetStat, SleepUntil, SkipTime, OpenShop, OpenInventory,   // 3.3
    Hurt, GiveXP, UseAbility, SetTeam,                                    // 3.4
    SetBrainState, Harvest, Water, ChangeForm, SaveGame, LoadGame,        // 3.5
    GiveStatus, CureStatus, OpenCrafting, Equip,                          // 3.8
    PlayMusic, Count                                                      // 4.0
};
struct RuleStep {
    RuleAction action = RuleAction::ShowMessage;
    std::string target;               // see above
    std::string text;                 // message / sound / effect / scene / item name
    glm::vec3 vec{0.0f};              // offset, rotation, impulse
    float value = 1.0f;               // amount / seconds
    float delay = 0.0f;               // wait before doing it
};
struct Rule {
    RuleTrigger trigger = RuleTrigger::PlayerTouches;
    std::string arg;                  // key name / tag / interaction prompt
    float value = 1.0f;               // seconds / score / radius
    bool once = true;                 // fire only the first time
    std::string requires;             // only if the player has this item (e.g. "Gold key")
    std::vector<RuleStep> steps;
    // runtime
    int fired = 0;
    float timer = 0.0f;
    bool inside = false;
};
struct RulesComponent {
    std::vector<Rule> rules;
};

// 4.0: follows a bone of another object (a shovel in a hand, a lantern on a belt). Worn items with a model make these.
struct AttachComponent {
    std::string to;                    // the other object's name
    std::string bone = "handslot.r";   // a bone of its model ("hand", "head", "spine"...); "" = the object itself
    glm::vec3 offset{0.0f};            // from the bone, in its space
    glm::vec3 rotation{0.0f};          // degrees
    float scale = 1.0f;
    std::string own;                   // 4.1: a bone of THIS object that must land on the target (first-person arms by their camera bone)
    std::string fromItem;              // runtime: made by this worn item (not saved)
};

// 4.2, runtime (scripts): a model that turns into another one made of the same points (a sheet of paper that is crumpled, a
// cushion that loses its air). "pop": its separate pieces (the bubbles of a wrap) go flat one by one.
struct MorphComponent {
    std::string to;
    float amount = 0.0f;
    // worked out when it changes
    std::vector<std::shared_ptr<class Mesh>> meshes;
    std::string madeFrom;
    float made = -1.0f;
};

// 4.2, runtime (scripts): many small loose things in a box (packing peanuts, wood shavings, balls of paper). They pile up, make
// room for what is put among them, jump when the box is shaken, and the ones that go over the edge fall to the ground.
struct PiecesComponent {
    std::vector<std::string> meshes;
    float radius = 0.0122f, size = 1.0f;       // of one piece; how much its model is scaled
    glm::vec3 box{0.4f, 0.3f, 0.3f};           // the room inside: width, height, depth; the origin is the middle of its floor
    float floor = 0.0f;                        // the pieces lie on this height (below it the filling is not seen)
    int count = 300;
    bool lid = false;                          // closed: nothing leaves it
    struct Body { glm::vec3 at{0.0f}, half{0.05f}; glm::quat turn{1, 0, 0, 0}; };
    std::vector<Body> bodies;                  // what lies among them, in its space
    std::vector<glm::vec4> push;               // hands and tools, in the world: a place and a radius
    float burnt = 0.0f;                        // 0..1 darkens them
    // the simulation
    struct Piece { glm::vec3 p, v; glm::quat turn; int kind = 0; float shade = 1.0f; bool away = false, still = false; };
    std::vector<Piece> pieces;
    glm::mat4 was{0.0f};
    float calm = 0.0f;
    size_t bodyKey = 0;
    bool hidden = false;
};

// 4.2, runtime (scripts): a hand goes to a place and the arm follows it: the shoulder stays, the elbow bends, the forearm turns
// with the hand. The fingers keep what the animation does with them.
struct ArmReach {
    std::string upper, lower;          // the two bones of the arm ("" = the parents of the hand)
    std::string to;                    // the object whose space the numbers are in, "" = the world
    glm::vec3 at{0.0f};                // where the hand bone lands
    glm::quat turn{1.0f, 0.0f, 0.0f, 0.0f};
    glm::vec3 shoulder{0.0f}, elbow{0.0f, -1.0f, 0.0f};   // where the arm starts, and the side the elbow points to
    bool hasTurn = false, hasShoulder = false;
    float weight = 1.0f;               // 0 = the animation, 1 = the place
    float stretch = 1.2f;              // how much longer the arm may get before the shoulder follows
};
struct ReachComponent { std::map<std::string, ArmReach> hands; };

struct AudioSourceComponent {
    std::string clip;            // path relative to assets/; several separated by ';' = a different one each time
    float volume = 1.0f;
    bool loop = false;
    bool playOnStart = true;
    // 4.0
    bool spatial = false;        // heard from where it is: louder up close, from the left or the right
    float range = 25.0f;         // metres it can be heard from (spatial)
    float repeatMin = 0.0f, repeatMax = 0.0f;   // > 0: plays again every few seconds (birds, owls, a far bell)
    float pitchVariation = 0.0f; // each time a little higher or lower (0.1 = up to 10%)
    int group = 0;               // which volume slider of the player it follows: 0 effects, 1 music, 2 ambience
    // runtime
    int handle = 0;
    float timer = -1.0f;
};

} // namespace ember
