#pragma once
#include "ember/Components.h"
#include "ember/Renderer.h"
#include "ember/Story.h"
#include "ember/Systems.h"
#include "ember/Combat.h"
#include "ember/AI.h"
#include "ember/Growth.h"
#include "ember/RPG.h"

#include <entt/entt.hpp>
#include <string>
#include <vector>
#include <functional>
#include <memory>
#include <algorithm>
#include <unordered_map>
#include <map>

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

// What a character is doing with an Interactable right now (see Scene::StartInteraction).
struct ActiveInteraction {
    Entity object;
    int index = -1;
    InteractionDef def;
    float time = 0.0f;
    glm::vec3 standPos{0.0f}, standRot{0.0f};
    BodyType savedBody = BodyType::Dynamic;
    bool posed = false;
    float particleTimer = 0.0f;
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
    // Story: conversations with answers, quests and flags (see ember/Story.h)
    std::vector<Dialogue> dialogues;
    std::vector<Quest> quests;
    static const std::vector<CharacterClass>& DefaultClasses();
    const std::vector<CharacterClass>& Classes() const { return classes.empty() ? DefaultClasses() : classes; }

    struct HudSettings {
        bool compass = true, minimap = true, health = true, score = true, timer = false, crosshair = true;
        bool classSelect = false;           // "Choose your class" screen when the game starts
        std::string scoreLabel = "Score";
        std::string font, titleFont;        // 3.7: your own fonts (.ttf in assets/fonts) for the HUD and menus, "" = the engine's
        // Your own pieces on screen (Game data > HUD, 3.5): text with values in it, bars for stats, pictures and panels.
        struct Element {
            int type = 0;                   // 0 text, 1 bar, 2 picture, 3 panel
            std::string text = "Gold: {score}";   // {score} {money} {level} {xp} {day} {season} {time} {stat:Mana} {max:Mana} {item:Apple} {flag:x} {form} {state}
            std::string stat = "Health";    // bars: a stat of the player, or "Object name/Stat"
            std::string image;              // pictures: an image file
            int anchor = 0;                 // 0 top left, 1 top, 2 top right, 3 left, 4 middle, 5 right, 6 bottom left, 7 bottom, 8 bottom right
            glm::vec2 offset{24.0f, 24.0f}; // from that corner / edge, in pixels at 1600 x 900
            glm::vec2 size{260.0f, 22.0f};
            glm::vec4 color{1.0f, 0.85f, 0.45f, 1.0f};
            glm::vec4 back{0.0f, 0.0f, 0.0f, 0.55f};
            float fontSize = 26.0f;
            std::string showIf;             // only while this flag is set ("" = always)
        };
        std::vector<Element> elements;
    } hud;
    std::string gameLanguage = "en";        // the language the game starts in ("en", "es"); players can change it in Settings
    // The game maker's own texts in other languages: translations["es"]["Sword"] = "Espada" (items, dialogue, messages...)
    std::map<std::string, std::map<std::string, std::string>> translations;
    // Points the game's texts (GT) at this scene's language: call once per frame before drawing the HUD.
    void UseLanguage(const std::string& lang);
    // Every text of this game a player can read (names, messages, dialogue, HUD...), for the translation table.
    std::vector<std::string> PlayerTexts();
    // Title screen and pause menu, as the game maker sets them in the editor (Game window > Menus).
    struct MenuButton { std::string label; int action = 0; std::string arg; };   // action: 0 play / resume, 1 settings, 2 quit, 3 restart, 4 load a level (arg)
    struct MenuSettings {
        bool titleScreen = false;           // show the title menu before the game starts
        std::string title, subtitle;        // empty title = the level name
        int layout = 0;                     // 0 centred, 1 left column, 2 bottom left, 3 right column
        int buttonStyle = 1;                // 0 plain text, 1 boxes, 2 underlined, 3 pills
        glm::vec4 accent{0.94f, 0.78f, 0.45f, 1.0f};
        glm::vec4 textColor{1.0f, 1.0f, 1.0f, 1.0f};
        float dim = 0.45f;                  // darkens the world behind the menu
        float titleSize = 72.0f;
        bool slowCamera = true;             // title screen: the camera drifts slowly around the scene
        std::string pauseTitle = "PAUSED";
        std::vector<MenuButton> titleButtons{{"Play", 0, ""}, {"Settings", 1, ""}, {"Quit", 2, ""}};
        // actions: 0 start / resume, 1 settings, 2 quit, 3 restart, 4 load a level (arg), 5 save the game, 6 load the saved game (arg = slot)
        std::vector<MenuButton> pauseButtons{{"Resume", 0, ""}, {"Save", 5, ""}, {"Load", 6, ""}, {"Restart", 3, ""}, {"Settings", 1, ""}, {"Quit", 2, ""}};
    } menus;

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
    void DrawGui(struct GuiPainter& g);           // 4.1: what the scripts draw on the screen
    void Shake(float amount) { cameraShake = std::max(cameraShake, amount); }
    // Slows the game to `scale` for `seconds` of real time (hit-stop, slow motion), on top of timeScale. It always
    // ends by itself, so the game can't stay slow; pausing simply pauses the countdown.
    void HoldTime(float seconds, float scale) {
        if (seconds <= 0.0f) { timeHold = 0.0f; return; }
        timeHoldScale = std::clamp(scale, 0.0f, 4.0f);
        timeHold = std::max(timeHold, seconds);
    }
    float timeHold = 0.0f, timeHoldScale = 1.0f;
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
        // story progress
        struct QuestProgress { int state = 0; int step = 0; float changed = -100.0f; };   // state: 0 not started, 1 active, 2 done, 3 failed
        std::map<std::string, QuestProgress> questState;
        std::map<std::string, int> flags;
        std::string trackedQuest;                     // shown under the objective
        struct StoryToast { std::string head, text; float time = 0.0f; };
        std::vector<StoryToast> storyToasts;          // "NEW QUEST", "QUEST COMPLETE"
        // a list of choices on screen (shops, "what to do with this" in life sims...). Open it with OpenChoiceMenu.
        struct ChoiceMenu {
            bool open = false;
            std::string title, footer;
            std::vector<std::string> options, details;
            std::vector<bool> ok;
            int selected = 0, hover = -1, clicked = -1;
            float openedAt = 0.0f;
            std::function<void(int)> onPick;          // index chosen, -1 when closed without choosing
            bool keepOpen = false;                    // shops: stays open after buying
        } choice;
        // farming / life-sim clock and the bars the HUD shows (Farm and Needs behaviours fill them)
        int day = 1;
        std::string season;                           // "Spring" ... empty = no calendar on screen
        struct NeedBar { std::string name; float value = 1.0f; glm::vec3 color{1.0f}; };
        std::vector<NeedBar> needs;
        std::string mood;
        std::vector<std::string> toolbar;             // farming tools / seeds, the selected one is toolSelected
        int toolSelected = 0;
        float actionProgress = -1.0f;                 // 0..1 progress bar of a timed action (eating, sleeping...), -1 none
        std::string actionLabel;
        bool freeMouse = false;                       // the game wants the mouse pointer (click to move, menus)
        bool scriptMenus = false;                     // 4.1: a script draws the title and pause menus (Esc goes to it)
        bool quit = false;                            // 4.1: a script asked to close the game
        bool openSettings = false;                    // 4.1: a script asked for the settings page
        bool freeze = false;                          // 4.1: the player's controls are off (a terminal, a cutscene made in Lua)
        bool scriptCamera = false;                    // 4.1: a script moves the camera; characters leave it alone
        bool crouched = false;                        // 4.1: set by the first-person character
        entt::entity cameraFrom = entt::null;         // 4.1: the camera follows a bone of this object (looks along its -Z)
        std::string cameraBone;
        float cameraBlend = 0.0f;                     // 0 the normal camera .. 1 the bone
        glm::vec3 cameraOffset{0.0f}, cameraTilt{0.0f};   // 4.1: a script's head movement, on top of the character's camera
        bool lookSet = false;                         // 4.1: a script turned the player's head to look (yaw, pitch)
        glm::vec2 look{0.0f};
        bool clickToMove = false;                     // a controller walks to what is clicked (the engine leaves clicks alone)
        // 3.4 combat: the foe the player locked onto, damage numbers, the ability bar
        entt::entity lockTarget = entt::null;
        std::vector<DamagePopup> popups;
        bool abilityKeysTaken = false;                // a controller uses the mouse buttons itself this frame (bow aiming...)
        // 3.8 the inventory screen (OpenBag): items in a grid, the equipment, what is selected
        struct Bag {
            bool open = false;
            int selected = 0;                         // grid cell; -1 - n = equipment slot n
            float openedAt = 0.0f;
            std::string message;                      // "Can't use that here"
            float messageTime = 0.0f;
            int hover = -1000, clicked = -1000;       // the HUD's mouse: a cell or slot under it / clicked (-1000 none)
            bool doubleClicked = false;
        } bag;
        // turn-based battles (Battler behaviour): what the HUD shows, and what the player clicked
        struct BattleHud {
            bool active = false;
            struct Unit {
                std::string name;
                float hp = 0, maxHp = 1, mp = 0, maxMp = 1;
                int level = 1;
                bool party = true, alive = true, acting = false, targeted = false, defending = false;
                glm::vec3 head{0.0f};
            };
            std::vector<Unit> units;                  // the party first, then the enemies
            std::vector<std::string> order;           // who acts next
            std::string title;                        // "Kaito" (whose turn) / "Skills" / "Choose a target"
            std::vector<std::string> options, details;
            std::vector<bool> optionOk;
            int selected = 0, hover = -1, clicked = -1;
            bool menuOpen = false;
            std::string log, banner, rewards;
            float bannerTime = 0.0f;
            struct Popup { glm::vec3 pos; std::string text; glm::vec4 color; float time = 0.0f; };
            std::vector<Popup> popups;
        } battle;
        // versus fights (FightMatch behaviour): the HUD draws health bars, timer, rounds and banners
        struct FightHud {
            bool active = false;
            std::string names[2];
            float health[2] = {1.0f, 1.0f}, shownHealth[2] = {1.0f, 1.0f};   // 0..1, shown = the red bar that catches up
            float meter[2] = {0.0f, 0.0f};                                     // special meter 0..1
            int wins[2] = {0, 0}, roundsToWin = 2, round = 1;
            float timer = 99.0f;
            bool timed = true;
            std::string banner, sub;                                           // "ROUND 1", "FIGHT!", "K.O."
            float bannerTime = 0.0f;
            int combo[2] = {0, 0};
            float comboTime[2] = {0.0f, 0.0f};
            std::string help;
        } fight;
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
    // Ragdoll: the character's skeleton goes limp and falls with physics (death, knock-outs). push = m/s.
    bool StartRagdoll(Entity e, const glm::vec3& push = glm::vec3(0.0f));
    bool HasRagdoll(Entity e) const;
    void StopRagdoll(Entity e);                       // back to its animations
    // Adds one particle to an emitter by hand (splashes, impacts) - it uses the emitter's look and lifetime.
    void EmitParticle(Entity emitter, const glm::vec3& position, const glm::vec3& velocity = glm::vec3(0.0f));
    // Shows a list of choices; onPick gets the index (or -1 if the player backs out). W S / 1-9 / mouse, E to pick, Q / Esc to close.
    void OpenChoiceMenu(const std::string& title, const std::vector<std::string>& options, std::function<void(int)> onPick,
                        const std::vector<std::string>& details = {}, const std::vector<bool>& ok = {}, bool keepOpen = false);
    void CloseChoiceMenu(bool picked = false);
    void UpdateChoiceMenu();
    // A ray from a pixel of the last rendered view into the world (click to move, picking).
    void ScreenRay(float x, float y, float w, float h, glm::vec3& origin, glm::vec3& dir) const;
    // A camera position that wins over the game camera (battles, cutscene-like moments). Blends in and out.
    struct CameraOverride {
        bool active = false;
        glm::vec3 position{0.0f}, target{0.0f};
        float fov = 50.0f, aperture = 0.0f;
        float changed = -100.0f;                  // game time when it was switched on / off
    } cameraOverride;
    void SetCameraOverride(bool on, const glm::vec3& position = glm::vec3(0.0f), const glm::vec3& target = glm::vec3(0.0f), float fov = 50.0f);
    // Where a world point is on screen (pixels of a w x h view) for the last rendered frame. False if behind the camera.
    bool WorldToScreen(const glm::vec3& p, float w, float h, glm::vec2& out) const;
    // Simple talk: a few lines in a box (E / Space advances).
    void StartDialog(const std::string& speaker, const std::vector<std::string>& lines);
    // A conversation from the Story window, with answers. The speaker gets the close-up camera.
    bool StartConversation(const std::string& id, Entity speaker = {});
    // 4.0: the player's progress carried into the next level (items, flags, quests, health, gear...)
    std::string TravelState();
    void ApplyTravel(const std::string& state);
    bool PlacePlayerAt(const std::string& objectName);   // arriving at a door: "levels/town.scene.json#North gate" in Load level
    void EndConversation();
    bool InDialog() const { return m_talk.active; }
    // What the HUD shows while talking.
    struct TalkView {
        bool active = false;
        std::string speaker, text;
        bool playerSpeaks = false;
        float age = 0.0f;                             // seconds since the line appeared (typewriter)
        std::vector<std::string> choices;
        int selected = 0;
        bool last = false;                            // nothing after this line
    };
    TalkView Talk() const;
    void SelectChoice(int visibleIndex);              // hover
    void PickChoice(int visibleIndex);                // click / number key
    void ContinueTalk();                              // next line (or the selected answer)
    // Quests and flags.
    const Quest* FindQuest(const std::string& id) const;
    const Dialogue* FindDialogue(const std::string& id) const;
    void StartQuest(const std::string& id);
    void AdvanceQuest(const std::string& id);         // the current step is done (the last step completes it)
    void CompleteQuest(const std::string& id);
    void FailQuest(const std::string& id);
    int QuestStatus(const std::string& id) const;     // 0 not started, 1 active, 2 done, 3 failed
    int QuestStep(const std::string& id) const;       // 0-based current step
    void SetFlag(const std::string& name, int value = 1);
    int Flag(const std::string& name) const;
    bool Check(const StoryCondition& c) const;
    void Run(const StoryAction& a, Entity speaker = {});
    void ShowMessage(const std::string& text, float seconds = 3.0f);
    void AddScore(int amount);
    void GiveItem(const std::string& item);
    bool TakeItem(const std::string& item);   // removes one; false if there was none
    bool HasItem(const std::string& item) const;
    void Win(const std::string& text = "");
    void Lose(const std::string& text = "");
    // Hurts anything with a HealthComponent (negative = heal). Returns true if it died.
    bool Damage(Entity target, float amount, const glm::vec3& from = glm::vec3(0.0f));
    void Respawn();                                         // player back to the checkpoint
    // Smoothly moves / rotates an object (doors, platforms, lifts).
    void Tween(Entity e, const glm::vec3& moveBy, const glm::vec3& rotateBy, float seconds);
    // Fires "Rules" of an entity for an event (used by behaviours: e.g. a collectible calls Notify(e, Destroyed)).
    void NotifyRules(Entity e, RuleTrigger trigger, Entity other = {}, const std::string& arg = "");
    void NotifyAllRules(RuleTrigger trigger, const std::string& arg, Entity other = {});   // every object listening (arg "" = any)

