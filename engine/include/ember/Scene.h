#pragma once
#include "ember/Components.h"
#include "ember/Renderer.h"

#include <entt/entt.hpp>
#include <string>
#include <vector>
#include <functional>
#include <memory>
#include <algorithm>
#include <unordered_map>

namespace ember {

class Scene;
class TerrainSystem;
class Model;
struct Pose;

// Lightweight handle to an entity inside a Scene.
class Entity {
public:
    Entity() = default;
    Entity(entt::entity h, Scene* s) : m_handle(h), m_scene(s) {}

    template <typename T, typename... Args> T& Add(Args&&... args);
    template <typename T> T& Get();
    template <typename T> T* TryGet();
    template <typename T> bool Has() const;
    template <typename T> void Remove();
    template <typename T, typename... Args> T& GetOrAdd(Args&&... args);

    bool Valid() const;
    uint64_t ID();
    const std::string& Name();
    TransformComponent& Transform() { return Get<TransformComponent>(); }

    entt::entity Handle() const { return m_handle; }
    Scene* GetScene() const { return m_scene; }
    explicit operator bool() const { return Valid(); }
    bool operator==(const Entity& o) const { return m_handle == o.m_handle && m_scene == o.m_scene; }
    bool operator!=(const Entity& o) const { return !(*this == o); }

private:
    entt::entity m_handle = entt::null;
    Scene* m_scene = nullptr;
};

class Scene {
public:
    Scene();
    ~Scene();

    Entity CreateEntity(const std::string& name = "Entity", uint64_t id = 0);
    void DestroyEntity(Entity e);          // deferred while playing
    Entity Duplicate(Entity e);
    Entity FindByName(const std::string& name);
    Entity FindByID(uint64_t id);
    std::vector<Entity> FindAllWithTag(const std::string& tag);
    Entity PrimaryCamera();
    size_t EntityCount() const;
    void Clear();

    // Runtime
    void Start();                          // scripts OnCreate, audio playOnStart
    void Stop();
    void Update(float dt);                 // scripts + physics + animation
    void AnimatePreview(float dt);         // advance animations + particles only (editor preview)
    bool Running() const { return m_running; }
    bool paused = false;
    float timeScale = 1.0f;

    // Rendering: these call Renderer::BeginScene and submit everything; call Renderer::EndScene() after
    // adding any extra debug drawing.
    void Render(int width, int height);                                 // through primary camera
    void Render(const RenderCamera& camera, int width, int height);    // explicit camera (editor)
    void DrawColliders();                                               // debug wireframes
    RenderCamera CameraFor(Entity camera, int width, int height);
    // Ground height from a Terrain component, if any.
    bool TerrainHeight(float x, float z, float& height);
    bool WaterLevel(float x, float z, float& level);    // surface height of a Water volume at x,z
    TerrainSystem* Terrain() { return m_terrain.get(); }
    // Animation info for the editor's animation viewer
    struct AnimInfo { float time = 0, duration = 0; int clip = -1; };
    AnimInfo Animation(Entity e);

    // Scene settings
    std::string name = "Untitled";
    Environment environment;
    glm::vec3 gravity{0.0f, -20.0f, 0.0f};
    // Simple on-screen quest text shown by the player app (scripts can change it).
    std::string hudTitle, hudObjective;
    std::string hudPrompt;                 // e.g. "E  Break" - cleared every frame, set by scripts
    // Which parts of the built-in game HUD are shown (any genre).
    // Character classes offered on the "Choose your class" screen and used by the hero. Fully editable:
    // add your own (Paladin, Ninja, Necromancer...) with their stats, attack and weapons.
    struct CharacterClass {
        std::string name = "Adventurer";
        std::string description;
        float hp = 100.0f, stamina = 100.0f, mana = 0.0f;
        float speed = 1.0f;                // movement multiplier
        float damage = 12.0f;              // melee damage per hit
        float attackSpeed = 1.0f;
        int jumps = 1;
        int attack = 0;                    // 0 melee, 1 bow (right click aims), 2 magic (fireballs)
        bool canBlock = true;              // right click blocks (melee)
        bool healSpell = false;            // Q heals using mana
        float spellCost = 15.0f, healCost = 40.0f, spellDamage = 40.0f;
        float dodgeCost = 20.0f;
        std::string weaponRight, weaponLeft;   // models held in the hands ("Sword", "Staff", "Bow", "Shield"...)
        glm::vec4 color{0.55f, 0.8f, 0.5f, 1.0f};
    };
    std::vector<CharacterClass> classes;          // empty = the built-in five
    static const std::vector<CharacterClass>& DefaultClasses();
    const std::vector<CharacterClass>& Classes() const { return classes.empty() ? DefaultClasses() : classes; }

