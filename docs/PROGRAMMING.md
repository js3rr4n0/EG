<p align="right"><b>English</b> | <a href="PROGRAMMING.es.md">Español</a></p>

# Programming in Ember

You can make a whole game in Ember **without code**: templates, the Library, behaviour cards, rules ("when this happens, do that"), the Story window and the Test panel cover most games. This guide is for when you want to add something new.

## Two ways: Lua scripts or C++ behaviours

- **Lua scripts** (new in 4.0): no rebuild, no compiler. Give an object the *Lua script* behaviour, press *New script*, write a few lines in any text editor and save: the game picks the new version up even while you are playing. Best for puzzles, levers, cutscenes, bosses with phases, anything specific to one game.
- **C++ behaviours**: new cards for the editor, full speed, the whole engine. Best for new systems that many games will use.

## Lua scripts

A script is a `.lua` file in the game's `scripts/` folder. It can define any of these functions:

```lua
function start() end                 -- the game starts (and again when you save the file while playing)
function update(dt) end              -- every frame; dt = seconds since the last one
function touch(other) end            -- something solid touched this object
function enter(other) end            -- something walked into it (needs a trigger collider)
function death() end                 -- its health reached 0
function interact(user, action) end  -- the player pressed E here (set "Prompt (E)" on the behaviour)
```

Everything else goes through the `ember` table. This is the lever from the crypt in *The Lake That Remembers*:

```lua
local t = -1
local gate, gy
function interact(user, action)
  if t >= 0 then return end
  gate = ember.find("Iron gate")
  local _, y = ember.position(gate)
  gy, t = y, 0
  ember.sound("sounds/crypt/stone_scrape.ogg", 1, gate)   -- heard from where the gate is
  ember.message("Somewhere, chains rattle. A gate is rising.", 3)
end
function update(dt)
  if t < 0 then return end
  t = t + dt
  local k = math.min(t / 3, 1)
  local x, _, z = ember.position(gate)
  ember.set_position(gate, x, gy + k * 3.2, z)
  if k >= 1 then t = -2; ember.bake_navigation() end      -- the dead can walk through now
end
```

The full list (objects, moving, input, items, stats, combat, quests, conversations, sound, music, travelling to another level, the weather and the look of the world) is in `assets/scripts/README.txt`, next to the editor. The example game's `scripts/` folder has five more: digging (`dig.lua`), the lake's day and night (`lake.lua`), the shrine and the ending (`shrine.lua`), a boss that calls for help at half health (`warden.lua`) and a floating light (`wisp.lua`).

Scripts can't open files or run programs. A script stuck in an endless loop stops with an error, and the editor shows the error under the file name until you save it again.

## The language: C++17

Ember is written in **C++17** with OpenGL 3.3. Your code is a **behaviour**: a small C++ class that the editor shows as a card with sliders, colours and drop-downs. Put a `.cpp` file in the `game/` folder, rebuild (see *Building from source* in the README), and the behaviour appears under *Details > Add behaviour*.

```cpp
#include "Common.h"            // inside game/: Ember plus handy helpers (PlayAnim, YawOf, Blocked...)
using namespace ember;
using namespace ember::game;

class Spinner : public Script {
public:
    void OnUpdate(float dt) override {
        Transform().rotation.y += P("speed") * dt;          // P("key") reads a setting from the card
    }
};
EMBER_BEHAVIOUR(Spinner,
    BehaviourInfo("Spinner", "Movement", "Rotates forever.", "rotate")   // name, category, description, icon
        .Float("speed", "Speed", 90, 0, 720, "Degrees per second"))      // key, label, default, min, max, tip
```

## What a behaviour gets

| Called | When |
|---|---|
| `OnCreate()` | once, when the game starts (or the object is created) |
| `OnUpdate(float dt)` | every frame; `dt` is the seconds since the last frame |
| `OnCollision(Entity other)` | it bumped into something solid |
| `OnTrigger(Entity other)` | something entered its trigger box |
| `OnDeath()` | its health reached 0 |
| `OnDestroy()` | it is being removed |

Settings on the card: `.Float`, `.Int`, `.Bool`, `.Text`, `.Color`, `.Choice("key", "Label", "A|B|C", 0)`. Read them with `P("key")` (number), `PI` (whole number), `PB` (yes / no), `PS` (text), `PC` (colour).

Inside a behaviour: `entity` (this object), `Transform()` (position, rotation in degrees, scale), `World()` (the level).

## Doing things