    // ------------------------------------------------------------ systems (Systems.h) ---
    std::vector<ItemDef> itemDefs;                   // every kind of item of the game
    CalendarSettings calendar;
    // Stats of any object. "Health" falls back to its Health, the player's "Money" to the score.
    bool HasStat(Entity e, const std::string& stat) const;
    float GetStat(Entity e, const std::string& stat, float fallback = 0.0f) const;
    float StatMax(Entity e, const std::string& stat) const;
    void ChangeStat(Entity e, const std::string& stat, float amount);
    void SetStat(Entity e, const std::string& stat, float value);
    // Items and money of anyone (the player: game.items and the score).
    const ItemDef* FindItemDef(const std::string& name) const;
    int CountItem(const std::string& item) const;
    int CountItem(Entity holder, const std::string& item) const;
    void GiveItemTo(Entity holder, const std::string& item, int count = 1);
    bool TakeItemFrom(Entity holder, const std::string& item, int count = 1);
    int Money(Entity holder) const;
    void AddMoney(Entity holder, int amount);
    bool UseItem(Entity user, const std::string& item);   // its stat changes and actions; used up if it says so
    void OpenInventory();                                // the player's bag in the choice menu (key I)
    void OpenShop(Entity shop);                          // buy and sell with a ShopComponent
    // Interactions: things characters do with objects (Interactable component).
    bool CanInteract(Entity user, Entity object, int action, std::string* whyNot = nullptr) const;
    bool StartInteraction(Entity user, Entity object, int action);   // checks, pays, then runs (timed ones take a while)
    void StopInteraction(Entity user, bool finished = false);
    const ActiveInteraction* Doing(Entity user) const;               // null when free
    Entity UserOf(Entity object) const;                              // who is using it
    glm::vec3 InteractionSpot(Entity object) const;                  // where a character stands to use it
    std::string InteractableName(Entity object) const;
    void OfferInteractions(Entity user, Entity object);              // one action: do it; several: a menu
    // Calendar
    void NewDay();                                       // the day (and maybe the season) changes
    void SleepUntil(float hour, bool passedOut = false); // to that hour of the next morning
    void SkipTime(float hours);
    std::string SeasonName() const;
    int DayOfSeason() const;                             // 1..daysPerSeason
    // ---------------------------------------------------------- combat (Combat.h) ---
    CombatSettings combat;
    // Hurts with a damage type (resistances apply) on behalf of an attacker (teams, experience). Negative heals.
    bool Hurt(Entity target, float amount, const std::string& type, Entity attacker = {}, const glm::vec3& from = glm::vec3(0.0f));
    float DamageMultiplier(Entity target, const std::string& type) const;   // 2 weak .. 0 immune, negative absorbs
    // Teams: objects without a Team component use their tag ("Player", "Enemy"); others are in no team.
    std::string TeamOf(Entity e) const;
    const TeamDef* FindTeam(const std::string& name) const;
    bool Hostile(Entity a, Entity b) const;              // they fight each other
    Entity NearestHostile(Entity from, float range, bool needSight = true) const;
    // Abilities (Abilities component). aimAt: a target to aim at (else the lock-on, the camera or the facing).
    int FindAbility(Entity user, const std::string& name) const;
    bool CanUseAbility(Entity user, int index, std::string* whyNot = nullptr) const;
    bool UseAbility(Entity user, int index, Entity aimAt = {});
    bool UseAbilityToward(Entity user, int index, const glm::vec3& direction);
    float AbilityCooldown(Entity user, int index) const;   // seconds left
    // Experience and levels (Progression component; the player's is shown on the HUD).
    int LevelOf(Entity e) const;
    int XpToNext(Entity e) const;
    void GiveXP(Entity e, int amount);
    // Lock-on
    Entity LockTarget();
    void SetLockTarget(Entity e);
    void Popup(const glm::vec3& pos, const std::string& text, const glm::vec3& color = glm::vec3(1.0f));

