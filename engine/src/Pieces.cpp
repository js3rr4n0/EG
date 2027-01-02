// 4.2: small loose things. Hundreds of packing peanuts or shavings in a box (PiecesComponent), and models that turn into
// another one made of the same points, like a sheet of paper that is crumpled (MorphComponent).
#include "ember/Scene.h"
#include "ember/Assets.h"
#include "ember/Core.h"
#include "ember/Model.h"
#include "ember/Renderer.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <numeric>

namespace ember {

// ------------------------------------------------------------------ morphs ---
namespace {
struct MeshCopy { std::vector<Vertex> v; std::vector<uint32_t> i; std::vector<int> island; int islands = 0; };
const MeshCopy& CopyOf(const Mesh* m) {
    static std::map<uint64_t, MeshCopy> copies;
    auto& c = copies[m->Uid()];
    if (c.v.empty()) m->ReadBack(c.v, c.i);
    return c;
}
// the pieces of a mesh that do not touch each other
const MeshCopy& IslandsOf(const Mesh* m) {
    auto& c = const_cast<MeshCopy&>(CopyOf(m));
    if (c.islands || c.v.empty()) return c;
    std::vector<int> up(c.v.size());
    std::iota(up.begin(), up.end(), 0);
    auto root = [&](int a) { while (up[a] != a) a = up[a] = up[up[a]]; return a; };
    std::map<std::tuple<int, int, int>, int> same;   // points in the same place belong together
    for (size_t k = 0; k < c.v.size(); ++k) {
        auto q = glm::ivec3(glm::round(c.v[k].position * 20000.0f));
        auto [it, fresh] = same.emplace(std::make_tuple(q.x, q.y, q.z), (int)k);
        if (!fresh) up[root((int)k)] = root(it->second);
    }
    for (size_t k = 0; k + 2 < c.i.size(); k += 3) { up[root(c.i[k + 1])] = root(c.i[k]); up[root(c.i[k + 2])] = root(c.i[k]); }
    std::map<int, int> names;
    c.island.resize(c.v.size());
    for (size_t k = 0; k < c.v.size(); ++k) c.island[k] = names.emplace(root((int)k), (int)names.size()).first->second;
    c.islands = std::max(1, (int)names.size());
    return c;
}
}   // namespace

void Scene::MakeMorph(const Model& model, const std::string& name, MorphComponent& m) {
    float k = glm::clamp(m.amount, 0.0f, 1.0f);
    std::string from = name + "|" + m.to;
    if (m.madeFrom == from && std::abs(m.made - k) < 0.002f) return;
    bool fresh = m.madeFrom != from;
    m.madeFrom = from;
    m.made = k;
    if (fresh) m.meshes.assign(model.meshes.size(), nullptr);
    Model* other = m.to == "pop" ? nullptr : Assets::GetModel(m.to);
    for (size_t i = 0; i < model.meshes.size(); ++i) {
        const Mesh* a = model.meshes[i].mesh.get();
        if (!a || a->Skinned()) continue;
        std::vector<Vertex> out;
        const MeshCopy* base = nullptr;
        if (m.to == "pop") {
            auto& c = IslandsOf(a);
            base = &c;
            if (c.islands < 8) continue;   // the film itself stays
            out = c.v;
            std::vector<float> low(c.islands, 1e9f);
            for (size_t q = 0; q < out.size(); ++q) low[c.island[q]] = std::min(low[c.island[q]], out[q].position.y);
            for (size_t q = 0; q < out.size(); ++q) {
                float when = std::fmod(std::sin(c.island[q] * 12.9898f) * 43758.547f, 1.0f);
                if (std::abs(when) > k) continue;
                out[q].position.y = low[c.island[q]] + (out[q].position.y - low[c.island[q]]) * 0.12f;
                out[q].normal = glm::normalize(out[q].normal * glm::vec3(0.35f, 1.0f, 0.35f) + glm::vec3(0, 1e-4f, 0));
            }
        } else {
            if (!other || i >= other->meshes.size()) continue;
            auto& c = CopyOf(a);
            auto& d = CopyOf(other->meshes[i].mesh.get());
            base = &c;
            if (c.v.size() != d.v.size()) { if (fresh) EMBER_WARN("'%s' and '%s' are not made of the same points", name.c_str(), m.to.c_str()); continue; }
            out.resize(c.v.size());
            for (size_t q = 0; q < out.size(); ++q) {
                out[q].position = glm::mix(c.v[q].position, d.v[q].position, k);
                glm::vec3 n = glm::mix(c.v[q].normal, d.v[q].normal, k);
                out[q].normal = glm::length(n) > 1e-4f ? glm::normalize(n) : c.v[q].normal;
                out[q].uv = c.v[q].uv;
            }
        }
        if (!m.meshes[i]) m.meshes[i] = std::make_shared<Mesh>(out, base->i);
        else m.meshes[i]->UpdateVertices(out);
    }
}

// ------------------------------------------------------------------ pieces ---
static float Noise01(uint32_t n) { n = (n << 13) ^ n; return ((n * (n * n * 15731u + 789221u) + 1376312589u) & 0x7fffffffu) / 2147483648.0f; }

static void Settle(PiecesComponent& c, float dt, const glm::vec3& g, int steps) {
    const float r = c.radius, d2 = r * 2.0f;
    const glm::vec3 half(c.box.x * 0.5f - r, 0.0f, c.box.z * 0.5f - r);
    const int nx = std::max(1, (int)(c.box.x / d2) + 2), nz = std::max(1, (int)(c.box.z / d2) + 2), ny = 64;
    static std::vector<int> head, next;
    auto cell = [&](const glm::vec3& p) {
        int x = std::clamp((int)((p.x + c.box.x * 0.5f) / d2) + 1, 0, nx - 1), z = std::clamp((int)((p.z + c.box.z * 0.5f) / d2) + 1, 0, nz - 1);
        int y = std::clamp((int)((p.y - c.floor) / d2) + 1, 0, ny - 1);
        return (y * nz + z) * nx + x;
    };
    static std::vector<glm::vec3> old;
    float h = dt / steps;
    for (int s = 0; s < steps; ++s) {
        old.resize(c.pieces.size());
        for (size_t i = 0; i < c.pieces.size(); ++i) {
            auto& q = c.pieces[i];
            old[i] = q.p;
            if (q.away) continue;
            q.v += g * h;
            float l = glm::length(q.v);
            if (l > 3.0f) q.v *= 3.0f / l;
            q.p += q.v * h;
        }
        for (int it = 0; it < 3; ++it) {
            head.assign((size_t)nx * nz * ny, -1);
            next.assign(c.pieces.size(), -1);
            for (size_t i = 0; i < c.pieces.size(); ++i) if (!c.pieces[i].away) { int k = cell(c.pieces[i].p); next[i] = head[k]; head[k] = (int)i; }
            for (size_t i = 0; i < c.pieces.size(); ++i) {
                auto& a = c.pieces[i];
                if (a.away) continue;
                int k = cell(a.p);
                for (int dy = -1; dy <= 1; ++dy) for (int dz = -1; dz <= 1; ++dz) for (int dx = -1; dx <= 1; ++dx) {
                    int n = k + (dy * nz + dz) * nx + dx;
                    if (n < 0 || n >= (int)head.size()) continue;
                    for (int j = head[n]; j >= 0; j = next[j]) {
                        if (j <= (int)i) continue;
                        auto& b = c.pieces[j];
                        glm::vec3 v = b.p - a.p;
                        float l = glm::dot(v, v);
                        if (l >= d2 * d2) continue;
                        l = std::sqrt(l);
                        glm::vec3 m = l > 1e-6f ? v / l : glm::vec3(0, 1, 0);
                        float deep = (d2 - l) * 0.5f;
                        a.p -= m * deep;
                        b.p += m * deep;
                    }
                }
                for (auto& o : c.bodies) {   // what lies among them: a box with round edges
                    glm::quat inv = glm::conjugate(o.turn);
                    glm::vec3 q = inv * (a.p - o.at), w = glm::abs(q) - o.half;
                    float in = std::max(w.x, std::max(w.y, w.z));
                    if (in >= r) continue;
                    glm::vec3 n;
                    float deep;
                    if (in > 0.0f) { glm::vec3 out = glm::max(w, glm::vec3(0.0f)); float l = glm::length(out); if (l >= r) continue; n = out / std::max(l, 1e-6f) * glm::sign(q); deep = r - l; }
                    else {
                        // inside: sideways or up, never down
                        float up = q.y > 0.0f ? -w.y : 1e9f;
                        if (up <= -w.x && up <= -w.z) { n = {0, 1, 0}; deep = up + r; }
                        else if (-w.x < -w.z) { n = {q.x < 0 ? -1.0f : 1.0f, 0, 0}; deep = -w.x + r; }
                        else { n = {0, 0, q.z < 0 ? -1.0f : 1.0f}; deep = -w.z + r; }
                    }
                    a.p += o.turn * (n * std::min(deep, r * 0.8f));
                }
                if (a.p.y < c.box.y || c.lid) {   // the cardboard
                    a.p.x = glm::clamp(a.p.x, -half.x, half.x);
                    a.p.z = glm::clamp(a.p.z, -half.z, half.z);
                }
                a.p.y = std::max(a.p.y, c.floor + r);
                if (c.lid) a.p.y = std::min(a.p.y, std::max(c.floor + r, c.box.y - r));
            }
        }
        for (size_t i = 0; i < c.pieces.size(); ++i) {
            auto& q = c.pieces[i];
            if (q.away) continue;
            glm::vec3 v = (q.p - old[i]) / h;
            bool touching = glm::length(v - q.v) > 0.02f;
            glm::vec3 was = q.v;
            q.v = touching ? v * 0.55f : v * 0.995f;
            if (touching) q.turn = glm::normalize(glm::quat(glm::vec3(was.z, 0.0f, -was.x) * (h / r) * 0.6f) * q.turn);
            else q.turn = glm::normalize(glm::quat(glm::vec3(was.z + 0.5f, was.x, -was.x) * (h / r) * 0.4f) * q.turn);
        }
    }
}

// the top of the pile is bright, what lies deep is dark
static void Shade(PiecesComponent& c) {
    const float w = c.radius * 4.0f;
    int nx = std::max(1, (int)(c.box.x / w) + 1), nz = std::max(1, (int)(c.box.z / w) + 1);
    std::vector<float> top((size_t)nx * nz, c.floor);
    auto at = [&](const glm::vec3& p) { return (size_t)std::clamp((int)((p.z + c.box.z * 0.5f) / w), 0, nz - 1) * nx + std::clamp((int)((p.x + c.box.x * 0.5f) / w), 0, nx - 1); };
    for (auto& q : c.pieces) if (!q.away) { float& t = top[at(q.p)]; t = std::max(t, q.p.y); }
    for (auto& q : c.pieces) q.shade = q.away ? 1.0f : glm::mix(0.34f, 1.0f, glm::smoothstep(c.radius * 3.4f, c.radius * 0.4f, top[at(q.p)] - q.p.y));
}

void Scene::UpdatePieces(float dt) {
    dt = std::min(dt, 0.05f);
    for (auto [e, c, tf] : m_registry.view<PiecesComponent, TransformComponent>().each()) {
        glm::mat4 world = tf.Matrix();
        glm::quat turn(glm::radians(tf.rotation));
        float scale = std::max(tf.scale.x, 1e-4f);
        if (c.pieces.empty() && c.count > 0) {   // poured in
            c.pieces.resize(std::min(c.count, 2000));
            float d2 = c.radius * 2.02f;
            int nx = std::max(1, (int)((c.box.x - c.radius * 2) / d2)), nz = std::max(1, (int)((c.box.z - c.radius * 2) / d2));
            for (size_t i = 0; i < c.pieces.size(); ++i) {
                auto& q = c.pieces[i];
                int layer = (int)i / (nx * nz), in = (int)i % (nx * nz);
                float a = Noise01((uint32_t)i * 3 + 1), b = Noise01((uint32_t)i * 3 + 2), g = Noise01((uint32_t)i * 3 + 3);
                q.p = {((in % nx) - (nx - 1) * 0.5f) * d2 + (a - 0.5f) * c.radius, c.floor + c.radius + layer * d2 * 1.05f, ((in / nx) - (nz - 1) * 0.5f) * d2 + (b - 0.5f) * c.radius};
                q.v = glm::vec3(0.0f);
                q.turn = glm::normalize(glm::quat(a - 0.5f, b - 0.5f, g - 0.5f, 0.3f));
                q.kind = c.meshes.empty() ? 0 : (int)(g * 97) % (int)c.meshes.size();
            }
            Settle(c, 0.5f, {0, -9.8f, 0}, 42);
            c.was = world;
        }
        if (c.hidden || tf.position.y < -5.0f) { c.was = world; continue; }
        // the box moved: they stay behind a little and knock each other
        float shaken = 0.0f;
        if (c.was[3][3] != 0.0f && c.was != world) {
            glm::mat4 m = glm::inverse(world) * c.was;
            for (auto& q : c.pieces) {
                if (q.away) continue;
                glm::vec3 to = glm::vec3(m * glm::vec4(q.p, 1.0f)) - q.p;
                float l = glm::length(to);
                shaken = std::max(shaken, l);
                if (l > 1e-5f) { glm::vec3 go = to * (std::min(l, c.radius * 0.8f) / l) * 0.35f; q.p += go; q.v += go * 14.0f; }
            }
        }
        c.was = world;
        size_t key = c.bodies.size();
        for (auto& b : c.bodies) for (int k = 0; k < 3; ++k) key = key * 31 + (size_t)(long)std::lround(b.at[k] * 2000.0f) * 7 + (size_t)(long)std::lround(b.half[k] * 2000.0f);
        key = key * 31 + (size_t)(c.lid ? 1 : 0) + (size_t)(long)std::lround(c.floor * 2000.0f) * 5 + (size_t)(long)std::lround(c.box.y * 1000.0f) * 11;
        bool pushed = false;
        for (auto& h : c.push) {
            glm::vec3 at = glm::vec3(glm::inverse(world) * glm::vec4(glm::vec3(h), 1.0f));
            for (auto& q : c.pieces) {
                if (q.away) continue;
                glm::vec3 v = q.p - at;
                float l = glm::length(v), need = h.w / scale + c.radius;
                if (l < need && l > 1e-5f) { glm::vec3 n = v / l; n.y = std::max(n.y, 0.05f); q.p += n * std::min(need - l, c.radius); q.v += n * 0.5f; pushed = true; }
            }
        }
        c.push.clear();
        if (shaken > c.radius * 0.02f || pushed || key != c.bodyKey) c.calm = 0.0f; else c.calm += dt;
        c.bodyKey = key;
        if (c.calm < 1.2f) {
            Settle(c, dt, glm::inverse(turn) * glm::vec3(0, -9.8f, 0), dt > 0.02f ? 3 : 2);
            Shade(c);
        }
        // over the edge: they belong to the room now
        for (auto& q : c.pieces) {
            if (!q.away) {
                if (c.lid || q.p.y < c.box.y + c.radius * 0.5f || (std::abs(q.p.x) < c.box.x * 0.5f + c.radius * 0.6f && std::abs(q.p.z) < c.box.z * 0.5f + c.radius * 0.6f)) continue;
                q.v = turn * q.v;
                q.p = glm::vec3(world * glm::vec4(q.p, 1.0f));
                q.turn = turn * q.turn;
                q.away = true; q.still = false; q.shade = 1.0f;
            }
            if (q.still) continue;
            q.v.y -= 9.8f * dt;
            q.v *= 0.995f;
            glm::vec3 to = q.p + q.v * dt;
            RayHit hit;
            if (q.v.y < 0.0f && Raycast(q.p + glm::vec3(0, 0.03f, 0), {0, -1, 0}, 0.03f + c.radius - q.v.y * dt, hit, Player())) {
                to.y = hit.point.y + c.radius * 0.8f;
                if (q.v.y > -0.5f) { q.still = true; q.v = glm::vec3(0.0f); }
                else q.v = {q.v.x * 0.6f, -q.v.y * 0.28f, q.v.z * 0.6f};
            }
            q.turn = glm::normalize(glm::quat(glm::vec3(q.v.z, 0.0f, -q.v.x) * (dt / c.radius) * 0.7f) * q.turn);
            q.p = to;
            if (q.p.y < -4.0f) { q.still = true; }
        }
    }
}

void Scene::SubmitPieces() {
    static std::map<entt::entity, std::vector<std::vector<InstanceData>>> lists;   // must live until the frame is drawn
    for (auto it = lists.begin(); it != lists.end();) if (!m_registry.valid(it->first) || !m_registry.all_of<PiecesComponent>(it->first)) it = lists.erase(it); else ++it;
    for (auto [e, c, tf, tag] : m_registry.view<PiecesComponent, TransformComponent, TagComponent>().each()) {
        if (!tag.active || c.pieces.empty() || c.meshes.empty()) continue;
        glm::mat4 world = tf.Matrix();
        auto& out = lists[e];
        out.assign(c.meshes.size(), {});
        glm::vec3 lo(1e9f), hi(-1e9f);
        glm::vec3 burnt = glm::mix(glm::vec3(1.0f), glm::vec3(0.07f, 0.06f, 0.055f), glm::clamp(c.burnt, 0.0f, 1.0f));
        for (auto& q : c.pieces) {
            if (!q.away && c.hidden) continue;
            glm::mat4 m = glm::translate(glm::mat4(1.0f), q.p) * glm::toMat4(q.turn) * glm::scale(glm::mat4(1.0f), glm::vec3(c.size));
            if (!q.away) m = world * m;
            out[q.kind].push_back({m, glm::vec4(burnt * q.shade, 1.0f)});
            lo = glm::min(lo, glm::vec3(m[3])); hi = glm::max(hi, glm::vec3(m[3]));
        }
        for (size_t k = 0; k < c.meshes.size(); ++k) {
            if (out[k].empty()) continue;
            Model* model = Assets::GetModel(c.meshes[k]);
            if (!model) continue;
            glm::vec3 pad(model->Radius() * c.size + 0.02f);
            for (auto& sm : model->meshes) {
                Material mat = sm.material >= 0 && sm.material < (int)model->materials.size() ? model->materials[sm.material].material : Material{};
                Renderer::SubmitInstances(sm.mesh.get(), mat, out[k].data(), (int)out[k].size(), false, lo - pad, hi + pad);
            }
        }
    }
}

} // namespace ember
