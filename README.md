<p align="right"><b>English</b> | <a href="README.es.md">Español</a></p>

# Ember Engine

A lightweight 2D + 3D game engine with a visual editor, written in C++17 and OpenGL 3.3.
It follows the classic Unreal-style workflow (viewport, outliner, details panel, content browser, play-in-editor) and adds a modern HDR renderer, skeletal animation, glTF/FBX import and an infinite procedural world - while still scaling down to machines with **1 GB of RAM** and integrated graphics through quality presets.

![The Lost Sanctuary demo](docs/sanctuary-hud.jpg)

| Water reflections | Millions of grass blades |
|---|---|
| ![Pond](docs/sanctuary-pond.jpg) | ![Grass](docs/sanctuary-grass.jpg) |

| Intro cinematic (letterbox + depth of field) | Gameplay |
|---|---|
| ![Cinematic](docs/cinematic.jpg) | ![Gameplay](docs/gameplay.jpg) |

![Editor with the Cinematics panel](docs/editor-cinematics.jpg)

## Features

**Rendering**
- HDR forward renderer with PBR materials (metal/roughness, normal maps, ORM maps, emissive)
- Cascaded shadow maps (1-4 cascades, soft PCF), point lights, procedural sky with clouds
- Height fog with sun scattering, light shafts (god rays), bloom, ACES tonemapping, colour grading, vignette
- Water with screen-space reflections, refraction, depth absorption and animated waves
- Projected decals (moss, leaf litter, wet puddles)
- Triplanar "world-space" texturing and automatic moss on upward faces - no UV stretching on scaled blocks
- Automatic instancing (identical meshes/materials collapse into one draw call) and frustum culling
- Screen-space ray tracing: one-bounce global illumination (SSGI), glossy reflections, contact shadows
- Ambient occlusion (SSAO), bokeh depth of field (near/far fields, smooth auto-focus), camera motion blur, film grain, chromatic aberration
- Temporal anti-aliasing (TAA) with temporal upscaling: render at 50-75% and let TAA rebuild detail - the main way to gain FPS on integrated GPUs
- Resolution scale 25-200% with bilinear, sharpened (FSR-style contrast-adaptive sharpening) or nearest upscaling; FXAA
- GPU particles: fire, smoke, dust, sparks, splashes, fireflies, falling leaves, rain, mist (soft, lit or additive)
- Quality presets: Low (1 GB / iGPU), Medium, High, Ultra, plus every setting individually
- Batched 2D sprite renderer for pixel-art games

**Options menu built into the engine** - every game made with Ember gets it for free (Esc in the demo, *Graphics* panel in the editor):
- Display: windowed / borderless / exclusive fullscreen, resolution, refresh rate, VSync, FPS limit, field of view, brightness
- Quality presets with a GPU-based recommendation, render scale 25-200% (supersampling above 100%), TAA / FXAA, texture filtering
- Every lighting, ray-tracing, effect and world-detail option, with a description on hover
- Performance tab and `F3` overlay with the GPU time of every render pass, so you can see exactly what costs FPS

**Animation & import**
- glTF 2.0 (`.gltf` / `.glb`) - the standard export from Blender
- FBX (`.fbx`) - Mixamo characters and animations, Maya, 3ds Max, Blender
- OBJ static meshes
- Skeletal animation with smooth cross-fades, speed, looping and root-motion removal ("in place")
- Animation viewer in the editor: clip list, play/pause, scrub timeline, speed, preview while editing

**Procedural world**
- Infinite terrain streamed in chunks on a background thread, 3 LODs with skirts
- Texture splatting by slope/height/noise (grass, dirt, rock, moss)
- GPU grass: hundreds of thousands to millions of wind-animated blades, LOD rings, shadowed
- Procedural jungle trees (buttress roots, branches, leaf canopies, 3 LODs), bushes, ferns, hanging vines, boulders
- Automatic scattering of vegetation and rocks, flattened areas for buildings and ponds
- Procedural architecture: arches and stairs

