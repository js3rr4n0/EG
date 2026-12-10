<p align="right"><a href="README.md">English</a> | <b>Español</b></p>

# Ember Engine

Un motor de videojuegos 2D + 3D ligero con editor visual, escrito en C++17 y OpenGL 3.3.
Sigue el flujo de trabajo clásico estilo Unreal (viewport, jerarquía, panel de detalles, explorador de contenido, jugar en el editor) y suma un renderizador HDR moderno, animación esquelética, importación glTF/FBX y un mundo procedural infinito, sin dejar de funcionar en equipos con **1 GB de RAM** y gráficos integrados gracias a los presets de calidad.

![Demo The Lost Sanctuary](docs/sanctuary-hud.jpg)

| Reflejos en el agua | Millones de hojas de césped |
|---|---|
| ![Estanque](docs/sanctuary-pond.jpg) | ![Césped](docs/sanctuary-grass.jpg) |

| Cinemática de introducción (letterbox + profundidad de campo) | Jugabilidad |
|---|---|
| ![Cinemática](docs/cinematic.jpg) | ![Jugabilidad](docs/gameplay.jpg) |

![Editor con el panel de Cinemáticas](docs/editor-cinematics.jpg)

## Características

**Renderizado**
- Renderizador forward HDR con materiales PBR (metal/rugosidad, normal maps, mapas ORM, emisivos)
- Sombras en cascada (1-4 cascadas, PCF suave), luces puntuales, cielo procedural con nubes
- Niebla por altura con dispersión del sol, rayos de luz (god rays), bloom, tonemapping ACES, corrección de color, viñeta
- Agua con reflejos en espacio de pantalla, refracción, absorción por profundidad y olas animadas
- Decals proyectados (musgo, hojas caídas, charcos mojados)
- Texturizado triplanar "en espacio del mundo" y musgo automático en caras superiores: sin estiramiento en bloques escalados
- Instancing automático (mallas y materiales iguales se dibujan en una sola llamada) y frustum culling
- Trazado de rayos en pantalla: iluminación global de un rebote (SSGI), reflejos en superficies brillantes, sombras de contacto
- Oclusión ambiental (SSAO), profundidad de campo bokeh (planos cercano/lejano, enfoque automático suave), desenfoque de movimiento, grano de película, aberración cromática
- Antialiasing temporal (TAA) con reescalado temporal: renderiza al 50-75 % y TAA reconstruye el detalle; es la forma principal de ganar FPS en GPUs integradas
- Escala de resolución 25-200 % con reescalado bilineal, con nitidez (estilo FSR, contrast-adaptive sharpening) o nearest; FXAA
- Partículas: fuego, humo, polvo, chispas, salpicaduras, luciérnagas, hojas que caen, lluvia, niebla (suaves, iluminadas o aditivas)
- Presets de calidad: Bajo (1 GB / GPU integrada), Medio, Alto, Ultra, y cada opción por separado
- Renderizador de sprites 2D por lotes para juegos pixel art

**Menú de opciones integrado en el motor**: todo juego hecho con Ember lo trae (Esc en la demo, panel *Graphics* en el editor):
- Pantalla: ventana / pantalla completa sin bordes / exclusiva, resolución, frecuencia, VSync, límite de FPS, campo de visión, brillo
- Presets de calidad con recomendación según tu GPU, escala de renderizado 25-200 % (supermuestreo por encima de 100 %), TAA / FXAA, filtrado de texturas
- Todas las opciones de iluminación, trazado de rayos, efectos y detalle del mundo, con descripción al pasar el ratón
- Pestaña de rendimiento y overlay con `F3` que muestra el tiempo de GPU de cada pase, para ver exactamente qué cuesta FPS

**Animación e importación**
- glTF 2.0 (`.gltf` / `.glb`), la exportación estándar de Blender
- FBX (`.fbx`): personajes y animaciones de Mixamo, Maya, 3ds Max, Blender
- Mallas estáticas OBJ
- Animación esquelética con transiciones suaves, velocidad, bucle y eliminación de root motion ("en el sitio")
- Visor de animaciones en el editor: lista de clips, reproducir/pausar, línea de tiempo, velocidad, vista previa mientras editas

