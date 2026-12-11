<p align="right"><b>English</b> | <a href="PROGRAMMING.es.md">Español</a></p>

# Programming in Ember

You can make a whole game in Ember **without code**: templates, the Library, behaviour cards, rules ("when this happens, do that"), the Story window and the Test panel cover most games. This guide is for when you want to add something new.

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
```

## Where to look

- `game/` - every built-in behaviour: heroes (`Hero.cpp`), enemies and people (`AI.cpp`), items and portals (`Items.cpp`), versus fights (`Fighting.cpp`), turn-based battles (`Battle.cpp`), pixel-art characters (`HD2D.cpp`), fish (`Water.cpp`). They are the best examples.
- `engine/include/ember/` - the engine: `Scene.h` (the level and everything you can ask it), `Components.h` (what an object can have), `Story.h` (conversations and quests), `Renderer.h` (graphics settings), `Script.h` (behaviours).
- `tools/make_templates.py` - how the templates are built, object by object.
