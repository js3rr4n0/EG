# Arena del Ronin: notas de trabajo

Nivel de prueba infinito (modo horda) para estresar Ember 4.0 con los mechas de Blender. Este archivo es el mapa del motor (PUNTO 0), el registro de lo que se hizo en cada punto y lo que falta, para retomar en otra sesión.

## Estado

| Punto | Estado | Notas |
|---|---|---|
| 0 Mapa del motor | Hecho | tabla de abajo |
| 1 Lua: shake, hitstop, time_scale, set_max_health | Hecho | + `ember.ability(o, "Nombre", objetivo, ángulo)`; prueba 26b en `tests/engine_tests.cpp` |
| Modelos | Copiados | `models/` (10 .glb). **Sin animaciones**: el script de Blender exporta con `export_animations=False` |
| Animaciones | En curso | ver «Animaciones: cómo se hacen» abajo |
| 2 Arena + Ronin | Pendiente | generador `tools/make_arena.py` |
| 3 Enemigos + director | Pendiente | `scripts/horde.lua` |
| 4 Élites y jefes | Pendiente | `scripts/boss_*.lua` |
| 5 Combate del Ronin y efectos | Pendiente | `scripts/ronin_fx.lua`, looks toon |
| 6 Depuración y estrés | Pendiente | `scripts/debug.lua`; medir en la PC de Julio (aquí solo hay OpenGL por software) |
| 7 Modelos en plantillas | Pendiente | se hace junto con 2-4 porque los .glb ya están |

## PUNTO 0: lo que pide el diseño y dónde está en el motor

| Necesidad | Archivo y función | Estado |
|---|---|---|
| Mecha jugable (correr, saltar, planear, combo de 3, bloqueo, esquiva C) | `game/Hero.cpp`, `ThirdPersonCharacter`: combo `Attack1-3` (el 3.º ×1,8, ventana 0,45 s), clic derecho bloquea (`damageScale` 0,2), `canGlide` | Existe. El combo de la clase solo funciona **sin arma equipada** (`hasWeapon`); la katana va como objeto pegado, no como objeto del inventario |
| Dash y especial | `AbilityDef` kind `Dash` / `Area` (`engine/include/ember/Systems.h`), tecla, costo, cooldown, `hitDelay` | Existe |
| Oleadas | `Spawner` (`game/Items.cpp`) y Lua `ember.copy`, `ember.enable`, `ember.brain` | Existe |
| IA | `BrainComponent` (`engine/include/ember/AI.h`): Fight, Chase, KeepAway, Flee; reglas SeesFoe, HealthBelow, GetsHit, InStateFor, Chance | Existe |
| Ataques a pedido desde Lua | `Scene::UseAbilityToward` | **Faltaba en Lua**: se añadió `ember.ability` (ignora el cooldown; el script decide) |
| Proyectiles | `AbilityKind::Projectile` | Existe; no persiguen ni rebotan |
| Fases de jefe | Lua `update()` + `ember.health()` (como `warden.lua`) | Existe |
| Élites | estados `Strength`, `Haste`, `Shield`, `Regeneration`, `Weakness`, `Stun` (`engine/src/RPG.cpp`) | Existe |
| Vida por oleada | `ember.set_stat(o, "Health", n)` no sube la vida máxima (`Scene::SetStat` → `ChangeStat`) | **Faltaba**: `ember.set_max_health(o, n, llenar)` |
| Barra de jefe | HUD designer: elemento con `showIf` (flag) (`Scene.h`, `HudElement::showIf`) + stat «Jefe» del jugador | Existe (verificar en el punto 4) |
| Temblor de cámara | `Scene::Shake` | **Faltaba en Lua**: `ember.shake(cantidad)` |
| Hit-stop y cámara lenta | `Scene::timeScale` (lo usa `Fighting.cpp`) | **Faltaba en Lua**: `ember.hitstop(s, escala)`, `ember.time_scale(escala, s)`. Usan `Scene::HoldTime`, que cuenta tiempo real y termina solo; con el juego en pausa espera |
| Estela de katana | no hay sistema de estelas | Aproximación: `ParticleEmitter` preset `Sparks` pegado al hueso de la punta |
| Parry | no existe | Aproximación en Lua (`ronin_fx.lua`); uno real pide C++ en `Hero.cpp` |
| Esquiva invulnerable | la esquiva no quita daño | Falta; anotado |
| Aviso en el suelo | objeto plantilla (disco emisivo) copiado con `ember.copy` | Existe |
| Estilo toon por objeto | `MeshRendererComponent`: `shading` 1, `toonBands`, `rim`, `rimColor`, `outline` (px a 1080p), `outlineColor` | Existe |
| Antorchas | partícula `Fire` + `pointLight` + comportamiento `Flicker` (`game/Items.cpp`) | Existe |
| Pilares que se rompen | `DestructibleComponent` | Existe |
| Orbe de vida | comportamiento `Health pickup` (`game/Items.cpp`) | Existe |
| Partículas | presets: Dust, Smoke, Fire, Big Fire, Embers, Sparks, Splash, Mist, Debris Dust, Portal… (`engine/src/Effects.cpp`) | Existe |
| Posproceso en vivo | `ember.set_env`: bloom, godRays, vignette, exposure, saturation, contrast, fogDensity, volumetric | Existe |
| Modelos | glTF 2.0 / FBX, hasta 96 huesos por malla | Existe |
| Depuración | panel Stats, Test panel (God mode, Game speed, Simular PC débil), Console | Existe |

