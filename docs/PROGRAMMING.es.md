<p align="right"><a href="PROGRAMMING.md">English</a> | <b>Español</b></p>

# Programar en Ember

En Ember puedes hacer un juego completo **sin código**: las plantillas, la Biblioteca, las tarjetas de comportamiento, las reglas ("cuando pase esto, haz aquello"), la ventana Historia y el panel Probar cubren la mayoría de juegos. Esta guía es para cuando quieras agregar algo nuevo.

## Dos caminos: scripts Lua o comportamientos en C++

- **Scripts Lua** (nuevo en la 4.0): sin recompilar y sin compilador. Dale a un objeto el comportamiento *Script Lua*, pulsa *Script nuevo*, escribe unas líneas en cualquier editor de texto y guarda: el juego toma la versión nueva incluso mientras juegas. Ideal para puzles, palancas, escenas, jefes con fases, todo lo propio de un juego.
- **Comportamientos en C++**: tarjetas nuevas para el editor, máxima velocidad, todo el motor. Ideal para sistemas nuevos que usarán muchos juegos.

## Scripts Lua

Un script es un archivo `.lua` en la carpeta `scripts/` del juego. Puede definir cualquiera de estas funciones:

```lua
function start() end                 -- empieza el juego (y otra vez al guardar el archivo mientras juegas)
function update(dt) end              -- cada fotograma; dt = segundos desde el anterior
function touch(other) end            -- algo sólido tocó este objeto
function enter(other) end            -- algo entró en él (necesita un colisionador disparador)
function death() end                 -- su vida llegó a 0
function interact(user, action) end  -- el jugador pulsó E aquí (pon "Aviso (E)" en el comportamiento)
```

Todo lo demás pasa por la tabla `ember`. Esta es la palanca de la cripta de *The Lake That Remembers*:

```lua
local t = -1
local gate, gy
function interact(user, action)
  if t >= 0 then return end
  gate = ember.find("Iron gate")
  local _, y = ember.position(gate)
  gy, t = y, 0
  ember.sound("sounds/crypt/stone_scrape.ogg", 1, gate)   -- se oye desde donde está la reja
  ember.message("Somewhere, chains rattle. A gate is rising.", 3)
end
function update(dt)
  if t < 0 then return end
  t = t + dt
  local k = math.min(t / 3, 1)
  local x, _, z = ember.position(gate)
  ember.set_position(gate, x, gy + k * 3.2, z)
  if k >= 1 then t = -2; ember.bake_navigation() end      -- ahora los muertos pueden pasar
end
```

La lista completa (objetos, mover, teclas, objetos del inventario, estadísticas, combate, misiones, conversaciones, sonido, música, viajar a otro nivel, el clima y el aspecto del mundo) está en `assets/scripts/README.txt`, junto al editor. La carpeta `scripts/` del juego de ejemplo trae cinco más: cavar (`dig.lua`), el día y la noche del lago (`lake.lua`), el santuario y el final (`shrine.lua`), un jefe que pide ayuda a media vida (`warden.lua`) y una luz flotante (`wisp.lua`).

Los scripts no pueden abrir archivos ni ejecutar programas. Un script atascado en un bucle infinito se detiene con un error, y el editor muestra el error bajo el nombre del archivo hasta que lo vuelvas a guardar.

## El lenguaje: C++17

Ember está escrito en **C++17** con OpenGL 3.3. Tu código es un **comportamiento**: una clase pequeña de C++ que el editor muestra como una tarjeta con barras, colores y listas. Pon un archivo `.cpp` en la carpeta `game/`, vuelve a compilar (mira *Compilar desde el código* en el README) y el comportamiento aparece en *Detalles > Agregar comportamiento*.

```cpp
#include "Common.h"            // dentro de game/: Ember y ayudas útiles (PlayAnim, YawOf, Blocked...)
using namespace ember;
using namespace ember::game;

class Spinner : public Script {
public:
    void OnUpdate(float dt) override {
        Transform().rotation.y += P("speed") * dt;          // P("clave") lee un ajuste de la tarjeta
    }
};
EMBER_BEHAVIOUR(Spinner,
    BehaviourInfo("Spinner", "Movement", "Rotates forever.", "rotate")   // nombre, categoría, descripción, icono
        .Float("speed", "Speed", 90, 0, 720, "Degrees per second"))      // clave, etiqueta, valor, mínimo, máximo, ayuda
```

