#pragma once
// Map of the world around a point (terrain shading, water, buildings, roads) for minimaps and the
// full-screen map. Built on a worker thread, uploaded as a texture when ready.
#include "ember/Graphics.h"
#include <glm/glm.hpp>
#include <atomic>
#include <future>
#include <memory>
#include <vector>

namespace ember {

class Scene;

class WorldMap {
public:
    explicit WorldMap(int resolution = 512, float worldSize = 1024.0f);
    ~WorldMap();
    // Call every frame; rebuilds in the background when the centre moved far enough.
    void Update(Scene& scene, const glm::vec3& center);
    void Invalidate() { m_dirty = true; }
    uint32_t Texture() const;                 // 0 until the first map is ready
    // World position -> 0..1 map coordinates (x right, y down = +Z). False if outside.
    bool ToMap(const glm::vec3& p, glm::vec2& uv) const;
    float WorldSize() const { return m_size; }
    glm::vec2 Origin() const { return m_origin; }
private:
    struct Job;
    int m_res;
    float m_size;
    glm::vec2 m_origin{0.0f}, m_pendingOrigin{0.0f};
    bool m_dirty = true;
    std::unique_ptr<ember::Texture> m_tex;
    std::future<std::vector<uint8_t>> m_job;
};

} // namespace ember
