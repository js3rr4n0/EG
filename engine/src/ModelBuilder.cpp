// Builds the models made in the editor's Modeler (see ModelBuilder.h).
#include <ember/ModelBuilder.h>
#include <ember/Assets.h>
#include <ember/Core.h>
#include <ember/Components.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <unordered_map>

using json = nlohmann::json;

namespace ember {

using proc::MeshData;

const char* ModelShapeName(ModelShape s) {
    static const char* names[] = {"Box", "Sphere", "Cylinder", "Cone", "Torus", "Wedge", "Capsule", "Extrude", "Lathe"};
    int i = (int)s;
    return i >= 0 && i < (int)ModelShape::Count ? names[i] : "Box";
}

namespace {

constexpr float kPi = 3.14159265f;

uint32_t AddV(MeshData& m, glm::vec3 p, glm::vec3 n, glm::vec2 uv) {
    m.vertices.push_back({p, n, uv});
    return (uint32_t)m.vertices.size() - 1;
}
void Quad(MeshData& m, uint32_t a, uint32_t b, uint32_t c, uint32_t d) { m.indices.insert(m.indices.end(), {a, b, c, a, c, d}); }

// a box made of res x res grids on each face (dense enough to sculpt), size `size`, rounded edges of radius r
MeshData Box(int res, glm::vec3 size, float r) {
    MeshData m;
    glm::vec3 half = size * 0.5f;
    for (int f = 0; f < 6; ++f) {
        int axis = f / 2;
        float sgn = f % 2 ? -1.0f : 1.0f;
        glm::vec3 n(0.0f);
        n[axis] = sgn;
        glm::vec3 u(0.0f), v(0.0f);
        u[(axis + 1) % 3] = 1.0f;
        v[(axis + 2) % 3] = 1.0f;
        if (sgn < 0) std::swap(u, v);   // keep the winding facing out
        uint32_t base = (uint32_t)m.vertices.size();
        for (int j = 0; j <= res; ++j)
            for (int i = 0; i <= res; ++i) {
                float a = (float)i / res - 0.5f, b = (float)j / res - 0.5f;
                glm::vec3 p = (n * 0.5f + u * a + v * b) * size;
                AddV(m, p, n, {a + 0.5f, b + 0.5f});
            }
        for (int j = 0; j < res; ++j)
            for (int i = 0; i < res; ++i) {
                uint32_t a = base + j * (res + 1) + i;
                Quad(m, a, a + 1, a + res + 2, a + res + 1);
            }
    }
    if (r > 1e-4f) {
        glm::vec3 inner = glm::max(half - r, glm::vec3(0.0f));
        for (auto& vtx : m.vertices) {
            glm::vec3 c = glm::clamp(vtx.position, -inner, inner);
            glm::vec3 d = vtx.position - c;
            if (glm::length(d) > 1e-6f) vtx.position = c + glm::normalize(d) * r;
        }
    }
    return m;
}

// round shapes from a profile spun around Y: (radius, height) points, top to bottom or bottom to top
MeshData Spin(const std::vector<glm::vec2>& prof, int sides, bool capEnds) {
    MeshData m;
    int n = (int)prof.size();
    if (n < 2) return m;
    for (int i = 0; i < n; ++i)
        for (int s = 0; s <= sides; ++s) {
            float a = (float)s / sides * 2.0f * kPi;
            glm::vec3 p(std::cos(a) * prof[i].x, prof[i].y, std::sin(a) * prof[i].x);
            AddV(m, p, glm::vec3(std::cos(a), 0.0f, std::sin(a)), {(float)s / sides, (float)i / (n - 1)});
        }
    for (int i = 0; i + 1 < n; ++i)
        for (int s = 0; s < sides; ++s) {
            uint32_t a = i * (sides + 1) + s, b = a + 1, c = a + sides + 2, d = a + sides + 1;
            // outward winding depends on the profile direction: fix with the face normal below
            m.indices.insert(m.indices.end(), {a, d, c, a, c, b});
        }
    if (capEnds) {
        for (int end = 0; end < 2; ++end) {
            int i = end ? n - 1 : 0;
            if (prof[i].x < 1e-4f) continue;
            uint32_t c = AddV(m, {0.0f, prof[i].y, 0.0f}, {0, end ? 1.0f : -1.0f, 0}, {0.5f, 0.5f});
            uint32_t first = (uint32_t)m.vertices.size();
            for (int s = 0; s <= sides; ++s) {
                float a = (float)s / sides * 2.0f * kPi;
                AddV(m, {std::cos(a) * prof[i].x, prof[i].y, std::sin(a) * prof[i].x}, {0, end ? 1.0f : -1.0f, 0},
                     {0.5f + std::cos(a) * 0.5f, 0.5f + std::sin(a) * 0.5f});
            }
            for (int s = 0; s < sides; ++s) m.indices.insert(m.indices.end(), {c, first + s, first + s + 1});
        }
    }
    // make every triangle face away from the Y axis / ends (profiles can be drawn either way round)
    glm::vec3 centre(0.0f);
    for (auto& v : m.vertices) centre += v.position;
    centre /= (float)std::max<size_t>(1, m.vertices.size());
    for (size_t k = 0; k + 2 < m.indices.size(); k += 3) {
        auto& A = m.vertices[m.indices[k]].position;
        auto& B = m.vertices[m.indices[k + 1]].position;
        auto& C = m.vertices[m.indices[k + 2]].position;
        glm::vec3 fn = glm::cross(B - A, C - A);
        glm::vec3 mid = (A + B + C) / 3.0f;
        glm::vec3 out = mid - glm::vec3(0.0f, mid.y, 0.0f);
        if (glm::length(out) < 1e-4f || std::abs(fn.y) > glm::length(fn) * 0.9f) out = glm::vec3(0.0f, mid.y - centre.y, 0.0f);
        if (glm::dot(fn, out) < 0.0f) std::swap(m.indices[k + 1], m.indices[k + 2]);
    }
    return m;
}

std::vector<glm::vec2> Chaikin(std::vector<glm::vec2> pts, int iterations, bool closed) {
    for (int it = 0; it < iterations && pts.size() >= 3; ++it) {
        std::vector<glm::vec2> out;
        size_t n = pts.size();
        for (size_t i = 0; i < (closed ? n : n - 1); ++i) {
            glm::vec2 a = pts[i], b = pts[(i + 1) % n];
            if (!closed && i == 0) out.push_back(a);
            out.push_back(glm::mix(a, b, 0.25f));
            out.push_back(glm::mix(a, b, 0.75f));
            if (!closed && i == n - 2) out.push_back(b);
        }
        pts = out;
    }
    return pts;
}

// ear clipping: triangles of a simple polygon (indices into pts)
std::vector<int> Triangulate(const std::vector<glm::vec2>& pts) {
    std::vector<int> idx(pts.size()), tris;
    for (size_t i = 0; i < pts.size(); ++i) idx[i] = (int)i;
    float area = 0.0f;
    for (size_t i = 0; i < pts.size(); ++i) { auto& a = pts[i]; auto& b = pts[(i + 1) % pts.size()]; area += a.x * b.y - b.x * a.y; }
    if (area < 0.0f) std::reverse(idx.begin(), idx.end());
    auto cross = [](glm::vec2 a, glm::vec2 b, glm::vec2 c) { return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x); };
    int guard = 0;
    while (idx.size() > 3 && guard++ < 10000) {
        bool clipped = false;
        for (size_t i = 0; i < idx.size(); ++i) {
            int a = idx[(i + idx.size() - 1) % idx.size()], b = idx[i], c = idx[(i + 1) % idx.size()];
            if (cross(pts[a], pts[b], pts[c]) <= 1e-7f) continue;
            bool inside = false;
            for (int k : idx) {
                if (k == a || k == b || k == c) continue;
                glm::vec2 p = pts[k];
                if (cross(pts[a], pts[b], p) >= 0 && cross(pts[b], pts[c], p) >= 0 && cross(pts[c], pts[a], p) >= 0) { inside = true; break; }
            }
            if (inside) continue;
            tris.insert(tris.end(), {a, b, c});
            idx.erase(idx.begin() + i);
            clipped = true;
            break;
        }
        if (!clipped) break;   // not a simple polygon: give up on the rest
    }
    if (idx.size() == 3) tris.insert(tris.end(), {idx[0], idx[1], idx[2]});
    return tris;
}

MeshData Extrude(const std::vector<glm::vec2>& outline, int roundness, int rings) {
    MeshData m;
    std::vector<glm::vec2> pts = Chaikin(outline, roundness, true);
    if (pts.size() < 3) return m;
    std::vector<int> tris = Triangulate(pts);
    for (int face = 0; face < 2; ++face) {   // front (+Z) and back (-Z)
        float z = face ? -0.5f : 0.5f;
        uint32_t base = (uint32_t)m.vertices.size();
        for (auto& p : pts) AddV(m, {p.x, p.y, z}, {0, 0, face ? -1.0f : 1.0f}, {p.x + 0.5f, p.y + 0.5f});
        for (size_t k = 0; k + 2 < tris.size(); k += 3) {
            if (!face) m.indices.insert(m.indices.end(), {base + tris[k], base + tris[k + 1], base + tris[k + 2]});
            else m.indices.insert(m.indices.end(), {base + tris[k], base + tris[k + 2], base + tris[k + 1]});
        }
    }
    // sides, with rings along the depth (sculpting)
    size_t n = pts.size();
    float area = 0.0f;
    for (size_t i = 0; i < n; ++i) { auto& a = pts[i]; auto& b = pts[(i + 1) % n]; area += a.x * b.y - b.x * a.y; }
    uint32_t base = (uint32_t)m.vertices.size();
    for (int r = 0; r <= rings; ++r)
        for (size_t i = 0; i <= n; ++i) {
            glm::vec2 p = pts[i % n];
            AddV(m, {p.x, p.y, 0.5f - (float)r / rings}, {0, 0, 0}, {(float)i / n, (float)r / rings});
        }
    for (int r = 0; r < rings; ++r)
        for (size_t i = 0; i < n; ++i) {
            uint32_t a = base + r * (uint32_t)(n + 1) + (uint32_t)i, b = a + 1, c = a + (uint32_t)n + 2, d = a + (uint32_t)n + 1;
            if (area > 0) m.indices.insert(m.indices.end(), {a, d, c, a, c, b});
            else m.indices.insert(m.indices.end(), {a, b, c, a, c, d});
        }
    return m;
}

// Wedge: a box squeezed into a ramp (high at +Z).
MeshData Wedge(int res, glm::vec3 size) {
    MeshData m = Box(res, glm::vec3(1.0f), 0.0f);
    for (auto& v : m.vertices) {
        glm::vec3 p = v.position;
        p.y = -0.5f + (p.y + 0.5f) * (p.z + 0.5f);
        v.position = p * size;
    }
    return m;
}

// normals averaged over every vertex sharing a position (smooth surfaces without seams)
std::vector<glm::vec3> WeldedNormals(const MeshData& m) {
    struct Key { int x, y, z; bool operator<(const Key& o) const { return std::tie(x, y, z) < std::tie(o.x, o.y, o.z); } };
    auto key = [](const glm::vec3& p) { return Key{(int)std::lround(p.x * 5000.0f), (int)std::lround(p.y * 5000.0f), (int)std::lround(p.z * 5000.0f)}; };
    std::map<Key, glm::vec3> acc;
    for (size_t k = 0; k + 2 < m.indices.size(); k += 3) {
        const auto& a = m.vertices[m.indices[k]].position;
        const auto& b = m.vertices[m.indices[k + 1]].position;
        const auto& c = m.vertices[m.indices[k + 2]].position;
        glm::vec3 n = glm::cross(b - a, c - a);
        for (int i = 0; i < 3; ++i) acc[key(m.vertices[m.indices[k + i]].position)] += n;
    }
    std::vector<glm::vec3> out(m.vertices.size());
    for (size_t i = 0; i < m.vertices.size(); ++i) {
        glm::vec3 n = acc[key(m.vertices[i].position)];
        out[i] = glm::length(n) > 1e-10f ? glm::normalize(n) : glm::vec3(0, 1, 0);
    }
    return out;
}

bool SmoothShape(const ModelPart& p) {
    switch (p.shape) {
    case ModelShape::Box: return p.bevel > 0.01f;
    case ModelShape::Sphere: case ModelShape::Torus: case ModelShape::Capsule: case ModelShape::Lathe: return true;
    case ModelShape::Cylinder: case ModelShape::Cone: return p.sides >= 10;
    case ModelShape::Extrude: return p.roundness > 0;
    default: return false;
    }
}

MeshData PartMesh(const ModelPart& p, int detail) {
    int res = 4 + 4 * detail;
    int sides = std::clamp(p.sides, 3, 96);
    glm::vec3 s = glm::max(glm::abs(p.scale), glm::vec3(0.001f));
    MeshData m;
    switch (p.shape) {
    case ModelShape::Box: {
        float r = std::clamp(p.bevel, 0.0f, 0.5f) * std::min(s.x, std::min(s.y, s.z));
        return Box(res, s, r);
    }
    case ModelShape::Sphere: m = proc::Sphere(std::max(sides, 8 * detail + 8), std::max(sides / 2, 6 * detail + 6)); break;
    case ModelShape::Cylinder: case ModelShape::Cone: {
        float top = p.shape == ModelShape::Cone ? std::clamp(p.taper, 0.0f, 1.0f) * 0.5f : 0.5f;
        std::vector<glm::vec2> prof;
        int rings = 2 + 2 * detail;
        for (int i = 0; i <= rings; ++i) { float t = (float)i / rings; prof.push_back({glm::mix(0.5f, top, t), -0.5f + t}); }
        m = Spin(prof, sides, true);
        break;
    }
    case ModelShape::Torus: {
        float t = std::clamp(p.thickness, 0.02f, 0.25f), R = 0.5f - t;
        int ring = std::max(8, sides / 2);
        for (int i = 0; i <= sides; ++i)
            for (int j = 0; j <= ring; ++j) {
                float a = (float)i / sides * 2 * kPi, b = (float)j / ring * 2 * kPi;
                glm::vec3 c(std::cos(a) * R, 0.0f, std::sin(a) * R);
                glm::vec3 n(std::cos(a) * std::cos(b), std::sin(b), std::sin(a) * std::cos(b));
                AddV(m, c + n * t, n, {(float)i / sides, (float)j / ring});
            }
        for (int i = 0; i < sides; ++i)
            for (int j = 0; j < ring; ++j) {
                uint32_t a = i * (ring + 1) + j, b = a + 1, c = a + ring + 2, d = a + ring + 1;
                m.indices.insert(m.indices.end(), {a, b, c, a, c, d});
            }
        // outward winding check on the first triangle
        auto& A = m.vertices[m.indices[0]];
        glm::vec3 fn = glm::cross(m.vertices[m.indices[1]].position - A.position, m.vertices[m.indices[2]].position - A.position);
        if (glm::dot(fn, A.normal) < 0.0f)
            for (size_t k = 0; k + 2 < m.indices.size(); k += 3) std::swap(m.indices[k + 1], m.indices[k + 2]);
        break;
    }
    case ModelShape::Wedge: return Wedge(res, s);
    case ModelShape::Capsule: {
        std::vector<glm::vec2> prof;
        int cap = 4 + 2 * detail;
        float r = 0.5f * std::min(1.0f, s.x / std::max(s.y, 0.001f));   // round ends of the capsule's own width
        for (int i = 0; i <= cap; ++i) { float a = -kPi * 0.5f + kPi * 0.5f * i / cap; prof.push_back({std::cos(a) * 0.5f, -0.5f + r + std::sin(a) * r}); }
        for (int i = 0; i <= cap; ++i) { float a = kPi * 0.5f * i / cap; prof.push_back({std::cos(a) * 0.5f, 0.5f - r + std::sin(a) * r}); }
        m = Spin(prof, sides, false);
        break;
    }
    case ModelShape::Extrude: {
        std::vector<glm::vec2> o = p.outline;
        if (o.size() < 3) o = {{-0.5f, -0.5f}, {0.5f, -0.5f}, {0.0f, 0.5f}};
        m = Extrude(o, std::clamp(p.roundness, 0, 4), 1 + detail);
        break;
    }
    case ModelShape::Lathe: {
        std::vector<glm::vec2> o = p.outline;
        if (o.size() < 2) o = {{0.0f, -0.5f}, {0.35f, -0.5f}, {0.5f, -0.1f}, {0.25f, 0.3f}, {0.3f, 0.5f}};
        for (auto& v : o) v.x = std::max(0.0f, v.x);
        m = Spin(Chaikin(o, std::clamp(p.roundness, 0, 4), false), sides, true);
        break;
    }
    default: m = Box(res, s, 0.0f); return m;
    }
    for (auto& v : m.vertices) v.position *= s;
    return m;
}

}   // namespace