    // ------------------------------------------------------------------ AI (AI.h) ---
    // A path around walls and furniture (grid built from the colliders near the walker). False: no way, or too far.
    bool FindPath(Entity walker, const glm::vec3& to, std::vector<glm::vec3>& out, float radius = 0.28f);
    void SetBrainState(Entity e, const std::string& state);
    std::string BrainStateName(Entity e) const;
    // Free will (life sims): how much an Interaction helps someone now, and the best one around for its stats.
    float InteractionScore(Entity user, const InteractionDef& d, float distance) const;
    bool ChooseInteraction(Entity user, Entity& object, int& action, bool asPlayer = false);

    // ------------------------------------------------------ growth and forms (Growth.h) ---
    std::vector<GrowthDef> growthDefs;                 // kinds of growth (Game data > Growth)
    const GrowthDef* FindGrowth(const std::string& name) const;
    const GrowthDef* GrowthForSeed(const std::string& seedItem) const;
    void GrowAll(float days);                          // a new day calls it (rain waters everything)
    bool IsRipe(Entity e) const;
    bool Harvest(Entity plant, Entity by);             // gives its harvest to `by`, then grows back or is gone
    void Water(Entity plant);
    void SetGrowthStage(Entity e, int stage);
    bool ChangeForm(Entity e, int form);               // -1 = back to normal
    int FindForm(Entity e, const std::string& name) const;
    int FormOf(Entity e) const;
    float SpeedMultiplier(Entity e) const;             // form, status effects and equipment: movement controllers multiply by it
    // ------------------------------------------------------------------ sound (4.0) ---
    struct SoundSettings {
        std::string music;                             // the level's music: loops, crossfades when it changes
        std::string nightMusic;                        // plays instead at night ("" = the same)
        float musicVolume = 0.7f;
        std::vector<std::pair<std::string, std::string>> steps;   // footsteps: surface -> files (';'); "" = everywhere else
        float stepVolume = 0.45f;
        bool everyoneSteps = true;                     // characters other than the player make footsteps too
    } sound;
    void UpdateSounds(float dt);
    std::string SurfaceUnder(const glm::vec3& feet, Entity ignore = {});
    // --------------------------------------------------------- level navigation (AI.h, 4.0) ---
    struct NavigationSettings {
        bool bake = false;                             // map the whole level when the game starts
        float cell = 0.5f;                             // metres per cell (smaller = narrower gaps, slower to bake)
    } navigation;
    const LevelNav& BakeNavigation();                  // now (the editor's Bake button, or Start when navigation.bake)
    const LevelNav* LevelNavigation() const { return m_levelNav && m_levelNav->Ready() ? m_levelNav.get() : nullptr; }
    void ClearNavigation() { m_levelNav.reset(); }
    // ----------------------------------------------------------- RPG systems (RPG.h, 3.8) ---
    std::vector<StatusDef> statusDefs;                 // kinds of status effects (Game data > Status effects)
    std::vector<RecipeDef> recipes;                    // what can be crafted (Game data > Crafting)
    // Equipment: wearing takes the item from the bag (the player's game.items, or an Inventory); the old one goes back.
    bool Equip(Entity e, const std::string& item);
    bool Unequip(Entity e, const std::string& slot);
    std::string EquippedIn(Entity e, const std::string& slot) const;
    float EquipDamage(Entity e) const;                 // added to its hits
    float EquipArmor(Entity e) const;
    // Status effects
    const StatusDef* FindStatus(const std::string& name) const;
    bool ApplyStatus(Entity e, const std::string& name, Entity source = {}, float duration = -1.0f);   // false: immune or unknown
    void RemoveStatus(Entity e, const std::string& name);   // "" = all of them
    bool HasStatus(Entity e, const std::string& name) const;
    bool Stunned(Entity e) const;
    float DamageDealtMultiplier(Entity e) const;
    float DamageTakenMultiplier(Entity e) const;
    // Crafting
    bool CanCraft(Entity e, const RecipeDef& r) const;
    bool Craft(Entity e, int recipe);                  // takes the ingredients, gives the result
    void OpenCrafting(const std::string& station);     // the recipes of that station ("" = the ones made anywhere)
    void OpenBag();                                    // the inventory screen (key I): items, equipment, use / wear
    std::vector<std::string> BagItems() const;         // the player's items, one per kind, in the order they came
    bool BagHasEquipment() const;                      // the game has things to wear: the screen shows the slots
    void BagActivate(int cell);                        // use / wear a cell, take off a slot (-1 - n)
    void UpdateBag();
    // ------------------------------------------------------------- saving (SaveGame.cpp) ---
    // Everything in the level (objects with all their components, the time and weather) and the progress (score,
    // items, flags, quests, day). Behaviours start again from their settings (some keep their state in them).
    bool SaveGame(const std::string& slot = "slot1");
    bool LoadGame(const std::string& slot = "slot1");  // happens at the start of the next update
    bool HasSave(const std::string& slot = "slot1") const;
    static std::string SavePath(const std::string& slot);