```cpp
Scene& w = World();
Entity player = w.Player();                                  // the object tagged "Player"
Entity door = w.FindByName("Big Door");
glm::vec3 p = player.Transform().position;

// make and remove objects
Entity box = w.CreateEntity("Crate");
box.Add<MeshRendererComponent>().mesh = "Crate";
box.Transform().position = p + glm::vec3(0, 2, 0);
w.DestroyEntity(box);

// physics: rays, ground, water
Scene::RayHit hit;
if (w.Raycast(p + glm::vec3(0, 1, 0), {0, -1, 0}, 10.0f, hit)) { /* hit.point, hit.normal, hit.entity */ }
float ground, water;
w.TerrainHeight(p.x, p.z, ground);
w.WaterLevel(p.x, p.z, water);
if (auto* rb = box.TryGet<RigidBodyComponent>()) rb->velocity += glm::vec3(0, 8, 0);

// input and sound
if (Input::KeyPressed(Key::E)) Audio::Play("sounds/coin.wav", 0.8f);
if (Input::KeyDown(Key::LeftShift)) { /* running */ }
glm::vec2 mouse = Input::MouseDelta();

// the game: score, items, messages, health, winning
w.AddScore(10);
w.GiveItem("Gold key");
if (w.HasItem("Gold key")) w.ShowMessage("The door opens", 2.0f);
w.Damage(player, 15.0f, entity.Transform().position);
w.SpawnEffect("Sparks", p, 1.0f);                            // Fire, Smoke, Sparks, Dust, Fireflies, Portal...
w.Shake(0.4f);
w.Win("You made it!");                                       // or w.Lose("...")
w.game.nextScene = "levels/level2.scene.json";               // go to another level

// animations (characters with an Animator)
PlayAnim(entity, {"Run", "Walk"});                           // the first clip the model has
w.StartRagdoll(entity, glm::vec3(0, 3, -4));                 // goes limp and falls

// story (the Story window)
w.StartConversation("mayor_intro", entity);                  // conversation id, who speaks
w.StartQuest("relics");
w.AdvanceQuest("relics");                                    // next step; the last step completes it
if (w.QuestStatus("relics") == 2) { /* done */ }
w.SetFlag("met_the_mayor");
if (w.Flag("met_the_mayor")) { }

// camera for a moment (battles, cutscenes)
w.SetCameraOverride(true, glm::vec3(0, 5, 10), glm::vec3(0, 1, 0), 45.0f);
w.SetCameraOverride(false);

// farming and life sims (3.2): calendar, bars, tool bar, timed actions, a menu of choices
w.game.day; w.game.season;                                    // "Spring" 1..28, then Summer, Fall, Winter
w.game.needs = {{"Hunger", 0.7f, {1, 0.6f, 0.3f}}};           // bars bottom-left, w.game.mood above them
w.game.toolbar = {"Hoe", "Watering can"}; w.game.toolSelected = 0;
w.game.actionProgress = 0.5f; w.game.actionLabel = "Cooking...";   // progress bar, -1 hides it
w.game.freeMouse = true;                                      // the mouse pointer stays free (click to move)
w.OpenChoiceMenu("General Store", {"Buy seeds", "Sell crops"}, [&](int i) { /* -1 = closed */ },
                 {"20 gold", "+35 gold"}, {true, true}, /*keepOpen*/ true);
w.TakeItem("Turnip seeds");                                   // items stack: GiveItem twice = 2
glm::vec3 o, d; w.ScreenRay(mouse.x, mouse.y, width, height, o, d);   // a ray under the mouse

// models made from shapes in code (what the Modeler saves)
ModelDesc m; ModelPart p; p.shape = ModelShape::Box; p.bevel = 0.2f; m.parts.push_back(p);
m.sculpt.push_back({{0, 0.5f, 0.5f}, 0.3f, 0.1f, 0});         // position, radius, strength, 0 pull / 1 push / 2 smooth / 3 flatten
Assets::SetModelParts("my_box", BuildModel(m).parts);         // then mesh = "my_box"
w.environment.style = 5;                                      // art style: 5 = cel shading (ArtStyleNames())
// systems (3.3): stats, items, inventories, shops, interactions, calendar
w.ChangeStat(player, "Hunger", -10);                          // any stat; "Health" and the player's "Money" are built in
if (w.GetStat(player, "Energy") < 20) w.ShowMessage("So tired...", 2.0f);
ItemDef bread; bread.name = "Bread"; bread.price = 8; bread.usable = true; bread.stats = {{"Hunger", 35}};
w.itemDefs.push_back(bread);                                  // the Game data window edits this list
w.GiveItemTo(player, "Bread", 2); w.UseItem(player, "Bread");
w.AddMoney(player, 50); w.OpenShop(w.FindByName("Store Counter"));   // it has a ShopComponent
Entity bed = w.FindByName("Bed");
auto& in = bed.Add<InteractableComponent>();
InteractionDef sleep; sleep.name = "Sleep"; sleep.duration = 8; sleep.pose = 1; sleep.stats = {{"Energy", 100}};
in.actions.push_back(sleep);
std::string why;
if (w.CanInteract(player, bed, 0, &why)) w.StartInteraction(player, bed, 0);
if (w.Doing(player)) w.StopInteraction(player, false);
w.calendar.enabled = true; w.SleepUntil(6); w.SkipTime(2.0f); w.SeasonName();
// combat (3.4): teams, damage types, abilities, experience, lock-on
w.Hurt(target, 30, "Fire", player);                           // resistances apply; the attacker gets the experience
if (w.Hostile(player, target)) { }                             // teams (Team component, else the tag Player / Enemy)
Entity foe = w.NearestHostile(turret, 25.0f);                 // the closest foe it can see
auto& ab = player.GetOrAdd<AbilitiesComponent>();
AbilityDef bolt; bolt.name = "Bolt"; bolt.kind = (int)AbilityKind::Projectile; bolt.key = "Q";
bolt.damage = 25; bolt.damageType = "Thunder"; bolt.costStat = "Mana"; bolt.cost = 10; bolt.minLevel = 2;
ab.list.push_back(bolt);
w.UseAbility(turret, 0, foe);                                 // computer characters aim at a target
target.GetOrAdd<ResistancesComponent>().list.push_back({"Thunder", 2.0f});   // weak to thunder
w.GiveXP(player, 50); w.LevelOf(player);                     // Progression component: levels raise stats
w.SetLockTarget(foe);                                         // what Tab does
// AI, growth, forms, saving (3.5)
auto& br = guard.GetOrAdd<BrainComponent>();
BrainState watch; watch.name = "Watch"; watch.action = (int)BrainAction::Wander; watch.radius = 4.0f;
watch.next.push_back({(int)BrainCondition::SeesFoe, "", 0.0f, 1});        // when it sees a foe, go to state 1
BrainState fight; fight.name = "Fight"; fight.action = (int)BrainAction::Fight;
fight.next.push_back({(int)BrainCondition::NoFoe, "", 4.0f, 0});         // no foe for 4 s: back to watching
br.states = {watch, fight};
w.SetBrainState(guard, "Fight");
std::vector<glm::vec3> path; w.FindPath(guard, w.Player().Transform().position, path);
w.Water(plant); w.GrowAll(1.0f); if (w.IsRipe(plant)) w.Harvest(plant, w.Player());   // Growth component
w.ChangeForm(player, w.FindForm(player, "Beast")); w.ChangeForm(player, -1);           // Forms component
w.SaveGame("slot1"); w.LoadGame("slot1");                                               // saves/slot1.json
// language and gamepads (3.6)
w.ShowMessage(std::string(GT("Not enough")) + " " + GT(stat));   // GT: the text in the game's language (engine table + Game data > Translations)
if (GameLanguage() == "es") { /* ... */ }
if (Input::PadPressed(GLFW_GAMEPAD_BUTTON_X)) { /* raw buttons; buttons also press keys (Settings > Controls) */ }
glm::vec2 stick = Input::PadStick(1);                           // right stick, -1..1
// style per object and screen effects (3.7)
auto& mr = hero.Get<MeshRendererComponent>();
mr.shading = 1; mr.toonBands = 3; mr.outline = 2.5f; mr.rim = 0.4f;   // toon, ink outline (px), rim light
w.environment.styleLayers.push_back({11, 1.0f});                       // VHS over the main art style
w.environment.lut = "luts/teal-orange.png";                            // or a .cube file
w.environment.postShader = "effects/scanlines.glsl";                   // vec3 Effect(vec2 uv) - see effects/README.txt
w.hud.font = "fonts/Fredoka.ttf";
// RPG systems (3.8)
w.Equip(hero, "Iron sword"); w.Unequip(hero, "Weapon");                 // from / back to the bag
w.ApplyStatus(wolf, "Poison", hero); if (w.HasStatus(hero, "Stun")) { /* ... */ }
w.RemoveStatus(hero, "");                                              // cure everything
w.OpenCrafting("Alchemy table"); w.OpenBag();
```

New player-facing texts in the engine go through `GT("...")`; `python3 tools/make_game_lang.py` lists the ones without Spanish (add them to `tools/game_lang_es.py`).

## Where to look

- `game/` - every built-in behaviour: heroes (`Hero.cpp`), enemies and people (`AI.cpp`), items and portals (`Items.cpp`), versus fights (`Fighting.cpp`), turn-based battles (`Battle.cpp`), pixel-art characters (`HD2D.cpp`), fish (`Water.cpp`), farming (`Farming.cpp`), life sims (`LifeSim.cpp`). They are the best examples.
- `engine/include/ember/` - the engine: `Scene.h` (the level and everything you can ask it), `Components.h` (what an object can have), `Story.h` (conversations and quests), `Systems.h` (stats, items, shops, interactions, calendar), `Combat.h` (teams, resistances, abilities, levels), `AI.h` (brains, paths), `Growth.h` (growth, forms), `Renderer.h` (graphics settings), `Script.h` (behaviours).
- `tools/make_templates.py` - how the templates are built, object by object.