BuiltModel BuildModel(const ModelDesc& desc) {
    BuiltModel out;
    MeshData& all = out.merged;
    std::vector<int> vertPart;
    int detail = std::clamp(desc.detail, 1, 4);
    for (int pi = 0; pi < (int)desc.parts.size(); ++pi) {
        const ModelPart& p = desc.parts[pi];
        MeshData m = PartMesh(p, detail);
        glm::mat4 t = glm::translate(glm::mat4(1.0f), p.position) * glm::toMat4(glm::quat(glm::radians(p.rotation)));
        uint32_t base = (uint32_t)all.vertices.size();
        for (auto& v : m.vertices) {
            v.position = glm::vec3(t * glm::vec4(v.position, 1.0f));
            all.vertices.push_back(v);
            vertPart.push_back(pi);
        }
        for (uint32_t i : m.indices) all.indices.push_back(base + i);
        for (size_t k = 0; k < m.indices.size() / 3; ++k) out.triPart.push_back(pi);
    }
    if (all.vertices.empty()) return out;
    // sculpting: vertices move along the smooth normal, so copies at seams move together (no cracks)
    std::vector<SculptStroke> strokes;
    for (auto& s : desc.sculpt) {
        strokes.push_back(s);
        if (desc.mirror && std::abs(s.position.x) > s.radius * 0.05f) { SculptStroke m = s; m.position.x = -m.position.x; strokes.push_back(m); }
    }
    if (!strokes.empty()) {
        std::vector<glm::vec3> n = WeldedNormals(all);
        for (auto& st : strokes) {
            float r = std::max(st.radius, 1e-3f);
            glm::vec3 avgN(0.0f), avgP(0.0f);
            float wsum = 0.0f;
            if (st.mode >= 2)
                for (size_t i = 0; i < all.vertices.size(); ++i) {
                    float d = glm::length(all.vertices[i].position - st.position);
                    if (d >= r) continue;
                    float w = 1.0f - d / r;
                    avgN += n[i] * w;
                    avgP += all.vertices[i].position * w;
                    wsum += w;
                }
            if (wsum > 0.0f) { avgP /= wsum; avgN = glm::length(avgN) > 1e-6f ? glm::normalize(avgN) : glm::vec3(0, 1, 0); }
            for (size_t i = 0; i < all.vertices.size(); ++i) {
                glm::vec3& pos = all.vertices[i].position;
                float d = glm::length(pos - st.position);
                if (d >= r) continue;
                float x = d / r, w = (1.0f - x * x) * (1.0f - x * x);
                switch (st.mode) {
                case 0: pos += n[i] * st.strength * w; break;
                case 1: pos -= n[i] * st.strength * w; break;
                case 2: pos += (avgP - pos) * std::min(1.0f, st.strength * 8.0f) * w; break;
                case 3: pos += avgN * glm::dot(avgP - pos, avgN) * std::min(1.0f, st.strength * 8.0f) * w; break;
                }
            }
        }
    }
    // normals: smooth parts averaged over shared positions, the others per face
    all.RecalculateNormals();
    std::vector<glm::vec3> welded = WeldedNormals(all);
    for (size_t i = 0; i < all.vertices.size(); ++i)
        if (SmoothShape(desc.parts[vertPart[i]])) all.vertices[i].normal = welded[i];
    // painting: each triangle takes the colour of the last stroke that covers it
    size_t triCount = all.indices.size() / 3;
    std::vector<int> triPaint(triCount, -1);
    std::vector<PaintStroke> paints;
    for (auto& s : desc.paint) {
        paints.push_back(s);
        if (desc.mirror && std::abs(s.position.x) > s.radius * 0.05f) { PaintStroke m = s; m.position.x = -m.position.x; paints.push_back(m); }
    }
    if (!paints.empty())
        for (size_t t = 0; t < triCount; ++t) {
            glm::vec3 c = (all.vertices[all.indices[t * 3]].position + all.vertices[all.indices[t * 3 + 1]].position +
                           all.vertices[all.indices[t * 3 + 2]].position) / 3.0f;
            for (int s = (int)paints.size() - 1; s >= 0; --s)
                if (glm::length(c - paints[s].position) < paints[s].radius) { triPaint[t] = s; break; }
        }
    // one render part per (part material, paint colour)
    std::map<std::pair<int, int>, int> groups;   // (part, colour key) -> index in out.parts
    std::vector<std::unordered_map<uint32_t, uint32_t>> remap;
    auto colourKey = [&](int s) {
        if (s < 0) return -1;
        glm::ivec3 q = glm::ivec3(glm::clamp(paints[s].color, 0.0f, 1.0f) * 63.0f);
        return q.x * 4096 + q.y * 64 + q.z;
    };
    for (size_t t = 0; t < triCount; ++t) {
        int part = out.triPart[t];
        int ck = colourKey(triPaint[t]);
        auto key = std::make_pair(part, ck);
        auto it = groups.find(key);
        if (it == groups.end()) {
            const ModelPart& mp = desc.parts[part];
            Material mat;
            glm::vec3 col = triPaint[t] >= 0 ? paints[triPaint[t]].color : mp.color;
            mat.color = glm::vec4(col, 1.0f);
            mat.roughness = mp.roughness;
            mat.metallic = mp.metallic;
            mat.emissive = mp.emissive;
            if (!mp.texture.empty()) mat.albedo = Assets::GetTexture(mp.texture).get();
            if (!mp.normalMap.empty()) mat.normal = Assets::GetTexture(mp.normalMap).get();
            it = groups.emplace(key, (int)out.parts.size()).first;
            out.parts.push_back({MeshData{}, mat});
            remap.emplace_back();
        }
        MeshData& dst = out.parts[it->second].mesh;
        auto& rm = remap[it->second];
        for (int k = 0; k < 3; ++k) {
            uint32_t src = all.indices[t * 3 + k];
            auto f = rm.find(src);
            if (f == rm.end()) { f = rm.emplace(src, (uint32_t)dst.vertices.size()).first; dst.vertices.push_back(all.vertices[src]); }
            dst.indices.push_back(f->second);
        }
    }
    return out;
}