## Modelos recibidos (19 dic 2026)

| Archivo | Triángulos | Huesos | Alto | Notas |
|---|---|---|---|---|
| `models/ronin/ronin.glb` | 21 361 | 57 | 2,03 m | `hand.R`; dedos; `saya.001` |
| `models/bosses/shogun_sombra.glb` | 21 364 | 57 | 1,96 m | mismo esqueleto que el Ronin |
| `models/weapons/katana_ronin.glb`, `katana_shogun.glb` | 3 182 | — | — | malla en el espacio de `hand.R`; tiene un vacío `katana_tip` |
| `models/enemies/ashigaru_bot.glb` | 6 340 | 35 | 2,43 m (con yari) | |
| `models/enemies/kunai_dron.glb` | 2 938 | 7 | flota 1,07–1,91 m | ya viene desplazado hacia arriba |
| `models/enemies/ozutsu.glb` | 3 458 | 15 | 1,42 m | cuatro patas, `turret`, `barrel` |
| `models/enemies/oni_pesado.glb` | 8 454 | 40 | 2,62 m | `kanabo.001` |
| `models/bosses/kitsune_mk2.glb` | 8 656 | 65 | 2,3 m | 5 colas de 6 huesos |
| `models/bosses/gashadokuro_03.glb` | 7 090 | 63 | 6,24 m | ya mide 6 m: escala 1, no 2,5 |

Ninguno trae animaciones. Los nombres de clip de la biblia se dejan en `Animator > Clip names`, para que funcionen en cuanto lleguen los .glb animados.

## Animaciones: cómo se hacen

Julio pidió no generar animaciones por código. Se usan clips de **Mixamo** puestos sobre cada esqueleto en su Blender:

1. **Bajar de Mixamo** (Chrome de Julio, sesión de Adobe abierta). Desde la consola de la página, la API de Mixamo (`/api/v1/products`, `/api/v1/animations/export`, `/api/v1/characters/<id>/monitor`) exporta cada clip «Without Skin», FBX, 30 fps; caminar y correr «In Place». Hay que usar el personaje **Y Bot** (`4f5d21e1-4ccc-41f1-b35b-fb2547bd8493`), porque el personaje principal de Julio (Mascot_UE5) tiene su propio esqueleto sin nombres `mixamorig:`.
   - Chrome pide «Guardar como» en cada descarga, así que el archivo no se descarga desde Chrome. La página manda la URL firmada a un receptor que corre en el Blender abierto de Julio (`127.0.0.1:8765`, hilo en `bpy.app.driver_namespace["mx_server"]`), y ese receptor guarda `C:\Users\PC\Pictures\Test\mixamo\<Nombre>.fbx`. Chrome tiene que permitir **Acceso a la red local** para mixamo.com.
   - Lista de clips: las tablas `CLIPS` de `tools/mixamo_retarget.py` (38 animaciones distintas; las de `IN_PLACE` van «In Place»).
2. **Retarget**: `tools/mixamo_retarget.py` se copia a `Pictures\Test` y se corre en un Blender **aparte**: `subprocess.Popen([bpy.app.binary_path, "--background", "--factory-startup", "--python", "Pictures\\Test\\run_test.py"])`. Así no se toca el archivo abierto de Julio (`Documents\Samurai_Mech_v8.blend`). Lee los .glb de `Documents\Ember_Export`, escribe `Pictures\Test\animated\<carpeta>\<modelo>.glb` (una pista NLA por clip) y su registro en `Pictures\Test\retarget_log.txt`.
3. **Traer** los .glb con `device_stage_files` y copiarlos a `samples/Arena del Ronin/models/`.

Prueba hecha: con el personaje de Julio, el Idle salió casi sin movimiento, porque los huesos no se emparejaron (Pelvis/Spine_01… no son `mixamorig`). Por eso se cambió a Y Bot.

Kunai-dron y Ozutsu no son humanoides: no hay clips de Mixamo para ellos. Por ahora el dron puede girar los rotores con Lua (`ember.rotate`) y el Ozutsu queda quieto.

La katana (`models/weapons/katana_ronin.glb`) va pegada al hueso `hand.R` con `attach`, rotación 0 (probado en el motor: la hoja sale de la mano). El .glb de la katana también trae la vaina; ocúltala con *Parts* si estorba.
