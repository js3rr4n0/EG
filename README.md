<p align="right"><b>English</b> | <a href="README.es.md">Español</a></p>

# Ember Engine

A lightweight 2D + 3D game engine with a visual editor, written in C++17 and OpenGL 3.3.
It follows the classic Unreal Engine 3 layout (world viewport, scene outliner, property inspector, content browser, play-in-editor) but stays small enough to run comfortably on machines with **1 GB of RAM** and integrated graphics.

![Ember editor, 3D scene](docs/editor-3d.png)

| 2D editing | 3D demo running |
|---|---|
| ![2D editor](docs/editor-2d.png) | ![3D game](docs/game-3d.png) |

## Features

**Runtime**
- Forward renderer: Blinn-Phong lighting, directional sun with soft shadow maps (PCF), up to 8 point lights, procedural sky, fog, textures with tiling, emissive and unlit materials
- Batched 2D sprite renderer (thousands of sprites in a single draw call), pixel-art filtering, sprite-sheet UV rects, draw order
- Primitive meshes (cube, sphere, cylinder, plane, quad) and a Wavefront `.obj` loader
- Entity-Component-System built on [EnTT](https://github.com/skypjack/entt)
- Physics: static / dynamic / kinematic bodies, box and sphere colliders, triggers, gravity, bounciness, friction, 2D lock, fixed 60 Hz step
- Native C++ scripting with `OnCreate`, `OnUpdate`, `OnCollision` and `OnTrigger` callbacks
- Audio (WAV / MP3 / OGG / FLAC) through miniaudio
- Human-readable JSON scene files

**Editor**
- Dockable layout: Viewport, Hierarchy, Inspector, World settings, Content browser, Console, Stats
- Move / rotate / scale gizmos with snapping (hold Ctrl), click-to-select, focus on selection
- Fly camera for 3D, pan / zoom camera for 2D, toggle with one click
- Play / Pause / Stop inside the editor; the scene is restored when you stop
- Undo / redo for every edit, duplicate, delete, add / remove components
- Drag textures and sounds from the Content browser onto Inspector fields
- Live stats: FPS, draw calls, triangles, sprites and RAM against a 1 GB budget

## Requirements

| | Minimum |
|---|---|
| RAM | 1 GB (the engine core uses ~5 MB; the editor typically 100–160 MB including the graphics driver) |
| GPU | Any GPU with OpenGL 3.3 (Intel HD 2000+, GeForce 8 series+, Radeon HD 2000+) |
| OS | Windows 10/11, Linux, macOS 10.13+ |
| Build tools | CMake 3.20+, a C++17 compiler (MSVC 2019+, GCC 9+, Clang 10+), Git |

All third-party libraries are downloaded automatically by CMake at configure time.

## Building

```bash
git clone https://github.com/js3rr4n0/ember-engine.git
cd ember-engine
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release -j
```

On Linux, install the windowing headers first:

```bash
sudo apt install build-essential cmake git libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl-dev
```

On Windows you can also open the folder directly in Visual Studio (File → Open → Folder) and pick `ember_editor` as the startup item.

### Running

```bash
./build/ember_editor                                 # opens the 3D demo
./build/ember_editor scenes/demo2d.scene.json        # opens the 2D demo
./build/ember_player scenes/demo3d.scene.json        # runs a scene as a standalone game
ctest --test-dir build                               # headless engine tests
```

On Windows the executables are in `build\Release\`.

## Editor controls

| Action | Input |
|---|---|
| Fly (3D) | Hold right mouse + `W A S D`, `Q`/`E` down/up, `Shift` faster |
| Pan / zoom | Middle mouse drag / mouse wheel (right drag also pans in 2D) |
| Select | Left click in the viewport or the Hierarchy |
| Move / rotate / scale | `W` / `E` / `R` (hold `Ctrl` to snap) |
| Focus selection | `F` or double-click in the Hierarchy |
| Duplicate / delete | `Ctrl+D` / `Del` |
| Undo / redo | `Ctrl+Z` / `Ctrl+Y` |
| Save / open | `Ctrl+S` / `Ctrl+O` |
| Play / stop | `Ctrl+P` or the toolbar button |
| Help | `F1` |

**Demo games:** in the 3D demo, move with `WASD`, jump with `Space`, push the crates and collect every coin. In the 2D demo, run with `A`/`D` and jump with `Space`.

## Making a game

1. **Build the level** in the editor: *Create* menu → cubes, sprites, lights, cameras. Add a *Rigid Body* and a *Collider* to anything that should collide.
2. **Write behaviour** as a C++ class in `game/` (any `.cpp` there is compiled automatically):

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

3. Rebuild. `Enemy` now appears in the Inspector's *Script* dropdown. Attach it, press **Play**.
4. Ship it: copy `ember_player` together with the `assets/` folder and launch it with your scene path.

## Project layout

```
engine/      Engine library (renderer, ECS scene, physics, audio, input, serialization)
editor/      Visual editor (Dear ImGui + ImGuizmo)
player/      Standalone runtime that plays a scene file
game/        Your gameplay scripts (demo scripts included)
assets/      Scenes, textures, sounds, models
tests/       Headless engine tests
tools/       Scripts that generate the demo art, sounds and scenes
```

## Roadmap

- Parent / child transforms
- Skeletal animation and glTF import
- Sprite animation clips and tilemap painting
- Lua scripting with hot reload
- Particle systems
- One-click export of a game folder

## Built with

[GLFW](https://www.glfw.org) · [glad](https://github.com/Dav1dde/glad) · [GLM](https://github.com/g-truc/glm) · [EnTT](https://github.com/skypjack/entt) · [Dear ImGui](https://github.com/ocornut/imgui) · [ImGuizmo](https://github.com/CedricGuillemet/ImGuizmo) · [miniaudio](https://miniaud.io) · [stb_image](https://github.com/nothings/stb) · [nlohmann/json](https://github.com/nlohmann/json)

## License

MIT — see [LICENSE](LICENSE).
