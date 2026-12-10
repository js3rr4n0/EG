<p align="right"><a href="README.md">English</a> | <b>Español</b></p>

# Ember Engine

Un motor de videojuegos 2D + 3D ligero con editor visual, escrito en C++17 y OpenGL 3.3.
Sigue la distribución clásica de Unreal Engine 3 (viewport del mundo, jerarquía de la escena, inspector de propiedades, explorador de contenido, jugar dentro del editor), pero es lo bastante pequeño para funcionar con comodidad en equipos con **1 GB de RAM** y gráficos integrados.

![Editor de Ember, escena 3D](docs/editor-3d.png)

| Edición 2D | Demo 3D en ejecución |
|---|---|
| ![Editor 2D](docs/editor-2d.png) | ![Juego 3D](docs/game-3d.png) |

## Características

**Runtime**
- Renderizador forward: iluminación Blinn-Phong, sol direccional con sombras suaves (PCF), hasta 8 luces puntuales, cielo procedural, niebla, texturas con repetición, materiales emisivos y sin iluminación
- Renderizador de sprites 2D por lotes (miles de sprites en una sola llamada de dibujo), filtrado pixel art, recortes UV para sprite sheets, orden de dibujo
- Mallas primitivas (cubo, esfera, cilindro, plano, quad) y cargador de `.obj`
- Sistema Entidad-Componente basado en [EnTT](https://github.com/skypjack/entt)
- Física: cuerpos estáticos / dinámicos / cinemáticos, colisionadores de caja y esfera, triggers, gravedad, rebote, fricción, bloqueo 2D, paso fijo a 60 Hz
- Scripts nativos en C++ con `OnCreate`, `OnUpdate`, `OnCollision` y `OnTrigger`
- Audio (WAV / MP3 / OGG / FLAC) con miniaudio
- Escenas en JSON legible

**Editor**
- Paneles acoplables: Viewport, Jerarquía, Inspector, Mundo, Contenido, Consola, Estadísticas
- Gizmos para mover / rotar / escalar con ajuste a cuadrícula (mantén Ctrl), selección con clic, enfocar la selección
- Cámara libre para 3D y cámara de paneo / zoom para 2D, con cambio en un clic
- Play / Pausa / Stop dentro del editor; la escena se restaura al detener
- Deshacer / rehacer en cada cambio, duplicar, borrar, agregar / quitar componentes
- Arrastrar texturas y sonidos del explorador de contenido a los campos del Inspector
- Estadísticas en vivo: FPS, llamadas de dibujo, triángulos, sprites y RAM frente a un presupuesto de 1 GB

## Requisitos

| | Mínimo |
|---|---|
| RAM | 1 GB (el núcleo del motor usa ~5 MB; el editor suele usar 100–160 MB contando el driver gráfico) |
| GPU | Cualquier GPU con OpenGL 3.3 (Intel HD 2000+, GeForce serie 8+, Radeon HD 2000+) |
| SO | Windows 10/11, Linux, macOS 10.13+ |
| Herramientas | CMake 3.20+, compilador C++17 (MSVC 2019+, GCC 9+, Clang 10+), Git |

CMake descarga automáticamente todas las bibliotecas externas al configurar el proyecto.

## Compilar

```bash
git clone https://github.com/js3rr4n0/ember-engine.git
cd ember-engine
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release -j
```

En Linux, instala primero las cabeceras de ventanas:

```bash
sudo apt install build-essential cmake git libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl-dev
```

En Windows también puedes abrir la carpeta directamente en Visual Studio (Archivo → Abrir → Carpeta) y elegir `ember_editor` como elemento de inicio.

### Ejecutar

```bash
./build/ember_editor                                 # abre la demo 3D
./build/ember_editor scenes/demo2d.scene.json        # abre la demo 2D
./build/ember_player scenes/demo3d.scene.json        # ejecuta una escena como juego independiente
ctest --test-dir build                               # pruebas del motor sin ventana
```

En Windows los ejecutables quedan en `build\Release\`.

## Controles del editor

| Acción | Entrada |
|---|---|
| Volar (3D) | Mantén clic derecho + `W A S D`, `Q`/`E` bajar/subir, `Shift` más rápido |
| Paneo / zoom | Arrastrar con clic central / rueda del ratón (en 2D también con clic derecho) |
| Seleccionar | Clic izquierdo en el viewport o en la Jerarquía |
| Mover / rotar / escalar | `W` / `E` / `R` (mantén `Ctrl` para ajustar) |
| Enfocar selección | `F` o doble clic en la Jerarquía |
| Duplicar / borrar | `Ctrl+D` / `Supr` |
| Deshacer / rehacer | `Ctrl+Z` / `Ctrl+Y` |
| Guardar / abrir | `Ctrl+S` / `Ctrl+O` |
| Jugar / detener | `Ctrl+P` o el botón de la barra |
| Ayuda | `F1` |

**Juegos de demostración:** en la demo 3D muévete con `WASD`, salta con `Espacio`, empuja las cajas y recoge todas las monedas. En la demo 2D corre con `A`/`D` y salta con `Espacio`.

## Crear un juego

1. **Arma el nivel** en el editor: menú *Create* → cubos, sprites, luces, cámaras. Agrega un *Rigid Body* y un *Collider* a todo lo que deba chocar.
2. **Escribe el comportamiento** como una clase C++ en `game/` (cualquier `.cpp` ahí se compila automáticamente):

```cpp
#include <ember/Ember.h>
using namespace ember;

class Enemy : public Script {
public:
    float speed = 3.0f;
    void OnUpdate(float dt) override {
        Entity player = World().FindByName("Player");
        if (!player) return;
        glm::vec3 dir = player.Transform().position - Transform().position;
        Transform().position += glm::normalize(dir) * speed * dt;
    }
    void OnCollision(Entity other) override {
        if (other.Get<TagComponent>().tag == "Player") Audio::Play("sounds/jump.wav");
    }
};
EMBER_SCRIPT(Enemy)
```

3. Vuelve a compilar. `Enemy` aparece en el menú *Script* del Inspector. Asígnalo y presiona **Play**.
4. Distribúyelo: copia `ember_player` junto con la carpeta `assets/` y ejecútalo con la ruta de tu escena.

## Estructura del proyecto

```
engine/      Biblioteca del motor (render, escena ECS, física, audio, entrada, serialización)
editor/      Editor visual (Dear ImGui + ImGuizmo)
player/      Runtime independiente que ejecuta un archivo de escena
game/        Tus scripts de juego (incluye los de las demos)
assets/      Escenas, texturas, sonidos, modelos
tests/       Pruebas del motor sin ventana
tools/       Scripts que generan el arte, sonidos y escenas de las demos
```

## Hoja de ruta

- Jerarquía padre / hijo
- Animación esquelética e importación glTF
- Animaciones de sprites y pintado de tilemaps
- Scripts en Lua con recarga en caliente
- Sistemas de partículas
- Exportar la carpeta del juego en un clic

## Hecho con

[GLFW](https://www.glfw.org) · [glad](https://github.com/Dav1dde/glad) · [GLM](https://github.com/g-truc/glm) · [EnTT](https://github.com/skypjack/entt) · [Dear ImGui](https://github.com/ocornut/imgui) · [ImGuizmo](https://github.com/CedricGuillemet/ImGuizmo) · [miniaudio](https://miniaud.io) · [stb_image](https://github.com/nothings/stb) · [nlohmann/json](https://github.com/nlohmann/json)

## Licencia

MIT — ver [LICENSE](LICENSE).