Los textos de la tarjeta se escriben en inglés; para que salgan en español en el editor, agrégalos a `tools/lang_es.py` y ejecuta `python3 tools/make_lang.py`.

## Qué recibe un comportamiento

| Se llama | Cuándo |
|---|---|
| `OnCreate()` | una vez, al empezar el juego (o al crearse el objeto) |
| `OnUpdate(float dt)` | en cada cuadro; `dt` son los segundos desde el cuadro anterior |
| `OnCollision(Entity other)` | chocó con algo sólido |
| `OnTrigger(Entity other)` | algo entró en su caja de activación |
| `OnDeath()` | su vida llegó a 0 |
| `OnDestroy()` | lo están quitando |

Ajustes de la tarjeta: `.Float`, `.Int`, `.Bool`, `.Text`, `.Color`, `.Choice("clave", "Etiqueta", "A|B|C", 0)`. Se leen con `P("clave")` (número), `PI` (entero), `PB` (sí / no), `PS` (texto), `PC` (color).

Dentro de un comportamiento: `entity` (este objeto), `Transform()` (posición, rotación en grados, escala), `World()` (el nivel).

## Hacer cosas

```cpp
Scene& w = World();
Entity player = w.Player();                                  // el objeto con la etiqueta "Player"
Entity door = w.FindByName("Big Door");
glm::vec3 p = player.Transform().position;

// crear y quitar objetos
Entity box = w.CreateEntity("Crate");
box.Add<MeshRendererComponent>().mesh = "Crate";
box.Transform().position = p + glm::vec3(0, 2, 0);
w.DestroyEntity(box);

// física: rayos, suelo, agua
Scene::RayHit hit;
if (w.Raycast(p + glm::vec3(0, 1, 0), {0, -1, 0}, 10.0f, hit)) { /* hit.point, hit.normal, hit.entity */ }
float ground, water;
w.TerrainHeight(p.x, p.z, ground);
w.WaterLevel(p.x, p.z, water);
if (auto* rb = box.TryGet<RigidBodyComponent>()) rb->velocity += glm::vec3(0, 8, 0);

// controles y sonido
if (Input::KeyPressed(Key::E)) Audio::Play("sounds/coin.wav", 0.8f);
if (Input::KeyDown(Key::LeftShift)) { /* corriendo */ }
glm::vec2 mouse = Input::MouseDelta();

// el juego: puntos, objetos, mensajes, vida, ganar
w.AddScore(10);
w.GiveItem("Gold key");
if (w.HasItem("Gold key")) w.ShowMessage("La puerta se abre", 2.0f);
w.Damage(player, 15.0f, entity.Transform().position);
w.SpawnEffect("Sparks", p, 1.0f);                            // Fire, Smoke, Sparks, Dust, Fireflies, Portal...
w.Shake(0.4f);
w.Win("¡Lo lograste!");                                      // o w.Lose("...")
w.game.nextScene = "levels/nivel2.scene.json";               // ir a otro nivel

// animaciones (personajes con Animator)
PlayAnim(entity, {"Run", "Walk"});                           // el primer clip que tenga el modelo
w.StartRagdoll(entity, glm::vec3(0, 3, -4));                 // cae suelto con física

// historia (la ventana Historia)
w.StartConversation("mayor_intro", entity);                  // id de la conversación, quién habla
w.StartQuest("relics");
w.AdvanceQuest("relics");                                    // siguiente paso; el último la completa
if (w.QuestStatus("relics") == 2) { /* completada */ }
w.SetFlag("met_the_mayor");
if (w.Flag("met_the_mayor")) { }

// la cámara por un momento (batallas, escenas)
w.SetCameraOverride(true, glm::vec3(0, 5, 10), glm::vec3(0, 1, 0), 45.0f);
w.SetCameraOverride(false);

// granjas y simuladores de vida (3.2): calendario, barras, barra de herramientas, acciones con tiempo, un menú de opciones
w.game.day; w.game.season;                                    // "Spring" 1..28, luego Summer, Fall, Winter
w.game.needs = {{"Hunger", 0.7f, {1, 0.6f, 0.3f}}};           // barras abajo a la izquierda, w.game.mood encima
w.game.toolbar = {"Hoe", "Watering can"}; w.game.toolSelected = 0;
w.game.actionProgress = 0.5f; w.game.actionLabel = "Cooking...";   // barra de progreso, -1 la oculta
w.game.freeMouse = true;                                      // el puntero del ratón queda libre (clic para moverse)
w.OpenChoiceMenu("General Store", {"Buy seeds", "Sell crops"}, [&](int i) { /* -1 = cerrado */ },
                 {"20 gold", "+35 gold"}, {true, true}, /*keepOpen*/ true);
w.TakeItem("Turnip seeds");                                   // los objetos se acumulan: GiveItem dos veces = 2
glm::vec3 o, d; w.ScreenRay(mouse.x, mouse.y, width, height, o, d);   // un rayo bajo el ratón

// modelos hechos con formas desde código (lo que guarda el Modelador)
ModelDesc m; ModelPart p; p.shape = ModelShape::Box; p.bevel = 0.2f; m.parts.push_back(p);
m.sculpt.push_back({{0, 0.5f, 0.5f}, 0.3f, 0.1f, 0});         // posición, radio, fuerza, 0 sacar / 1 hundir / 2 suavizar / 3 aplanar
Assets::SetModelParts("mi_caja", BuildModel(m).parts);        // luego mesh = "mi_caja"
w.environment.style = 5;                                      // estilo artístico: 5 = cel shading (ArtStyleNames())
// sistemas (3.3): estadísticas, objetos, inventarios, tiendas, interacciones, calendario
w.ChangeStat(player, "Hunger", -10);                          // cualquier estadística; "Health" y el "Money" del jugador ya existen
if (w.GetStat(player, "Energy") < 20) w.ShowMessage("So tired...", 2.0f);
ItemDef bread; bread.name = "Bread"; bread.price = 8; bread.usable = true; bread.stats = {{"Hunger", 35}};
w.itemDefs.push_back(bread);                                  // la ventana Datos del juego edita esta lista
w.GiveItemTo(player, "Bread", 2); w.UseItem(player, "Bread");
w.AddMoney(player, 50); w.OpenShop(w.FindByName("Store Counter"));   // tiene un ShopComponent
Entity bed = w.FindByName("Bed");
auto& in = bed.Add<InteractableComponent>();
InteractionDef sleep; sleep.name = "Sleep"; sleep.duration = 8; sleep.pose = 1; sleep.stats = {{"Energy", 100}};
in.actions.push_back(sleep);
std::string why;
if (w.CanInteract(player, bed, 0, &why)) w.StartInteraction(player, bed, 0);
if (w.Doing(player)) w.StopInteraction(player, false);
w.calendar.enabled = true; w.SleepUntil(6); w.SkipTime(2.0f); w.SeasonName();
// combate (3.4): equipos, tipos de daño, habilidades, experiencia, fijar objetivo
w.Hurt(target, 30, "Fire", player);                           // aplican las resistencias; la experiencia es para el atacante
if (w.Hostile(player, target)) { }                             // equipos (componente Team, si no la etiqueta Player / Enemy)
Entity foe = w.NearestHostile(turret, 25.0f);                 // el enemigo más cercano que ve
auto& ab = player.GetOrAdd<AbilitiesComponent>();
AbilityDef bolt; bolt.name = "Bolt"; bolt.kind = (int)AbilityKind::Projectile; bolt.key = "Q";
bolt.damage = 25; bolt.damageType = "Thunder"; bolt.costStat = "Mana"; bolt.cost = 10; bolt.minLevel = 2;
ab.list.push_back(bolt);
w.UseAbility(turret, 0, foe);                                 // los personajes de la computadora apuntan a un objetivo
target.GetOrAdd<ResistancesComponent>().list.push_back({"Thunder", 2.0f});   // débil al trueno
w.GiveXP(player, 50); w.LevelOf(player);                     // componente Progression: los niveles suben estadísticas
w.SetLockTarget(foe);                                         // lo que hace Tab
// IA, crecimiento, formas, guardar (3.5)
auto& br = guard.GetOrAdd<BrainComponent>();
BrainState watch; watch.name = "Watch"; watch.action = (int)BrainAction::Wander; watch.radius = 4.0f;
watch.next.push_back({(int)BrainCondition::SeesFoe, "", 0.0f, 1});        // cuando ve a un enemigo, pasa al estado 1
BrainState fight; fight.name = "Fight"; fight.action = (int)BrainAction::Fight;
fight.next.push_back({(int)BrainCondition::NoFoe, "", 4.0f, 0});         // sin enemigo por 4 s: vuelve a vigilar
br.states = {watch, fight};
w.SetBrainState(guard, "Fight");
std::vector<glm::vec3> path; w.FindPath(guard, w.Player().Transform().position, path);
w.Water(plant); w.GrowAll(1.0f); if (w.IsRipe(plant)) w.Harvest(plant, w.Player());   // componente Growth
w.ChangeForm(player, w.FindForm(player, "Beast")); w.ChangeForm(player, -1);           // componente Forms
w.SaveGame("slot1"); w.LoadGame("slot1");                                               // saves/slot1.json
// idioma y mandos (3.6)
w.ShowMessage(std::string(GT("Not enough")) + " " + GT(stat));   // GT: el texto en el idioma del juego (tabla del motor + Datos del juego > Traducciones)
if (GameLanguage() == "es") { /* ... */ }
if (Input::PadPressed(GLFW_GAMEPAD_BUTTON_X)) { /* botones crudos; los botones también pulsan teclas (Ajustes > Controles) */ }
glm::vec2 stick = Input::PadStick(1);                           // stick derecho, -1..1
// estilo por objeto y efectos de pantalla (3.7)
auto& mr = hero.Get<MeshRendererComponent>();
mr.shading = 1; mr.toonBands = 3; mr.outline = 2.5f; mr.rim = 0.4f;   // toon, contorno de tinta (px), luz de borde
w.environment.styleLayers.push_back({11, 1.0f});                       // VHS sobre el estilo artístico principal
w.environment.lut = "luts/teal-orange.png";                            // o un archivo .cube
w.environment.postShader = "effects/scanlines.glsl";                   // vec3 Effect(vec2 uv) - mira effects/README.txt
w.hud.font = "fonts/Fredoka.ttf";
// sistemas de RPG (3.8)
w.Equip(hero, "Iron sword"); w.Unequip(hero, "Weapon");                 // desde / de vuelta a la bolsa
w.ApplyStatus(wolf, "Poison", hero); if (w.HasStatus(hero, "Stun")) { /* ... */ }
w.RemoveStatus(hero, "");                                              // curar todo
w.OpenCrafting("Alchemy table"); w.OpenBag();
```

Los textos nuevos del motor que ven los jugadores pasan por `GT("...")`; `python3 tools/make_game_lang.py` lista los que no tienen español (agrégalos a `tools/game_lang_es.py`).

## Dónde mirar

- `game/`: todos los comportamientos incluidos: héroes (`Hero.cpp`), enemigos y gente (`AI.cpp`), objetos y portales (`Items.cpp`), peleas versus (`Fighting.cpp`), batallas por turnos (`Battle.cpp`), personajes en pixel art (`HD2D.cpp`), peces (`Water.cpp`), granjas (`Farming.cpp`), simuladores de vida (`LifeSim.cpp`). Son los mejores ejemplos.
- `engine/include/ember/`: el motor: `Scene.h` (el nivel y todo lo que le puedes pedir), `Components.h` (lo que puede tener un objeto), `Story.h` (conversaciones y misiones), `Systems.h` (estadísticas, objetos, tiendas, interacciones, calendario), `Combat.h` (equipos, resistencias, habilidades, niveles), `AI.h` (cerebros, caminos), `Growth.h` (crecimiento, formas), `Renderer.h` (opciones gráficas), `Script.h` (comportamientos).
- `tools/make_templates.py`: cómo se construyen las plantillas, objeto por objeto.