**Mundo procedural**
- Terreno infinito por bloques generado en un hilo aparte, 3 niveles de detalle con faldones
- Mezcla de texturas por pendiente/altura/ruido (césped, tierra, roca, musgo)
- Césped en GPU: de cientos de miles a millones de hojas movidas por el viento, anillos de LOD, con sombras
- Árboles de jungla procedurales (raíces tabulares, ramas, copas de hojas, 3 LODs), arbustos, helechos, lianas colgantes, rocas
- Distribución automática de vegetación y rocas, zonas aplanadas para construcciones y estanques
- Arquitectura procedural: arcos y escaleras

**Jugabilidad**
- Entidad-Componente-Sistema ([EnTT](https://github.com/skypjack/entt)), escenas en JSON
- Física: cajas orientadas (SAT) y esferas, cuerpos dinámicos/estáticos/cinemáticos, triggers, colisión con el terreno, subida automática de escalones, objetos que ruedan, se asientan y se duermen
- Física de agua: flotación (las cajas flotan, las piedras se hunden), resistencia del agua, salpicaduras; el jugador nada
- El césped reacciona al jugador y a los objetos en movimiento (se aparta a su paso)
- Destrucción: marca cualquier bloque como *Destructible* y se rompe en escombros y fragmentos con polvo, sonido y temblor de cámara, por script, al pulsar `E` o por un impacto fuerte
- Controlador de personaje con coyote time, buffer de salto, control en el aire, polvo al aterrizar, natación y animaciones Idle/Walk/Run/Jump/Fall/Land/Swim/Strike
- Scripts en C++ y comportamientos listos: controlador en tercera persona, cámara orbital, fauna que deambula, coleccionables, triggers de misión, luces parpadeantes, controlador de plataformas 2D
- HUD en el juego (título y objetivo de la misión, brújula) y menú de pausa con opciones gráficas guardadas en `settings.json`
- Audio (WAV / MP3 / OGG / FLAC)

**Editor**
- Paneles acoplables: Viewport, Jerarquía, Inspector, Mundo, Gráficos, Contenido, Consola, Animación, Estadísticas
- Gizmos (mover/rotar/escalar con ajuste), selección con clic, enfocar, deshacer/rehacer, duplicar
- Arrastra un `.glb` / `.fbx` del explorador de contenido al viewport para colocarlo (escala automática y Animator incluido)
- Menú Create con Terreno, Agua, Árboles, Rocas, Helechos, Lianas, Arcos, Escaleras, Decals, Luces...
- Play/Pausa/Stop dentro del editor
- **Cinemáticas**: crea secuencias de cámara volando con la cámara del viewport y pulsando *Add Key*; línea de tiempo, campo de visión y profundidad de campo por clave, letterbox, subtítulos, reproducir al iniciar
- **Grabar video**: renderiza una cinemática a MP4 en 720p-4K, a 30 o 60 fps, sin depender de los FPS reales de tu PC. Usa ffmpeg si está instalado; si no, guarda una secuencia de JPG

## La demo: "The Lost Sanctuary"

El patio de un templo cubierto por la jungla: un explorador animado en tercera persona, un estanque con reflejos, arcadas y ruinas con musgo, braseros, un zorro que deambula, jungla procedural alrededor y cinco reliquias para recoger.

Empieza con una cinemática de sobrevuelo que se puede saltar. Los muros que se desmoronan y una columna agrietada se pueden romper, hay cajas que flotan en el estanque, los braseros tienen fuego y humo, y luciérnagas y hojas cruzan el claro.

Controles: `WASD` moverse · `Shift` correr · `Espacio` saltar / nadar hacia arriba / saltar la intro · `E` romper · ratón para mirar · rueda para zoom · `Esc` menú y opciones gráficas · `F11` pantalla completa · `F3` FPS + nombre de la GPU · `F9` grabar video · `F12` captura de pantalla.

### Portátiles con dos GPUs
Los ejecutables le piden a Windows la GPU dedicada NVIDIA/AMD (`NvOptimusEnablement` / `AmdPowerXpressRequestHighPerformance`). Pulsa `F3` para ver qué GPU se usa. Si sigue mostrando la integrada, ve a *Configuración de Windows → Sistema → Pantalla → Gráficos*, agrega el `.exe` y elige *Alto rendimiento*.

### ¿Por qué no DLSS?
DLSS necesita el SDK de NVIDIA, que solo funciona con DirectX 11/12 y Vulkan en tarjetas RTX; Ember usa OpenGL para funcionar en cualquier GPU, incluidas las integradas. El TAA de Ember hace un trabajo parecido en todas las GPUs: activa *Temporal AA* y baja la *Escala de renderizado* a 0,6-0,75.

## Requisitos

| | Mínimo (preset Bajo) | Recomendado (Alto/Ultra) |
|---|---|---|
| RAM | 1 GB | 4 GB |
| GPU | OpenGL 3.3 (Intel HD 4000 o más nueva) | Cualquier GPU dedicada de los últimos ~8 años |
| SO | Windows 10/11, Linux, macOS 10.13+ | |

El núcleo del motor usa unos pocos MB; la mayor parte de la memoria se va en texturas, el mundo procedural y el driver gráfico.

## Descarga (Windows)

Descarga la última release, descomprímela y abre **Lost Sanctuary.exe** (la demo) o **Ember Editor.exe**. Windows puede mostrar "Windows protegió tu PC" con programas sin firmar: haz clic en *Más información → Ejecutar de todas formas*.

## Compilar desde el código

```bash
git clone https://github.com/js3rr4n0/EG.git
cd EG
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release -j
```

En Linux se necesitan `libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl-dev`. En Windows puedes abrir la carpeta en Visual Studio. Los binarios de Windows también se pueden compilar desde Linux con `-DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64.cmake`.

```bash
./build/ember_player                                   # The Lost Sanctuary
./build/ember_player scenes/demo2d.scene.json          # demo de plataformas 2D
./build/ember_editor                                   # editor
ctest --test-dir build                                 # pruebas del motor sin ventana
```

## Importar desde Blender y Mixamo

- **Blender**: *File → Export → glTF 2.0 (.glb)*. Pon el archivo en `assets/models/` y arrástralo al viewport.
- **Mixamo**: descarga personajes/animaciones como *FBX Binary* y ponlos en `assets/models/`. Ember convierte unidades (cm → m) y ejes automáticamente. Marca *In Place* en el Animator para que el personaje no se desplace solo.
- Los nombres de los clips se buscan sin distinguir mayúsculas y por coincidencia parcial: un script que pide `"Walk"` encuentra `"mixamo.com|Walking"`.

## Programar la jugabilidad

Cualquier `.cpp` en `game/` se compila automáticamente; cada `EMBER_SCRIPT` aparece en el menú *Script* del Inspector.

```cpp
#include <ember/Ember.h>
using namespace ember;

class Torch : public Script {
public:
    void OnTrigger(Entity other) override {
        if (other.Get<TagComponent>().tag == "Player") {
            Get<PointLightComponent>().intensity = 4.0f;
            World().hudObjective = "El camino está iluminado";
        }
    }
};
EMBER_SCRIPT(Torch)
```

## Estructura del proyecto

```
engine/   render, shaders, escena ECS, física, terreno, mallas procedurales, importación, animación, audio
editor/   editor visual (Dear ImGui + ImGuizmo)
player/   runtime del juego con HUD y menú de opciones
game/     scripts de jugabilidad (aventura + plataformas)
assets/   escenas, texturas, modelos, sonidos, fuentes
tools/    generadores de cada textura, modelo y escena procedural de las demos
tests/    pruebas del motor sin ventana
```

## Créditos

Hecho con [GLFW](https://www.glfw.org), [glad](https://github.com/Dav1dde/glad), [GLM](https://github.com/g-truc/glm), [EnTT](https://github.com/skypjack/entt), [Dear ImGui](https://github.com/ocornut/imgui), [ImGuizmo](https://github.com/CedricGuillemet/ImGuizmo), [cgltf](https://github.com/jkuhlmann/cgltf), [ufbx](https://github.com/ufbx/ufbx), [miniaudio](https://miniaud.io), [stb](https://github.com/nothings/stb), [nlohmann/json](https://github.com/nlohmann/json).
Fuentes: Roboto y Montserrat (SIL Open Font License). Modelo del zorro: ver `assets/models/CREDITS.txt`.

## Licencia

MIT - ver [LICENSE](LICENSE).