    // Resolve a rule target ("" self, "@player", "name:X", "tag:Y").
    std::vector<Entity> ResolveTargets(Entity self, const std::string& target);

    entt::registry& Registry() { return m_registry; }

    // Iterate every entity (in creation order).
    void Each(const std::function<void(Entity)>& fn);

private:
    struct TalkState {
        bool active = false;
        Dialogue temp;                     // lines from StartDialog
        int dialogue = -1;                 // index into dialogues, -2 = temp
        int line = 0;
        entt::entity speaker = entt::null;
        float lineStart = 0.0f, started = 0.0f, ended = -100.0f;
        int selected = 0;
        std::vector<int> visible;          // answers shown on this line
        bool haveCam = false;
        glm::vec3 camPos{0.0f}, camTarget{0.0f}, lastGamePos{0.0f}, lastGameTarget{0.0f};
        float camFov = 60.0f, camTime = 0.0f;
    } m_talk;
    const DialogueLine* TalkLine() const;
    void EnterLine(int index);
    void UpdateTalk(float dt);
    RenderCamera TalkCamera(const RenderCamera& game, int w, int h);
    RenderCamera OverrideCamera(const RenderCamera& game, int w, int h);
    glm::mat4 m_lastViewProj{1.0f};
    glm::vec3 m_overrideFrom{0.0f}, m_overrideFromTarget{0.0f};
    friend class Entity;
    void StepPhysics(float dt);
    void FlushDestroyed();
    void UpdateAnimations(float dt);
public:
    void UpdateAttachments();          // 4.0: objects that follow a bone of another (AttachComponent)
    void SolveReach(Entity e);         // 4.2: arms that reach for a place (ReachComponent)
private:
    void UpdateParticles(float dt);
    void UpdateEffects(float dt);
    void ProcessBreaks();
    void SubmitParticles();
    void UpdatePieces(float dt);       // 4.2: loose filling in boxes (PiecesComponent) - Pieces.cpp
    void SubmitPieces();
    static void MakeMorph(const Model& model, const std::string& name, MorphComponent& m);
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
        entt::entity nearDrops = entt::null, splash = entt::null, bounce = entt::null;   // rain detail around the camera
        float splashAcc = 0.0f;
        glm::vec3 camPos{0.0f};
        glm::vec4 lens{0.0f};                      // drops, frost, heat, dust on the camera lens
        bool camUnderwater = false, camCovered = false, camValid = false;
        float coverTimer = 0.0f;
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
    void StepRagdoll(Entity e, Model& model, AnimState& st, float dt);
    // systems
    std::unordered_map<entt::entity, ActiveInteraction> m_doing;
    float m_lastHour = -1.0f;
    void UpdateSystems(float dt);
    void UpdateCombat(float dt);
    void UpdateBrains(float dt);
    void UpdateChanges(float dt);                      // growth by time, forms running out, form keys
    void UpdateRPG(float dt);                          // equipment bonuses, status effects ticking
    void ShowGrowthStage(Entity e, GrowthComponent& g);
    bool ChangeFormImpl(Entity e, int form, bool quiet);
    void ApplyLoad();
    std::string m_pendingLoad;
    bool m_restoring = false;
    void BrainEnter(Entity e, BrainComponent& b, int state);
    bool BrainMove(Entity e, BrainComponent& b, const glm::vec3& target, float speed, float stopDist, float dt);
    void BrainStop(Entity e, BrainComponent& b);
    void BrainFace(Entity e, BrainComponent& b, const glm::vec3& at, float dt);
    bool BrainCheck(Entity e, BrainComponent& b, const BrainRule& r);
    void BrainAct(Entity e, BrainComponent& b, float dt);
    float m_brainDt = 1.0f / 60.0f;
    void UpdateProjectiles(float dt);
    void PlayerAbilityInput();
    glm::vec3 AimFor(Entity user, Entity target, glm::vec3& origin);
    bool UseAbilityFrom(Entity user, int index, const glm::vec3& origin, const glm::vec3& dir);
    void DoAbility(Entity user, const AbilityDef& a, const glm::vec3& origin, const glm::vec3& dir);
    bool Affects(const std::string& team, Entity target, bool healing) const;
    float m_noticeTime = -10.0f;                  // "Not enough mana" at most twice a second
    void HitWith(Entity user, Entity target, const AbilityDef& a, const glm::vec3& from, float scale = 1.0f);
    void UpdateInteractions(float dt);
    void PlayerInteractionInput();
    struct Corpse { entt::entity e; float removeAt; };
    std::vector<Corpse> m_corpses;
    struct PendingHit { entt::entity user; AbilityDef a; glm::vec3 offset, dir; float t; };   // 4.0: hitDelay
    std::vector<PendingHit> m_pendingHits;
    std::unordered_map<entt::entity, std::shared_ptr<AnimState>> m_anim;
    std::unique_ptr<TerrainSystem> m_terrain;
    std::shared_ptr<const std::vector<VegetationBlocker>> m_blockers;
    float m_blockerTimer = 0.0f;
    void UpdateVegetationBlockers(TerrainComponent& tc);

    entt::registry m_registry;
    bool m_running = false;
    std::shared_ptr<LevelNav> m_levelNav;   // 4.0
    std::unordered_map<entt::entity, glm::vec4> m_steps;   // 4.0 footsteps: last position, distance walked
    std::string m_musicNow;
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