    struct HudSettings {
        bool compass = true, minimap = true, health = true, score = true, timer = false, crosshair = true;
        bool classSelect = false;           // "Choose your class" screen when the game starts
        std::string scoreLabel = "Score";
    } hud;

    // World simulation: time of day, weather, fire, cloth, hair, ocean
    Environment EffectiveEnvironment() const;     // environment after time of day + weather
    void Ignite(Entity e);                        // set a Flammable object on fire
    void Extinguish(Entity e);
    bool IsBurning(Entity e);
    void SnapToGround();                          // place GroundSnap objects on the terrain
    void UpdateShapes();                          // rebuild shapes whose parameters changed (cheap otherwise)
    // Terrain brushes (editor): 0 raise, 1 lower, 2 flatten to `target`, 3 smooth, 4 roughen.
    bool SculptTerrain(glm::vec2 center, float radius, float strength, int mode, float target = 0.0f);
    // World matrix of a bone of an animated model ("Head", "Hand.R"... partial names work).
    bool BoneWorld(Entity e, const std::string& bone, glm::mat4& out);
    struct ClothState;   // simulation state (World.cpp)
    struct HairState;

    // Effects & destruction
    void Break(Entity e, const glm::vec3& point, float force = -1.0f);   // shatter a Destructible (or any box)
    Entity SpawnEffect(const std::string& preset, const glm::vec3& position, float scale = 1.0f);
    void Shake(float amount) { cameraShake = std::max(cameraShake, amount); }
    float cameraShake = 0.0f;

    // Cinematics
    void PlayCinematic(Entity e);
    void StopCinematic();
    Entity ActiveCinematic();
    static RenderCamera EvaluateCinematic(const CinematicComponent& c, float time, int width, int height);

    // ------------------------------------------------------------ game state ---
    // Shared by every genre: score, the player's health, items (keys), messages, win / lose.
    struct GameState {
        int score = 0;
        int lives = 0;                      // 0 = unlimited respawns at the last checkpoint
        std::vector<std::string> items;     // keys and other collected items
        std::string message;                // centre-screen message
        float messageTime = 0.0f;
        int result = 0;                     // 0 playing, 1 won, 2 lost
        std::string resultText;
        bool hasCheckpoint = false;
        glm::vec3 checkpoint{0.0f};
        float time = 0.0f;                  // seconds since Start()
        float damageFlash = 0.0f;           // red screen pulse when the player is hurt
        bool godMode = false;               // editor test option: the player cannot die
        int collectiblesTotal = 0;          // for "3 / 10" counters
        int collectiblesTaken = 0;
        std::string nextScene;              // set by a "Load scene" rule; the app loads it
        std::string dialogName;
        std::vector<std::string> dialogLines;
        int dialogIndex = -1;
        float dialogStart = 0.0f;
        std::string crosshair;              // set by weapons: "" none, "dot", "cross"
        int ammo = -1;                      // -1 = not shown
        float stamina = -1.0f, staminaMax = 0.0f;   // shown when max > 0 (set by the player character)
        float mana = -1.0f, manaMax = 0.0f;
        bool choosingClass = false;         // class selection screen is open
        int chosenClass = -1;               // picked on the class screen (0 adventurer .. 4 rogue)
    } game;
    Entity Player();                                        // first active entity tagged "Player"
    // Ray against colliders (boxes, spheres) and the terrain. Triggers are ignored.
    struct RayHit { Entity entity; glm::vec3 point{0.0f}, normal{0.0f, 1.0f, 0.0f}; float distance = 0.0f; bool terrain = false; };
    bool Raycast(const glm::vec3& origin, const glm::vec3& dir, float maxDistance, RayHit& hit, Entity ignore = {});
    // Dialogue box shown by the player app (E / Space advances).
    void StartDialog(const std::string& speaker, const std::vector<std::string>& lines);
    bool InDialog() const { return game.dialogIndex >= 0; }
    void ShowMessage(const std::string& text, float seconds = 3.0f);
    void AddScore(int amount);
    void GiveItem(const std::string& item);
    bool HasItem(const std::string& item) const;
    void Win(const std::string& text = "");
    void Lose(const std::string& text = "");
    // Hurts anything with a HealthComponent (negative = heal). Returns true if it died.
    bool Damage(Entity target, float amount, const glm::vec3& from = glm::vec3(0.0f));
    void Respawn();                                         // player back to the checkpoint
    // Smoothly moves / rotates an object (doors, platforms, lifts).
    void Tween(Entity e, const glm::vec3& moveBy, const glm::vec3& rotateBy, float seconds);
    // Fires "Rules" of an entity for an event (used by behaviours: e.g. a collectible calls Notify(e, Destroyed)).
    void NotifyRules(Entity e, RuleTrigger trigger, Entity other = {});
    // Resolve a rule target ("" self, "@player", "name:X", "tag:Y").
    std::vector<Entity> ResolveTargets(Entity self, const std::string& target);

