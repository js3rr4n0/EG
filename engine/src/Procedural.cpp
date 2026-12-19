#include "ember/Procedural.h"
#include "ember/Noise.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtx/rotate_vector.hpp>
#include <cmath>
#include <algorithm>
#include <functional>
#include <map>
#include <random>

namespace ember::proc {

using glm::vec2;
using glm::vec3;

void MeshData::Append(const MeshData& o, const glm::mat4& t) {
    uint32_t base = (uint32_t)vertices.size();
    glm::mat3 n = glm::transpose(glm::inverse(glm::mat3(t)));
    for (auto v : o.vertices) {
        v.position = vec3(t * glm::vec4(v.position, 1.0f));
        v.normal = glm::normalize(n * v.normal);
        vertices.push_back(v);
    }
    for (auto i : o.indices) indices.push_back(base + i);
}

void MeshData::RecalculateNormals() {
    for (auto& v : vertices) v.normal = vec3(0);
    for (size_t k = 0; k + 2 < indices.size(); k += 3) {
        auto& a = vertices[indices[k]]; auto& b = vertices[indices[k + 1]]; auto& c = vertices[indices[k + 2]];
        vec3 n = glm::cross(b.position - a.position, c.position - a.position);
        a.normal += n; b.normal += n; c.normal += n;
    }
    for (auto& v : vertices) v.normal = glm::length(v.normal) > 1e-8f ? glm::normalize(v.normal) : vec3(0, 1, 0);
}

// Adds a triangle, flipping the winding so its face normal agrees with `want`.
static void Tri(MeshData& m, uint32_t a, uint32_t b, uint32_t c, const vec3& want) {
    vec3 n = glm::cross(m.vertices[b].position - m.vertices[a].position, m.vertices[c].position - m.vertices[a].position);
    if (glm::dot(n, want) < 0.0f) std::swap(b, c);
    m.indices.insert(m.indices.end(), {a, b, c});
}
static uint32_t V(MeshData& m, vec3 p, vec3 n, vec2 uv) {
    m.vertices.push_back({p, n, uv});
    return (uint32_t)m.vertices.size() - 1;
}
static void QuadFace(MeshData& m, vec3 a, vec3 b, vec3 c, vec3 d, vec3 n, vec2 uvScale = vec2(1)) {
    uint32_t i0 = V(m, a, n, vec2(0, 0) * uvScale), i1 = V(m, b, n, vec2(1, 0) * uvScale);
    uint32_t i2 = V(m, c, n, vec2(1, 1) * uvScale), i3 = V(m, d, n, vec2(0, 1) * uvScale);
    Tri(m, i0, i1, i2, n);
    Tri(m, i0, i2, i3, n);
}

// ---------------------------------------------------------------- basics ----
MeshData Cube() {
    MeshData m;
    const vec3 n[6] = {{0,0,1},{0,0,-1},{1,0,0},{-1,0,0},{0,1,0},{0,-1,0}};
    for (auto N : n) {
        vec3 U = std::abs(N.y) > 0.5f ? vec3(1, 0, 0) : vec3(0, 1, 0);
        vec3 R = glm::cross(U, N);
        QuadFace(m, (N - R - U) * 0.5f, (N + R - U) * 0.5f, (N + R + U) * 0.5f, (N - R + U) * 0.5f, N);
    }
    return m;
}

MeshData Sphere(int seg, int rings) {
    MeshData m;
    for (int r = 0; r <= rings; ++r) {
        float phi = glm::pi<float>() * r / rings;
        for (int s = 0; s <= seg; ++s) {
            float th = glm::two_pi<float>() * s / seg;
            vec3 p(std::sin(phi) * std::cos(th), std::cos(phi), std::sin(phi) * std::sin(th));
            V(m, p * 0.5f, p, {(float)s / seg, 1.0f - (float)r / rings});
        }
    }
    for (int r = 0; r < rings; ++r)
        for (int s = 0; s < seg; ++s) {
            uint32_t a = r * (seg + 1) + s, b = a + seg + 1;
            vec3 c = glm::normalize(m.vertices[a].position + m.vertices[b + 1].position);
            Tri(m, a, a + 1, b, c);
            Tri(m, b, a + 1, b + 1, c);
        }
    return m;
}

MeshData Plane(int sub) {
    MeshData m;
    for (int z = 0; z <= sub; ++z)
        for (int x = 0; x <= sub; ++x)
            V(m, {(float)x / sub - 0.5f, 0, (float)z / sub - 0.5f}, {0, 1, 0}, {(float)x / sub, (float)z / sub});
    for (int z = 0; z < sub; ++z)
        for (int x = 0; x < sub; ++x) {
            uint32_t a = z * (sub + 1) + x, b = a + sub + 1;
            Tri(m, a, b, b + 1, {0, 1, 0});
            Tri(m, a, b + 1, a + 1, {0, 1, 0});
        }
    return m;
}

MeshData Quad() {
    MeshData m;
    QuadFace(m, {-0.5f, -0.5f, 0}, {0.5f, -0.5f, 0}, {0.5f, 0.5f, 0}, {-0.5f, 0.5f, 0}, {0, 0, 1});
    return m;
}

MeshData Cylinder(int seg) {
    MeshData m;
    for (int s = 0; s <= seg; ++s) {
        float th = glm::two_pi<float>() * s / seg;
        vec3 n(std::cos(th), 0, std::sin(th));
        V(m, n * 0.5f + vec3(0, -0.5f, 0), n, {(float)s / seg * 3.14f, 0});
        V(m, n * 0.5f + vec3(0, 0.5f, 0), n, {(float)s / seg * 3.14f, 1});
    }
    for (int s = 0; s < seg; ++s) {
        uint32_t a = s * 2;
        vec3 out = m.vertices[a].normal + m.vertices[a + 2].normal;
        Tri(m, a, a + 1, a + 2, out);
        Tri(m, a + 2, a + 1, a + 3, out);
    }
    for (int cap = 0; cap < 2; ++cap) {
        float y = cap ? 0.5f : -0.5f;
        vec3 N(0, cap ? 1.0f : -1.0f, 0);
        uint32_t center = V(m, {0, y, 0}, N, {0.5f, 0.5f});
        for (int s = 0; s <= seg; ++s) {
            float th = glm::two_pi<float>() * s / seg;
            V(m, {std::cos(th) * 0.5f, y, std::sin(th) * 0.5f}, N, {std::cos(th) * 0.5f + 0.5f, std::sin(th) * 0.5f + 0.5f});
        }
        for (int s = 0; s < seg; ++s) Tri(m, center, center + 1 + s, center + 2 + s, N);
    }
    return m;
}

// ------------------------------------------------------------------ arch ----
MeshData Arch(int segs) {
    MeshData m;
    const float ri = 0.3f, cy = 0.6f;     // opening radius / spring line
    std::vector<vec2> inner, outer;
    const int pillar = 4;
    for (int i = 0; i <= pillar; ++i) { float y = cy * i / pillar; inner.push_back({-ri, y}); outer.push_back({-0.5f, y}); }
    std::vector<float> angles;
    for (int i = 1; i < segs; ++i) angles.push_back(glm::pi<float>() * (1.0f - (float)i / segs));
    float corner = std::atan2(1.0f - cy, 0.5f);           // exact rectangle corners
    angles.push_back(corner);
    angles.push_back(glm::pi<float>() - corner);
    std::sort(angles.begin(), angles.end(), std::greater<float>());
    for (float th : angles) {
        vec2 d(std::cos(th), std::sin(th));
        inner.push_back(vec2(0, cy) + d * ri);
        float tx = std::abs(d.x) > 1e-4f ? 0.5f / std::abs(d.x) : 1e9f;
        float ty = d.y > 1e-4f ? (1.0f - cy) / d.y : 1e9f;
        outer.push_back(vec2(0, cy) + d * std::min(tx, ty));
    }
    for (int i = pillar; i >= 0; --i) { float y = cy * i / pillar; inner.push_back({ri, y}); outer.push_back({0.5f, y}); }
    for (int face = 0; face < 2; ++face) {
        float z = face ? -0.5f : 0.5f;
        vec3 N(0, 0, face ? -1.0f : 1.0f);
        uint32_t base = (uint32_t)m.vertices.size();
        for (size_t i = 0; i < inner.size(); ++i) {
            V(m, {inner[i].x, inner[i].y, z}, N, inner[i] + vec2(0.5f, 0));
            V(m, {outer[i].x, outer[i].y, z}, N, outer[i] + vec2(0.5f, 0));
        }
        for (size_t i = 0; i + 1 < inner.size(); ++i) {
            uint32_t a = base + (uint32_t)i * 2;
            Tri(m, a, a + 1, a + 3, N);
            Tri(m, a, a + 3, a + 2, N);
        }
    }
    // intrados (inside of the opening)
    float len = 0.0f;
    uint32_t base = (uint32_t)m.vertices.size();
    for (size_t i = 0; i < inner.size(); ++i) {
        if (i) len += glm::length(inner[i] - inner[i - 1]);
        vec2 p = inner[i];
        vec2 n2 = (p.y <= cy + 1e-4f) ? vec2(p.x < 0 ? 1.0f : -1.0f, 0) : glm::normalize(vec2(0, cy) - p);
        vec3 n(n2.x, n2.y, 0);
        V(m, {p.x, p.y, 0.5f}, n, {len, 0});
        V(m, {p.x, p.y, -0.5f}, n, {len, 1});
    }
    for (size_t i = 0; i + 1 < inner.size(); ++i) {
        uint32_t a = base + (uint32_t)i * 2;
        vec3 want = m.vertices[a].normal + m.vertices[a + 2].normal;
        Tri(m, a, a + 1, a + 2, want);
        Tri(m, a + 2, a + 1, a + 3, want);
    }
    // outer sides and top
    QuadFace(m, {-0.5f, 0, 0.5f}, {-0.5f, 0, -0.5f}, {-0.5f, 1, -0.5f}, {-0.5f, 1, 0.5f}, {-1, 0, 0});
    QuadFace(m, {0.5f, 0, -0.5f}, {0.5f, 0, 0.5f}, {0.5f, 1, 0.5f}, {0.5f, 1, -0.5f}, {1, 0, 0});
    QuadFace(m, {-0.5f, 1, 0.5f}, {0.5f, 1, 0.5f}, {0.5f, 1, -0.5f}, {-0.5f, 1, -0.5f}, {0, 1, 0});
    return m;
}

MeshData Stairs(int steps) {
    MeshData m;
    MeshData cube = Cube();
    for (int i = 0; i < steps; ++i) {
        float h = (float)(i + 1) / steps, d = 1.0f / steps;
        float z = 0.5f - d * (i + 0.5f);
        m.Append(cube, glm::translate(glm::mat4(1), {0, h * 0.5f, z}) * glm::scale(glm::mat4(1), {1, h, d}));
    }
    return m;
}

// ------------------------------------------------------------------ rock ----
MeshData Rock(uint32_t seed, int detail) {
    // icosphere
    const float t = (1.0f + std::sqrt(5.0f)) / 2.0f;
    std::vector<vec3> pos = {{-1,t,0},{1,t,0},{-1,-t,0},{1,-t,0},{0,-1,t},{0,1,t},{0,-1,-t},{0,1,-t},{t,0,-1},{t,0,1},{-t,0,-1},{-t,0,1}};
    for (auto& p : pos) p = glm::normalize(p);
    std::vector<uint32_t> idx = {0,11,5, 0,5,1, 0,1,7, 0,7,10, 0,10,11, 1,5,9, 5,11,4, 11,10,2, 10,7,6, 7,1,8,
                                 3,9,4, 3,4,2, 3,2,6, 3,6,8, 3,8,9, 4,9,5, 2,4,11, 6,2,10, 8,6,7, 9,8,1};
    for (int d = 0; d < detail; ++d) {
        std::map<std::pair<uint32_t, uint32_t>, uint32_t> cache;
        auto mid = [&](uint32_t a, uint32_t b) {
            auto key = std::minmax(a, b);
            auto it = cache.find(key);
            if (it != cache.end()) return it->second;
            pos.push_back(glm::normalize(pos[a] + pos[b]));
            return cache[key] = (uint32_t)pos.size() - 1;
        };
        std::vector<uint32_t> out;
        for (size_t k = 0; k < idx.size(); k += 3) {
            uint32_t a = idx[k], b = idx[k + 1], c = idx[k + 2];
            uint32_t ab = mid(a, b), bc = mid(b, c), ca = mid(c, a);
            out.insert(out.end(), {a, ab, ca, b, bc, ab, c, ca, bc, ab, bc, ca});
        }
        idx.swap(out);
    }
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> U(0.0f, 1.0f);
    vec3 off(U(rng) * 100, U(rng) * 100, U(rng) * 100);
    vec3 squash(0.8f + U(rng) * 0.5f, 0.5f + U(rng) * 0.35f, 0.8f + U(rng) * 0.4f);
    MeshData m;
    for (auto p : pos) {
        float n = noise::Fbm3(p * 1.4f + off, 4, seed);
        float crag = std::abs(noise::Perlin3(p.x * 3.0f + off.x, p.y * 3.0f, p.z * 3.0f, seed + 9));
        vec3 q = p * (1.0f + n * 0.45f - crag * 0.12f) * squash * 0.5f;
        if (q.y < -0.18f) q.y = -0.18f + (q.y + 0.18f) * 0.25f;   // flat bottom, sits on the ground
        V(m, q, p, {std::atan2(p.z, p.x) / 6.2831f + 0.5f, p.y * 0.5f + 0.5f});
    }
    m.indices = idx;
    // keep outward winding
    for (size_t k = 0; k < m.indices.size(); k += 3) {
        vec3 a = m.vertices[m.indices[k]].position, b = m.vertices[m.indices[k + 1]].position, c = m.vertices[m.indices[k + 2]].position;
        if (glm::dot(glm::cross(b - a, c - a), a + b + c) < 0) std::swap(m.indices[k + 1], m.indices[k + 2]);
    }
    m.RecalculateNormals();
    return m;
}

// ------------------------------------------------------------ vegetation ----
// Parallel-transport tube along a polyline.
static void Tube(MeshData& m, const std::vector<vec3>& pts, const std::vector<float>& radii, int sides, float vScale) {
    if (pts.size() < 2) return;
    vec3 T = glm::normalize(pts[1] - pts[0]);
    vec3 N = std::abs(T.y) < 0.9f ? glm::normalize(glm::cross(T, vec3(0, 1, 0))) : vec3(1, 0, 0);
    uint32_t base = (uint32_t)m.vertices.size();
    float len = 0.0f;
    for (size_t i = 0; i < pts.size(); ++i) {
        vec3 t2 = i + 1 < pts.size() ? glm::normalize(pts[i + 1] - pts[i]) : T;
        vec3 tt = glm::normalize(T + t2);
        N = glm::normalize(N - tt * glm::dot(N, tt));
        vec3 B = glm::cross(tt, N);
        if (i) len += glm::length(pts[i] - pts[i - 1]);
        for (int s = 0; s <= sides; ++s) {
            float a = glm::two_pi<float>() * s / sides;
            vec3 n = N * std::cos(a) + B * std::sin(a);
            V(m, pts[i] + n * radii[i], n, {(float)s / sides * std::max(1.0f, radii[0] * 4.0f), len * vScale});
        }
        T = t2;
    }
    for (size_t i = 0; i + 1 < pts.size(); ++i)
        for (int s = 0; s < sides; ++s) {
            uint32_t a = base + (uint32_t)(i * (sides + 1) + s), b = a + sides + 1;
            vec3 out = m.vertices[a].normal + m.vertices[a + 1].normal;
            Tri(m, a, b, a + 1, out);
            Tri(m, a + 1, b, b + 1, out);
        }
}

// A clump of crossed leaf cards; normals bent outward from the canopy centre for soft volume shading.
static void LeafCluster(MeshData& m, vec3 c, float size, int cards, std::mt19937& rng, vec3 canopyCenter) {
    std::uniform_real_distribution<float> U(0.0f, 1.0f);
    for (int k = 0; k < cards; ++k) {
        float yaw = U(rng) * 6.2831f, pitch = (U(rng) - 0.5f) * 1.6f;
        vec3 right = glm::rotate(vec3(1, 0, 0), yaw, vec3(0, 1, 0));
        vec3 up = glm::rotate(glm::rotate(vec3(0, 1, 0), pitch, vec3(1, 0, 0)), yaw, vec3(0, 1, 0));
        vec3 h = right * size * 0.5f, v = up * size * 0.5f;
        vec3 p[4] = {c - h - v, c + h - v, c + h + v, c - h + v};
        bool flip = U(rng) > 0.5f;
        vec2 uv[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
        uint32_t base = (uint32_t)m.vertices.size();
        for (int i = 0; i < 4; ++i) {
            vec3 n = glm::normalize(glm::normalize(p[i] - canopyCenter) + vec3(0, 0.5f, 0));
            V(m, p[i], n, flip ? vec2(1 - uv[i].x, uv[i].y) : uv[i]);
        }
        m.indices.insert(m.indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
    }
}

TreeMeshes Tree(uint32_t seed, int lod) {
    std::mt19937 rng(seed * 7919u + 17u);
    std::uniform_real_distribution<float> U(0.0f, 1.0f);
    TreeMeshes out;
    int sides = lod == 0 ? 12 : lod == 1 ? 7 : 5;
    int rings = lod == 0 ? 16 : lod == 1 ? 7 : 4;
    float H = 14.0f + U(rng) * 9.0f;
    float r0 = 0.45f + U(rng) * 0.3f;
    vec3 lean(U(rng) - 0.5f, 0, U(rng) - 0.5f);
    std::vector<vec3> trunk;
    std::vector<float> radii;
    for (int i = 0; i <= rings; ++i) {
        float t = (float)i / rings;
        float y = t * H;
        vec3 off = lean * (t * t * 2.5f) + vec3(std::sin(t * 5.0f + seed) * 0.35f, 0, std::cos(t * 4.0f + seed) * 0.35f) * t;
        trunk.push_back(vec3(0, y, 0) + off);
        radii.push_back(r0 * (1.0f - 0.6f * t) * (1.0f + 1.6f * std::exp(-y * 1.6f)));
    }
    trunk[0].y = -0.4f;   // sink into the ground
    Tube(out.trunk, trunk, radii, sides, 0.35f);

    // Buttress roots
    if (lod < 2) {
        int roots = 4 + (int)(U(rng) * 3);
        for (int r = 0; r < roots; ++r) {
            float a = 6.2831f * (r + U(rng) * 0.5f) / roots;
            vec3 dir(std::cos(a), 0, std::sin(a));
            float reach = 2.0f + U(rng) * 2.5f;
            std::vector<vec3> pts;
            std::vector<float> rr;
            for (int i = 0; i <= 5; ++i) {
                float t = i / 5.0f;
                pts.push_back(dir * (r0 * 0.6f + reach * t) + vec3(0, 1.6f * (1.0f - t) * (1.0f - t) - 0.25f * t, 0));
                rr.push_back(r0 * 0.55f * (1.0f - t * 0.85f));
            }
            Tube(out.trunk, pts, rr, std::max(4, sides / 2), 0.35f);
        }
    }

    // Branches + leaf clusters
    vec3 top = trunk.back();
    vec3 canopy = top + vec3(0, 1.5f, 0);
    int cardsPer = lod == 0 ? 4 : lod == 1 ? 3 : 2;
    float sizeMul = lod == 0 ? 1.0f : lod == 1 ? 1.25f : 1.6f;
    int branches = 5 + (int)(U(rng) * 3);
    for (int b = 0; b < branches; ++b) {
        float t = 0.55f + U(rng) * 0.4f;
        int ring = std::min((int)(t * rings), rings);
        vec3 start = trunk[ring];
        float a = 6.2831f * (b + U(rng) * 0.6f) / branches;
        vec3 dir = glm::normalize(vec3(std::cos(a), 0.45f + U(rng) * 0.5f, std::sin(a)));
        float len = 3.5f + U(rng) * 3.0f;
        std::vector<vec3> pts;
        std::vector<float> rr;
        for (int i = 0; i <= 4; ++i) {
            float s = i / 4.0f;
            pts.push_back(start + dir * len * s + vec3(0, s * s * 1.2f, 0));
            rr.push_back(radii[ring] * 0.45f * (1.0f - s * 0.75f));
        }
        if (lod < 2) Tube(out.trunk, pts, rr, std::max(4, sides / 2), 0.5f);
        LeafCluster(out.leaves, pts.back() + vec3(0, 0.4f, 0), (3.0f + U(rng) * 1.5f) * sizeMul, cardsPer, rng, canopy);
        LeafCluster(out.leaves, pts[2] + vec3(0, 0.6f, 0), (2.2f + U(rng)) * sizeMul, std::max(1, cardsPer - 1), rng, canopy);
        if (lod == 0) {   // sub-branches
            for (int sb = 0; sb < 2; ++sb) {
                vec3 s0 = pts[2];
                vec3 d2 = glm::normalize(dir + vec3(U(rng) - 0.5f, 0.6f, U(rng) - 0.5f));
                std::vector<vec3> p2 = {s0, s0 + d2 * 1.2f, s0 + d2 * 2.4f};
                std::vector<float> r2 = {rr[2] * 0.6f, rr[2] * 0.4f, rr[2] * 0.2f};
                Tube(out.trunk, p2, r2, 4, 0.5f);
                LeafCluster(out.leaves, p2.back(), 2.4f + U(rng), 3, rng, canopy);
            }
        }
    }
    LeafCluster(out.leaves, top + vec3(0, 1.0f, 0), 4.0f * sizeMul, cardsPer + 1, rng, canopy);
    return out;
}

// A flat card of needle sprigs: long side along `along`, lying across `side`, tilted by its own normal.
static void NeedleCard(MeshData& m, vec3 base, vec3 along, vec3 side, float length, float width, vec3 axisPoint) {
    vec3 h = side * width * 0.5f;
    vec3 p[4] = {base - h, base + along * length - h, base + along * length + h, base + h};
    vec2 uv[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    uint32_t b = (uint32_t)m.vertices.size();
    for (int i = 0; i < 4; ++i) {
        vec3 out = p[i] - vec3(axisPoint.x, p[i].y, axisPoint.z);
        vec3 n = glm::normalize((glm::length(out) > 1e-3f ? glm::normalize(out) : vec3(0, 0, 1)) * 0.8f + vec3(0, 0.75f, 0));
        V(m, p[i], n, uv[i]);
    }
    m.indices.insert(m.indices.end(), {b, b + 1, b + 2, b, b + 2, b + 3});
}

TreeMeshes Pine(uint32_t seed, int lod) {
    std::mt19937 rng(seed * 4099u + 3u);
    std::uniform_real_distribution<float> U(0.0f, 1.0f);
    TreeMeshes out;
    int sides = lod == 0 ? 9 : lod == 1 ? 6 : 4;
    float H = 11.0f + U(rng) * 10.0f;
    float r0 = 0.2f + H * 0.012f + U(rng) * 0.08f;
    float crownBase = H * (0.16f + U(rng) * 0.22f);       // bare trunk below
    float R = H * (0.17f + U(rng) * 0.07f);              // crown radius at its base
    vec3 lean(U(rng) - 0.5f, 0, U(rng) - 0.5f);
    std::vector<vec3> trunk;
    std::vector<float> radii;
    int rings = lod == 0 ? 10 : 5;
    for (int i = 0; i <= rings; ++i) {
        float t = (float)i / rings;
        trunk.push_back(vec3(0, t * H, 0) + lean * (t * t * 0.6f));
        radii.push_back(r0 * (1.0f - 0.9f * t) * (1.0f + 0.7f * std::exp(-t * H * 1.5f)));
    }
    trunk[0].y = -0.4f;
    Tube(out.trunk, trunk, radii, sides, 0.35f);
    auto axisAt = [&](float y) { float t = y / H; return lean * (t * t * 0.6f) + vec3(0, y, 0); };
    float spacing = (lod == 0 ? 0.62f : lod == 1 ? 1.05f : 1.8f) * (0.9f + U(rng) * 0.25f);
    float sizeMul = lod == 0 ? 1.0f : lod == 1 ? 1.35f : 1.9f;
    int whorl = 0;
    for (float y = crownBase; y < H - 0.6f; y += spacing * (1.0f - 0.35f * (y - crownBase) / (H - crownBase)), ++whorl) {
        float t = (y - crownBase) / (H - crownBase);              // 0 at the bottom of the crown, 1 at the top
        float reach = R * std::pow(1.0f - t, 0.85f) + 0.35f;
        int n = lod == 2 ? 3 : 4 + (int)(U(rng) * 3);
        float spin = U(rng) * 6.2831f + whorl * 2.4f;
        vec3 at = axisAt(y);
        for (int b = 0; b < n; ++b) {
            float a = spin + 6.2831f * (b + (U(rng) - 0.5f) * 0.4f) / n;
            vec3 dir(std::cos(a), 0, std::sin(a));
            float len = reach * (0.8f + U(rng) * 0.35f);
            float droop = -(0.12f + 0.28f * (1.0f - t)) * len;     // low branches hang more
            vec3 tip = at + dir * len + vec3(0, droop, 0);
            vec3 along = glm::normalize(tip - at);
            vec3 side = glm::normalize(glm::cross(vec3(0, 1, 0), dir));
            if (lod == 0 && t < 0.75f) Tube(out.trunk, {at, at + (tip - at) * 0.55f, tip}, {r0 * 0.25f * (1.0f - t), r0 * 0.14f, 0.02f}, 4, 0.5f);
            float w = (0.55f + len * 0.42f) * sizeMul;
            // a flat sprig lying along the branch, tilted a little outward, and a second one crossed for volume
            vec3 tilt = glm::normalize(side * std::cos(0.35f) + vec3(0, std::sin(0.35f), 0));
            NeedleCard(out.leaves, at + along * 0.15f, along, side, len * 1.08f, w, at);
            if (lod < 2) NeedleCard(out.leaves, at + along * 0.3f + vec3(0, 0.05f, 0), along, tilt, len * 0.9f, w * 0.8f, at);
        }
    }
    // the tip
    vec3 top = axisAt(H);
    for (int k = 0; k < (lod == 2 ? 1 : 3); ++k) {
        float a = k * 2.094f + U(rng);
        vec3 side(std::cos(a), 0, std::sin(a));
        NeedleCard(out.leaves, top - vec3(0, 1.6f, 0), vec3(0, 1, 0), side, 2.2f, 0.9f * sizeMul, top - vec3(0, 3.0f, 0));
    }
    return out;
}

TreeMeshes Bush(uint32_t seed) {
    std::mt19937 rng(seed * 31u + 5u);
    std::uniform_real_distribution<float> U(0.0f, 1.0f);
    TreeMeshes out;
    vec3 c(0, 0.7f, 0);
    int clusters = 5 + (int)(U(rng) * 3);
    for (int i = 0; i < clusters; ++i) {
        vec3 p = c + vec3(U(rng) - 0.5f, U(rng) * 0.6f - 0.2f, U(rng) - 0.5f) * 1.2f;
        LeafCluster(out.leaves, p, 1.1f + U(rng) * 0.6f, 3, rng, c - vec3(0, 0.6f, 0));
    }
    return out;
}

MeshData Fern(uint32_t seed, int fronds) {
    std::mt19937 rng(seed * 131u + 3u);
    std::uniform_real_distribution<float> U(0.0f, 1.0f);
    MeshData m;
    const int S = 6;
    for (int f = 0; f < fronds; ++f) {
        float a = 6.2831f * (f + U(rng) * 0.5f) / fronds;
        vec3 dir(std::cos(a), 0, std::sin(a));
        vec3 side = glm::cross(vec3(0, 1, 0), dir);
        float len = 0.8f + U(rng) * 0.7f, lift = 0.5f + U(rng) * 0.4f;
        uint32_t base = (uint32_t)m.vertices.size();
        for (int i = 0; i <= S; ++i) {
            float t = (float)i / S;
            vec3 p = dir * len * t + vec3(0, std::sin(t * 2.6f) * lift * len * 0.7f, 0);
            float w = 0.22f * len * std::sin(3.1416f * (0.08f + 0.92f * t)) + 0.02f;
            vec3 n = glm::normalize(vec3(0, 1, 0) - dir * std::cos(t * 2.6f) * 0.6f);
            V(m, p - side * w, n, {0, t});
            V(m, p + side * w, n, {1, t});
        }
        for (int i = 0; i < S; ++i) {
            uint32_t a0 = base + i * 2;
            m.indices.insert(m.indices.end(), {a0, a0 + 1, a0 + 3, a0, a0 + 3, a0 + 2});
        }
    }
    return m;
}

MeshData Vines(uint32_t seed) {
    std::mt19937 rng(seed * 977u + 1u);
    std::uniform_real_distribution<float> U(0.0f, 1.0f);
    MeshData m;
    int n = 5 + (int)(U(rng) * 4);
    for (int i = 0; i < n; ++i) {
        float yaw = U(rng) * 3.1416f;
        vec3 right = glm::rotate(vec3(1, 0, 0), yaw, vec3(0, 1, 0));
        vec3 off = vec3(U(rng) - 0.5f, 0, U(rng) - 0.5f) * 1.2f;
        float w = 0.35f + U(rng) * 0.35f, h = 2.0f + U(rng) * 2.5f;
        vec3 nrm = glm::cross(right, vec3(0, 1, 0));
        uint32_t b = (uint32_t)m.vertices.size();
        V(m, off - right * w, nrm, {0, 1});
        V(m, off + right * w, nrm, {1, 1});
        V(m, off + right * w * 0.6f + vec3(0, -h, 0), nrm, {1, 0});
        V(m, off - right * w * 0.6f + vec3(0, -h, 0), nrm, {0, 0});
        m.indices.insert(m.indices.end(), {b, b + 1, b + 2, b, b + 2, b + 3});
    }
    return m;
}

} // namespace ember::proc
