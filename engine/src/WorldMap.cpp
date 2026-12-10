#include "ember/WorldMap.h"
#include "ember/Scene.h"
#include "ember/Terrain.h"
#include "ember/Shapes.h"

#include <algorithm>
#include <cmath>
#include <glm/gtx/quaternion.hpp>

namespace ember {

float OceanHeight(float x, float z, float t, float H, float L, glm::vec2 wind);

WorldMap::WorldMap(int res, float size) : m_res(res), m_size(size) {}
WorldMap::~WorldMap() { if (m_job.valid()) m_job.wait(); }

uint32_t WorldMap::Texture() const { return m_tex ? m_tex->Id() : 0; }

bool WorldMap::ToMap(const glm::vec3& p, glm::vec2& uv) const {
    uv = (glm::vec2(p.x, p.z) - m_origin) / m_size;
    return uv.x >= 0.0f && uv.y >= 0.0f && uv.x <= 1.0f && uv.y <= 1.0f;
}

void WorldMap::Update(Scene& scene, const glm::vec3& center) {
    // finished job -> upload
    if (m_job.valid() && m_job.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        std::vector<uint8_t> px = m_job.get();
        if (!px.empty() && GpuReady()) {
            if (!m_tex) m_tex = std::make_unique<ember::Texture>(m_res, m_res, px.data(), false);
            else m_tex->Update(px.data());
            m_origin = m_pendingOrigin;
        }
    }
    glm::vec2 c(center.x, center.z);
    glm::vec2 mid = m_origin + glm::vec2(m_size * 0.5f);
    if (!m_dirty && m_tex && glm::length(c - mid) < m_size * 0.2f) return;
    if (m_job.valid()) return;   // one at a time
    m_dirty = false;
    // snapshot everything the worker needs (the registry is not thread-safe)
    struct Box { glm::vec2 c, half; float yaw; float h; int kind; };   // kind 0 building, 1 road
    std::vector<Box> boxes;
    for (auto [e, bc, tf, tag] : scene.Registry().view<BoxColliderComponent, TransformComponent, TagComponent>().each()) {
        if (!tag.active || bc.isTrigger || tag.tag == "__internal") continue;
        auto* rb = scene.Registry().try_get<RigidBodyComponent>(e);
        if (rb && rb->type == BodyType::Dynamic) continue;
        glm::vec3 half = bc.halfExtents * glm::abs(tf.scale);
        if (half.x < 0.6f && half.z < 0.6f) continue;
        int kind = tag.tag == "Road" ? 1 : 0;
        if (kind == 0 && half.y < 0.25f) continue;   // floors / paving
        boxes.push_back({glm::vec2(tf.position.x, tf.position.z), glm::vec2(half.x, half.z), glm::radians(tf.rotation.y), tf.position.y + half.y, kind});
    }
    for (auto [e, sh, mr, tf, tag] : scene.Registry().view<ShapeComponent, MeshRendererComponent, TransformComponent, TagComponent>().each()) {
        if (!tag.active || !ShapeRegistry::IsShape(mr.mesh)) continue;
        const auto& ph = ShapeRegistry::PhysicsOf(mr.mesh);
        if (ph.mapKind == 0) continue;
        glm::vec3 lc = (ph.bmin + ph.bmax) * 0.5f, lh = (ph.bmax - ph.bmin) * 0.5f;
        glm::mat3 R = glm::mat3_cast(glm::quat(glm::radians(tf.rotation)));
        glm::vec3 c = tf.position + R * (lc * tf.scale);
        glm::vec3 half = lh * glm::abs(tf.scale);
        boxes.push_back({glm::vec2(c.x, c.z), glm::vec2(half.x, half.z), glm::radians(tf.rotation.y), c.y + half.y, ph.mapKind == 2 ? 1 : 0});
    }
    for (auto [e, tf, tag] : scene.Registry().view<TransformComponent, TagComponent>().each())
        if (tag.active && tag.tag == "Road" && !scene.Registry().all_of<BoxColliderComponent>(e) && !scene.Registry().all_of<ShapeComponent>(e))
            boxes.push_back({glm::vec2(tf.position.x, tf.position.z), glm::vec2(std::abs(tf.scale.x), std::abs(tf.scale.z)) * 0.5f,
                             glm::radians(tf.rotation.y), tf.position.y, 1});
    struct Water { glm::vec2 c, half; float level; bool ocean; };
    std::vector<Water> waters;
    for (auto [e, w, tf, tag] : scene.Registry().view<WaterComponent, TransformComponent, TagComponent>().each())
        if (tag.active) waters.push_back({glm::vec2(tf.position.x, tf.position.z), glm::vec2(std::abs(tf.scale.x), std::abs(tf.scale.z)) * 0.5f,
                                          tf.position.y, w.ocean});
    bool hasTerrain = false;
    TerrainComponent terrain;
    for (auto [e, t, tag] : scene.Registry().view<TerrainComponent, TagComponent>().each()) if (tag.active) { terrain = t; hasTerrain = true; break; }
    glm::vec2 origin = glm::floor((c - glm::vec2(m_size * 0.5f)) / 16.0f) * 16.0f;
    m_pendingOrigin = origin;
    int res = m_res;
    float size = m_size;
    m_job = std::async(std::launch::async, [=]() {
        std::vector<uint8_t> px((size_t)res * res * 4);
        float cell = size / res;
        std::vector<float> hgt((size_t)res * res, 0.0f);
        for (int y = 0; y < res; ++y)
            for (int x = 0; x < res; ++x) {
                glm::vec2 p = origin + glm::vec2((x + 0.5f) * cell, (y + 0.5f) * cell);
                hgt[(size_t)y * res + x] = hasTerrain ? TerrainSystem::Height(terrain, p.x, p.y) : 0.0f;
            }
        for (int y = 0; y < res; ++y)
            for (int x = 0; x < res; ++x) {
                glm::vec2 p = origin + glm::vec2((x + 0.5f) * cell, (y + 0.5f) * cell);
                float h = hgt[(size_t)y * res + x];
                float hx = hgt[(size_t)y * res + std::min(x + 1, res - 1)] - hgt[(size_t)y * res + std::max(x - 1, 0)];
                float hz = hgt[(size_t)std::min(y + 1, res - 1) * res + x] - hgt[(size_t)std::max(y - 1, 0) * res + x];
                float slope = std::sqrt(hx * hx + hz * hz) / (2.0f * cell);
                glm::vec3 col = hasTerrain ? glm::mix(glm::vec3(0.36f, 0.5f, 0.28f), glm::vec3(0.55f, 0.52f, 0.42f), glm::clamp(slope * 1.4f, 0.0f, 1.0f))
                                           : glm::vec3(0.42f, 0.45f, 0.42f);
                if (hasTerrain) col = glm::mix(col, glm::vec3(0.85f, 0.85f, 0.82f), glm::smoothstep(terrain.heightScale * 0.75f, terrain.heightScale * 1.1f, h));
                // hill shading (light from the north-west)
                float shade = glm::clamp(1.0f + (-hx + -hz) * 0.25f / cell, 0.6f, 1.3f);
                col *= shade;
                for (auto& w : waters) {
                    bool inside = w.ocean || (std::abs(p.x - w.c.x) <= w.half.x && std::abs(p.y - w.c.y) <= w.half.y);
                    if (inside && (!hasTerrain || h < w.level)) {
                        float depth = hasTerrain ? glm::clamp((w.level - h) / 6.0f, 0.0f, 1.0f) : 0.6f;
                        col = glm::mix(glm::vec3(0.45f, 0.72f, 0.78f), glm::vec3(0.12f, 0.3f, 0.48f), depth);
                    } else if (inside && hasTerrain && h < w.level + 0.6f) col = glm::mix(col, glm::vec3(0.82f, 0.76f, 0.58f), 0.7f);   // beach
                }
                for (auto& b : boxes) {
                    glm::vec2 d = p - b.c;
                    float cs = std::cos(b.yaw), sn = std::sin(b.yaw);
                    glm::vec2 l(d.x * cs - d.y * sn, d.x * sn + d.y * cs);
                    if (std::abs(l.x) <= b.half.x && std::abs(l.y) <= b.half.y) {
                        if (b.kind == 1) col = glm::vec3(0.32f, 0.33f, 0.35f);
                        else {
                            bool edge = std::abs(l.x) > b.half.x - cell * 1.2f || std::abs(l.y) > b.half.y - cell * 1.2f;
                            col = edge ? glm::vec3(0.35f, 0.33f, 0.31f) : glm::vec3(0.62f, 0.6f, 0.57f);
                        }
                    }
                }
                uint8_t* o = &px[((size_t)y * res + x) * 4];
                o[0] = (uint8_t)glm::clamp(col.r * 255.0f, 0.0f, 255.0f);
                o[1] = (uint8_t)glm::clamp(col.g * 255.0f, 0.0f, 255.0f);
                o[2] = (uint8_t)glm::clamp(col.b * 255.0f, 0.0f, 255.0f);
                o[3] = 255;
            }
        return px;
    });
}

} // namespace ember