    entt::registry& Registry() { return m_registry; }

    // Iterate every entity (in creation order).
    void Each(const std::function<void(Entity)>& fn);

private:
    friend class Entity;
    void StepPhysics(float dt);
    void FlushDestroyed();
    void UpdateAnimations(float dt);
    void UpdateParticles(float dt);
    void UpdateEffects(float dt);
    void ProcessBreaks();
    void SubmitParticles();
    void UpdateGame(float dt);
    void UpdateWorld(float dt);
    void UpdateFire(float dt);
    void UpdateCloth(float dt);
    void SubmitWorld(const RenderCamera& camera);
    struct WeatherState {
        float cloud = 0.45f, rain = 0.0f, snow = 0.0f, fog = 0.0f, storm = 0.0f;
        bool init = false;
        float lightningTimer = 6.0f, flash = 0.0f, thunderDelay = -1.0f;
        int rainLoop = -1;
        entt::entity emitter = entt::null;
        int emitterKind = 0;                       // 1 rain, 2 snow
    } m_wx;
    struct FireState { entt::entity fx = entt::null; float dmgTimer = 0.0f, strength = 1.0f; };
    std::unordered_map<entt::entity, FireState> m_fires;
    std::unordered_map<entt::entity, std::shared_ptr<ClothState>> m_cloth;
    std::unordered_map<entt::entity, std::shared_ptr<HairState>> m_hair;
    void RunSteps(Entity self, Entity other, const std::vector<RuleStep>& steps, size_t first = 0);
    void DoStep(Entity self, Entity other, const RuleStep& step);
    struct PendingStep { entt::entity self, other; RuleStep step; float time; };
    std::vector<PendingStep> m_pendingSteps;
    struct TweenState { entt::entity e; glm::vec3 fromPos, toPos, fromRot, toRot; float t, duration; };
    std::vector<TweenState> m_tweens;

    struct ParticleState;
    std::unordered_map<entt::entity, std::shared_ptr<ParticleState>> m_particles;
    struct PendingBreak { entt::entity e; glm::vec3 point; float force; };
    std::vector<PendingBreak> m_breaks;
    std::vector<std::pair<std::string, glm::vec4>> m_effectQueue;   // preset, position + scale
    entt::entity m_cinematic = entt::null;
    float m_shakeTime = 0.0f;

    struct AnimState;
    std::unordered_map<entt::entity, std::shared_ptr<AnimState>> m_anim;
    std::unique_ptr<TerrainSystem> m_terrain;
    std::shared_ptr<const std::vector<VegetationBlocker>> m_blockers;
    float m_blockerTimer = 0.0f;
    void UpdateVegetationBlockers(TerrainComponent& tc);

    entt::registry m_registry;
    bool m_running = false;
    float m_accumulator = 0.0f;
    std::vector<entt::entity> m_pendingDestroy;
    std::vector<std::pair<entt::entity, entt::entity>> m_contacts, m_prevContacts;
};

// ---- Entity template implementations --------------------------------------
template <typename T, typename... Args> T& Entity::Add(Args&&... args) {
    return m_scene->m_registry.emplace_or_replace<T>(m_handle, std::forward<Args>(args)...);
}
template <typename T> T& Entity::Get() { return m_scene->m_registry.get<T>(m_handle); }
template <typename T> T* Entity::TryGet() { return m_scene->m_registry.try_get<T>(m_handle); }
template <typename T> bool Entity::Has() const { return m_scene->m_registry.all_of<T>(m_handle); }
template <typename T> void Entity::Remove() { m_scene->m_registry.remove<T>(m_handle); }
template <typename T, typename... Args> T& Entity::GetOrAdd(Args&&... args) {
    return m_scene->m_registry.get_or_emplace<T>(m_handle, std::forward<Args>(args)...);
}

} // namespace ember