// ------------------------------------------------------------------ files ---
static json V3(const glm::vec3& v) { return json::array({v.x, v.y, v.z}); }
static glm::vec3 R3(const json& j, glm::vec3 def) {
    if (!j.is_array() || j.size() < 3) return def;
    return {j[0].get<float>(), j[1].get<float>(), j[2].get<float>()};
}

bool SaveModelDesc(const std::string& fullPath, const ModelDesc& d) {
    json j;
    j["format"] = "ember-model";
    j["detail"] = d.detail;
    j["mirror"] = d.mirror;
    json parts = json::array();
    for (auto& p : d.parts) {
        json o = {{"name", p.name}, {"shape", ModelShapeName(p.shape)}, {"position", V3(p.position)}, {"rotation", V3(p.rotation)},
                  {"scale", V3(p.scale)}, {"color", V3(p.color)}, {"roughness", p.roughness}, {"metallic", p.metallic},
                  {"emissive", V3(p.emissive)}, {"bevel", p.bevel}, {"thickness", p.thickness}, {"taper", p.taper}, {"sides", p.sides},
                  {"roundness", p.roundness}};
        if (!p.texture.empty()) o["texture"] = p.texture;
        if (!p.normalMap.empty()) o["normalMap"] = p.normalMap;
        if (!p.outline.empty()) {
            json ol = json::array();
            for (auto& v : p.outline) ol.push_back({v.x, v.y});
            o["outline"] = ol;
        }
        parts.push_back(o);
    }
    j["parts"] = parts;
    json sc = json::array();
    for (auto& s : d.sculpt) sc.push_back({s.position.x, s.position.y, s.position.z, s.radius, s.strength, s.mode});
    j["sculpt"] = sc;
    json pa = json::array();
    for (auto& s : d.paint) pa.push_back({s.position.x, s.position.y, s.position.z, s.radius, s.color.r, s.color.g, s.color.b});
    j["paint"] = pa;
    std::ofstream f(fullPath);
    if (!f) return false;
    f << j.dump(1);
    return (bool)f;
}

