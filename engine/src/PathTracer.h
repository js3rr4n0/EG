#pragma once
// Internal: ray tracing scene for the path traced photo mode (used by Renderer.cpp).
// Every mesh gets its own bounding volume hierarchy (built once on the CPU and cached), and a top level
// hierarchy over the objects in range is rebuilt whenever the image restarts. Everything is uploaded as
// texture buffers so the OpenGL 3.3 fragment shader can walk it.
#include "ember/Graphics.h"
#include "ember/Renderer.h"

#include <glm/glm.hpp>
#include <vector>

namespace ember::pt {

struct InstanceIn { const Mesh* mesh; int material; glm::mat4 model; glm::vec4 tint; };
struct SkinnedIn { const Mesh* mesh; int material; glm::mat4 model; const std::vector<glm::mat4>* bones; };
struct LightIn { glm::vec3 position; float range; glm::vec3 color; };

struct FrameIn {
    std::vector<InstanceIn> instances;
    std::vector<SkinnedIn> skinned;
    std::vector<LightIn> lights;
    const std::vector<Material>* materials = nullptr;
    float night = 0.0f;            // lit windows / lamps glow after sunset
    glm::vec3 camPos{0.0f};
    float radius = 400.0f;         // objects beyond this are left out (huge ones, like the horizon, always stay)
};

struct BuildStats { size_t triangles = 0, instances = 0, meshes = 0, lights = 0; double ms = 0.0; };

// Builds (or refreshes) the GPU scene. Returns false when there is nothing to trace.
bool Build(const FrameIn& in, BuildStats& stats);
// Binds the scene buffers to texture units unit..unit+4 and sets the shader's scene uniforms.
void Bind(Shader& s, int unit);
// Average albedo of the four terrain ground textures (grass, dirt, rock, moss), linear.
void SetTerrainColors(const glm::vec3 colors[4]);
void Shutdown();

} // namespace ember::pt