**Gameplay**
- Entity-Component-System ([EnTT](https://github.com/skypjack/entt)), JSON scenes
- Physics: oriented boxes (SAT) and spheres, dynamic/static/kinematic bodies, triggers, terrain collision, automatic step climbing, tumbling bodies that settle and sleep
- Water physics: buoyancy (crates float, stones sink), water drag, splashes; the player swims
- Grass reacts to the player and to moving objects (it bends out of the way)
- Destruction: mark any block as *Destructible*; it breaks into debris and chips with dust, sound and camera shake - by script, by pressing `E`, or by a hard impact
- Character controller with coyote time, jump buffering, air control, landing dust, swimming and Idle/Walk/Run/Jump/Fall/Land/Swim/Strike animations
- Native C++ scripts plus ready-made behaviours: third-person controller, orbit camera, wildlife wander, collectibles, quest triggers, flickering lights, 2D platformer controller
- In-game HUD (quest title/objective, compass) and pause menu with graphics options saved to `settings.json`
- Audio (WAV / MP3 / OGG / FLAC)

**Editor**
- Dockable panels: Viewport, Hierarchy, Inspector, World, Graphics, Content, Console, Animation, Stats
- Gizmos (move/rotate/scale + snapping), click-select, focus, undo/redo, duplicate
- Drag a `.glb` / `.fbx` from the Content browser into the viewport to place it (auto-scaled, animator added)
- Create menu with Terrain, Water, Trees, Rocks, Ferns, Vines, Arches, Stairs, Decals, Lights...
- Play/Pause/Stop inside the editor
- **Cinematics**: build camera sequences by flying the viewport camera and pressing *Add Key*; timeline with scrubbing, per-key field of view and depth of field, letterbox, subtitles, play-on-start
- **Record video**: render a cinematic offline to MP4 at 720p-4K, 30 or 60 fps (smooth even if your PC can't run that quality in real time). Uses ffmpeg if installed, otherwise saves a JPG sequence

## The demo: "The Lost Sanctuary"

An overgrown temple courtyard: an animated explorer in third person, a pond with reflections, arcades and temple ruins covered in moss, braziers, a wandering fox, procedural jungle all around, and five relics to collect.

It opens with a skippable fly-through cinematic. Crumbling walls and a cracked pillar can be broken, crates float in the pond, braziers burn with fire and smoke, fireflies and leaves drift through the clearing.

Controls: `WASD` move · `Shift` run · `Space` jump / swim up / skip intro · `E` break · mouse to look · wheel to zoom · `Esc` menu & graphics settings · `F11` fullscreen · `F3` FPS + GPU name · `F9` record video · `F12` screenshot.

### Laptops with two GPUs
The executables ask Windows for the dedicated NVIDIA/AMD GPU (`NvOptimusEnablement` / `AmdPowerXpressRequestHighPerformance`). Press `F3` to see which GPU is in use. If it still shows integrated graphics, go to *Windows Settings → System → Display → Graphics*, add the `.exe` and choose *High performance*.

### Why no DLSS?
DLSS needs NVIDIA's SDK, which only works with DirectX 11/12 and Vulkan on RTX cards; Ember uses OpenGL so it runs on any GPU, including integrated ones. Ember's TAA does the same kind of job on every GPU: turn on *Temporal AA* and lower *Render Scale* to 0.6-0.75.

## Requirements

| | Minimum (Low preset) | Recommended (High/Ultra) |
|---|---|---|
| RAM | 1 GB | 4 GB |
| GPU | OpenGL 3.3 (Intel HD 4000 or newer) | Any dedicated GPU from the last ~8 years |
| OS | Windows 10/11, Linux, macOS 10.13+ | |

The engine core itself uses a few MB; most memory is textures, the procedural world and the graphics driver.

## Download (Windows)

Grab the latest release, unzip it and run **Lost Sanctuary.exe** (the demo) or **Ember Editor.exe**. Windows may show "Windows protected your PC" for unsigned programs: click *More info → Run anyway*.

## Building from source

```bash
git clone https://github.com/js3rr4n0/EG.git
cd EG
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release -j
```

Linux needs `libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl-dev`. On Windows you can open the folder in Visual Studio. Windows binaries can also be cross-compiled from Linux with `-DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64.cmake`.

```bash
./build/ember_player                                   # The Lost Sanctuary
./build/ember_player scenes/demo2d.scene.json          # 2D platformer demo
./build/ember_editor                                   # editor
ctest --test-dir build                                 # headless engine tests
```

## Importing from Blender and Mixamo

- **Blender**: *File → Export → glTF 2.0 (.glb)*. Put the file in `assets/models/` and drag it into the viewport.
- **Mixamo**: download characters/animations as *FBX Binary*; drop them in `assets/models/`. Ember converts units (cm → m) and axes automatically. Tick *In Place* on the Animator to keep the character on the spot.
- Clip names are matched case-insensitively and partially, so a script asking for `"Walk"` finds `"mixamo.com|Walking"`.

## Writing gameplay code

Any `.cpp` in `game/` is compiled in; each `EMBER_SCRIPT` appears in the Inspector's *Script* dropdown.

```cpp
#include <ember/Ember.h>
using namespace ember;

class Torch : public Script {
public:
    void OnTrigger(Entity other) override {
        if (other.Get<TagComponent>().tag == "Player") {
            Get<PointLightComponent>().intensity = 4.0f;
            World().hudObjective = "The path is lit";
        }
    }
};
EMBER_SCRIPT(Torch)
```

## Project layout

```
engine/   renderer, shaders, ECS scene, physics, terrain, procedural meshes, model import, animation, audio
editor/   visual editor (Dear ImGui + ImGuizmo)
player/   standalone game runtime with HUD and settings menu
game/     gameplay scripts (adventure + platformer behaviours)
assets/   scenes, textures, models, sounds, fonts
tools/    generators for every procedural texture, model and demo scene
tests/    headless engine tests
```

## Credits

Built with [GLFW](https://www.glfw.org), [glad](https://github.com/Dav1dde/glad), [GLM](https://github.com/g-truc/glm), [EnTT](https://github.com/skypjack/entt), [Dear ImGui](https://github.com/ocornut/imgui), [ImGuizmo](https://github.com/CedricGuillemet/ImGuizmo), [cgltf](https://github.com/jkuhlmann/cgltf), [ufbx](https://github.com/ufbx/ufbx), [miniaudio](https://miniaud.io), [stb](https://github.com/nothings/stb), [nlohmann/json](https://github.com/nlohmann/json).
Fonts: Roboto and Montserrat (SIL Open Font License). Fox model: see `assets/models/CREDITS.txt`.

## License

MIT - see [LICENSE](LICENSE).
