#pragma once
// Infinite, chunked procedural terrain with LODs, GPU grass and vegetation scattering.
// Chunk generation runs on a background thread; meshes are uploaded on the main thread.
#include "ember/Components.h"
#include "ember/Renderer.h"
#include <memory>

namespace ember {

class TerrainSystem {
public:
    TerrainSystem();
    ~TerrainSystem();
    // Height of the terrain surface described by `c` (pure function, usable without a GPU).
    static float Height(const TerrainComponent& c, float x, float z);
    static glm::vec3 Normal(const TerrainComponent& c, float x, float z);

    // Sculpting brushes: 0 raise, 1 lower, 2 flatten (to `target` height), 3 smooth, 4 roughen.
    // Writes a new edits snapshot into `c` and returns the touched area (min x/z, max x/z).
    static glm::vec4 Sculpt(TerrainComponent& c, glm::vec2 center, float radius, float strength, int mode, float target = 0.0f);

    void Configure(const TerrainComponent& c);   // regenerates if parameters changed
    void Invalidate(glm::vec2 min, glm::vec2 max);   // rebuild the chunks in this area (after sculpting)
    void Update(const glm::vec3& camera);         // stream chunks around the camera (call every frame)
    void Submit(const glm::vec3& camera);         // send visible chunks + foliage + grass to the renderer
    int ChunksLoaded() const;
    size_t FoliageInstances() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m;
};

} // namespace ember