bool LoadModelDesc(const std::string& path, ModelDesc& d) {
    std::ifstream f(AssetPath(path));
    if (!f) return false;
    json j = json::parse(f, nullptr, false);
    if (j.is_discarded() || !j.is_object()) return false;
    d = ModelDesc();
    d.detail = j.value("detail", 2);
    d.mirror = j.value("mirror", false);
    if (j.contains("parts"))
        for (auto& o : j["parts"]) {
            ModelPart p;
            p.name = o.value("name", "");
            std::string shape = o.value("shape", "Box");
            for (int s = 0; s < (int)ModelShape::Count; ++s) if (shape == ModelShapeName((ModelShape)s)) p.shape = (ModelShape)s;
            p.position = R3(o.value("position", json()), glm::vec3(0.0f));
            p.rotation = R3(o.value("rotation", json()), glm::vec3(0.0f));
            p.scale = R3(o.value("scale", json()), glm::vec3(1.0f));
            p.color = R3(o.value("color", json()), glm::vec3(0.8f));
            p.emissive = R3(o.value("emissive", json()), glm::vec3(0.0f));
            p.roughness = o.value("roughness", 0.6f);
            p.metallic = o.value("metallic", 0.0f);
            p.bevel = o.value("bevel", 0.0f);
            p.thickness = o.value("thickness", 0.25f);
            p.taper = o.value("taper", 0.0f);
            p.sides = o.value("sides", 24);
            p.roundness = o.value("roundness", 1);
            p.texture = o.value("texture", "");
            p.normalMap = o.value("normalMap", "");
            if (o.contains("outline"))
                for (auto& v : o["outline"]) if (v.is_array() && v.size() >= 2) p.outline.push_back({v[0].get<float>(), v[1].get<float>()});
            d.parts.push_back(p);
        }
    if (j.contains("sculpt"))
        for (auto& s : j["sculpt"])
            if (s.is_array() && s.size() >= 6) d.sculpt.push_back({{s[0].get<float>(), s[1].get<float>(), s[2].get<float>()}, s[3].get<float>(), s[4].get<float>(), s[5].get<int>()});
    if (j.contains("paint"))
        for (auto& s : j["paint"])
            if (s.is_array() && s.size() >= 7)
                d.paint.push_back({{s[0].get<float>(), s[1].get<float>(), s[2].get<float>()}, s[3].get<float>(), {s[4].get<float>(), s[5].get<float>(), s[6].get<float>()}});
    return true;
}

}   // namespace ember
