// Path tracer scene: per-mesh BVHs (cached) + a top-level BVH over the objects in range, uploaded as
// texture buffers (RGBA32F) for the photo-mode fragment shader. See PathTracer.h.
#include "PathTracer.h"
#include "ember/Core.h"

#include <glad/gl.h>
#include <glm/gtc/matrix_inverse.hpp>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <numeric>
#include <unordered_map>

namespace ember::pt {

// ------------------------------------------------------------------ BVH ---
struct Node { glm::vec3 bmin; int32_t a; glm::vec3 bmax; int32_t b; };   // leaf: a = first, b = count; inner: a = left, b = 0
static_assert(sizeof(Node) == 32, "two RGBA32F texels per node");

struct Box {
    glm::vec3 mn{1e30f}, mx{-1e30f};
    void Grow(const glm::vec3& p) { mn = glm::min(mn, p); mx = glm::max(mx, p); }
    void Grow(const Box& b) { mn = glm::min(mn, b.mn); mx = glm::max(mx, b.mx); }
    bool Valid() const { return mx.x >= mn.x; }
    float Area() const {
        if (!Valid()) return 0.0f;
        glm::vec3 d = mx - mn;
        return d.x * d.y + d.y * d.z + d.z * d.x;
    }
};

// Binned surface-area-heuristic build. `order` receives the primitive order the leaves refer to.
static void BuildBvh(const std::vector<Box>& boxes, std::vector<Node>& nodes, std::vector<uint32_t>& order, uint32_t maxLeaf) {
    const uint32_t n = (uint32_t)boxes.size();
    order.resize(n);
    std::iota(order.begin(), order.end(), 0u);
    nodes.clear();
    if (n == 0) return;
    nodes.reserve(n * 2);
    std::vector<glm::vec3> cent(n);
    for (uint32_t i = 0; i < n; ++i) cent[i] = (boxes[i].mn + boxes[i].mx) * 0.5f;
    struct Task { int node; uint32_t first, count; };
    std::vector<Task> stack;
    nodes.push_back({});
    stack.push_back({0, 0, n});
    constexpr int kBins = 16;
    while (!stack.empty()) {
        Task t = stack.back();
        stack.pop_back();
        Box b, cb;
        for (uint32_t i = t.first; i < t.first + t.count; ++i) { b.Grow(boxes[order[i]]); cb.Grow(cent[order[i]]); }
        nodes[t.node].bmin = b.mn;
        nodes[t.node].bmax = b.mx;
        auto makeLeaf = [&] { nodes[t.node].a = (int32_t)t.first; nodes[t.node].b = (int32_t)t.count; };
        if (t.count <= maxLeaf) { makeLeaf(); continue; }
        int bestAxis = -1, bestSplit = 0;
        float bestCost = 1e30f;
        for (int axis = 0; axis < 3; ++axis) {
            float lo = cb.mn[axis], hi = cb.mx[axis];
            if (hi - lo < 1e-7f) continue;
            Box bins[kBins];
            uint32_t cnt[kBins] = {};
            float scale = kBins / (hi - lo);
            for (uint32_t i = t.first; i < t.first + t.count; ++i) {
                int k = std::min(kBins - 1, (int)((cent[order[i]][axis] - lo) * scale));
                bins[k].Grow(boxes[order[i]]);
                cnt[k]++;
            }
            float leftArea[kBins - 1];
            uint32_t leftCnt[kBins - 1];
            Box acc;
            uint32_t c = 0;
            for (int k = 0; k < kBins - 1; ++k) {
                acc.Grow(bins[k]);
                c += cnt[k];
                leftArea[k] = acc.Area();
                leftCnt[k] = c;
            }
            acc = Box();
            c = 0;
            for (int k = kBins - 1; k >= 1; --k) {
                acc.Grow(bins[k]);
                c += cnt[k];
                if (leftCnt[k - 1] == 0 || c == 0) continue;
                float cost = leftCnt[k - 1] * leftArea[k - 1] + c * acc.Area();
                if (cost < bestCost) { bestCost = cost; bestAxis = axis; bestSplit = k; }
            }
        }
        uint32_t mid;
        if (bestAxis < 0) {
            mid = t.first + t.count / 2;   // identical centroids: split the list
        } else {
            if (bestCost >= t.count * b.Area() && t.count <= maxLeaf * 2) { makeLeaf(); continue; }
            float lo = cb.mn[bestAxis], scale = kBins / (cb.mx[bestAxis] - cb.mn[bestAxis]);
            auto it = std::partition(order.begin() + t.first, order.begin() + t.first + t.count, [&](uint32_t i) {
                return std::min(kBins - 1, (int)((cent[i][bestAxis] - lo) * scale)) < bestSplit;
            });
            mid = (uint32_t)(it - order.begin());
            if (mid == t.first || mid == t.first + t.count) mid = t.first + t.count / 2;
        }
        int left = (int)nodes.size();
        nodes.push_back({});
        nodes.push_back({});
        nodes[t.node].a = left;
        nodes[t.node].b = 0;
        stack.push_back({left + 1, mid, t.first + t.count - mid});
        stack.push_back({left, t.first, mid - t.first});
    }
}

// --------------------------------------------------------------- caches ---
struct Blas {
    std::vector<Node> nodes;
    std::vector<glm::vec4> tris;   // per triangle: v0, edge1, edge2
    Box box;
    uint32_t lastUse = 0;
};

struct GpuBuffers {
    GLuint buf[5] = {}, tex[5] = {};   // nodes, triangles, instances, materials, lights
    int tlasRoot = -1, lightCount = 0;
};

struct State {
    std::unordered_map<uint64_t, Blas> blas;   // key: mesh uid * 4096 + version
    uint32_t frame = 0;
    GpuBuffers gpu;
    glm::vec3 terrain[4] = {glm::vec3(0.12f, 0.2f, 0.06f), glm::vec3(0.2f, 0.15f, 0.1f), glm::vec3(0.25f), glm::vec3(0.1f, 0.16f, 0.05f)};
};
static State* S = nullptr;

static Blas MakeBlas(const std::vector<glm::vec3>& pos, const std::vector<uint32_t>& idx) {
    Blas b;
    size_t triCount = idx.size() / 3;
    std::vector<Box> boxes;
    boxes.reserve(triCount);
    std::vector<uint32_t> keep;
    keep.reserve(triCount);
    for (size_t t = 0; t < triCount; ++t) {
        const glm::vec3 &p0 = pos[idx[t * 3]], &p1 = pos[idx[t * 3 + 1]], &p2 = pos[idx[t * 3 + 2]];
        if (glm::length(glm::cross(p1 - p0, p2 - p0)) < 1e-10f) continue;   // degenerate
        Box bx;
        bx.Grow(p0); bx.Grow(p1); bx.Grow(p2);
        boxes.push_back(bx);
        keep.push_back((uint32_t)t);
        b.box.Grow(bx);
    }
    std::vector<uint32_t> order;
    BuildBvh(boxes, b.nodes, order, 4);
    b.tris.resize(order.size() * 3);
    for (size_t i = 0; i < order.size(); ++i) {
        size_t t = keep[order[i]];
        const glm::vec3 &p0 = pos[idx[t * 3]], &p1 = pos[idx[t * 3 + 1]], &p2 = pos[idx[t * 3 + 2]];
        b.tris[i * 3] = glm::vec4(p0, 0.0f);
        b.tris[i * 3 + 1] = glm::vec4(p1 - p0, 0.0f);
        b.tris[i * 3 + 2] = glm::vec4(p2 - p0, 0.0f);
    }
    return b;
}

static Blas* MeshBlas(const Mesh* mesh) {
    uint64_t key = mesh->Uid() * 4096ull + (mesh->Version() & 4095u);
    auto it = S->blas.find(key);
    if (it != S->blas.end()) { it->second.lastUse = S->frame; return &it->second; }
    std::vector<Vertex> v;
    std::vector<uint32_t> idx;
    if (!mesh->ReadBack(v, idx)) return nullptr;
    std::vector<glm::vec3> pos(v.size());
    for (size_t i = 0; i < v.size(); ++i) pos[i] = v[i].position;
    Blas b = MakeBlas(pos, idx);
    if (b.nodes.empty()) return nullptr;
    b.lastUse = S->frame;
    return &(S->blas[key] = std::move(b));
}

static void Upload(int slot, const void* data, size_t bytes) {
    GpuBuffers& g = S->gpu;
    if (!g.buf[slot]) { glGenBuffers(1, &g.buf[slot]); glGenTextures(1, &g.tex[slot]); }
    glBindBuffer(GL_TEXTURE_BUFFER, g.buf[slot]);
    glBufferData(GL_TEXTURE_BUFFER, std::max<size_t>(bytes, 16), nullptr, GL_STATIC_DRAW);
    if (bytes) glBufferSubData(GL_TEXTURE_BUFFER, 0, bytes, data);
    glBindTexture(GL_TEXTURE_BUFFER, g.tex[slot]);
    glTexBuffer(GL_TEXTURE_BUFFER, GL_RGBA32F, g.buf[slot]);
    glBindBuffer(GL_TEXTURE_BUFFER, 0);
    glBindTexture(GL_TEXTURE_BUFFER, 0);
}

static float IntBits(int32_t i) { float f; std::memcpy(&f, &i, 4); return f; }
static glm::vec3 Lin(const glm::vec3& c) { return glm::pow(glm::max(c, glm::vec3(0.0f)), glm::vec3(2.2f)); }

// --------------------------------------------------------------- build ---
bool Build(const FrameIn& in, BuildStats& st) {
    auto t0 = std::chrono::steady_clock::now();
    if (!S) S = new State();
    ++S->frame;
    st = {};
    struct Inst { Blas* blas; int material; glm::mat4 model; glm::vec4 tint; Box world; };
    std::vector<Inst> inst;
    inst.reserve(in.instances.size() + in.skinned.size());
    auto worldBox = [](const Box& b, const glm::mat4& m) {
        Box w;
        for (int c = 0; c < 8; ++c) {
            glm::vec3 p((c & 1) ? b.mx.x : b.mn.x, (c & 2) ? b.mx.y : b.mn.y, (c & 4) ? b.mx.z : b.mn.z);
            w.Grow(glm::vec3(m * glm::vec4(p, 1.0f)));
        }
        return w;
    };
    for (auto& i : in.instances) {
        if (!i.mesh || i.mesh->IndexCount() < 3) continue;
        // distance culling on the mesh's bounds (very large meshes - terrain horizon - always stay)
        glm::vec3 c = glm::vec3(i.model * glm::vec4((i.mesh->boundsMin + i.mesh->boundsMax) * 0.5f, 1.0f));
        float scale = std::max({glm::length(glm::vec3(i.model[0])), glm::length(glm::vec3(i.model[1])), glm::length(glm::vec3(i.model[2]))});
        float r = i.mesh->boundsRadius * scale;
        if (glm::distance(c, in.camPos) - r > in.radius && r < 500.0f) continue;
        Blas* b = MeshBlas(i.mesh);
        if (!b) continue;
        inst.push_back({b, i.material, i.model, i.tint, worldBox(b->box, i.model)});
    }
    // Skinned characters: posed on the CPU in world space (one BVH each, rebuilt every time)
    static std::vector<Blas> skinnedBlas;
    skinnedBlas.clear();
    skinnedBlas.reserve(in.skinned.size());
    for (auto& sk : in.skinned) {
        if (!sk.mesh || !sk.bones) continue;
        glm::vec3 c = glm::vec3(sk.model[3]);
        if (glm::distance(c, in.camPos) > in.radius) continue;
        std::vector<Vertex> v;
        std::vector<uint32_t> idx;
        std::vector<glm::u16vec4> joints;
        std::vector<glm::vec4> weights;
        if (!sk.mesh->ReadBack(v, idx, &joints, &weights)) continue;
        std::vector<glm::vec3> pos(v.size());
        const auto& bones = *sk.bones;
        for (size_t k = 0; k < v.size(); ++k) {
            glm::mat4 m(0.0f);
            float wsum = 0.0f;
            if (k < joints.size()) {
                for (int j = 0; j < 4; ++j) {
                    float w = weights[k][j];
                    if (w <= 0.0f || joints[k][j] >= bones.size()) continue;
                    m += bones[joints[k][j]] * w;
                    wsum += w;
                }
            }
            if (wsum <= 0.0f) m = glm::mat4(1.0f);
            pos[k] = glm::vec3(sk.model * m * glm::vec4(v[k].position, 1.0f));
        }
        skinnedBlas.push_back(MakeBlas(pos, idx));
        if (skinnedBlas.back().nodes.empty()) { skinnedBlas.pop_back(); continue; }
        Blas* b = &skinnedBlas.back();
        inst.push_back({b, sk.material, glm::mat4(1.0f), glm::vec4(1.0f), b->box});
    }
    if (inst.empty()) return false;

    // Keep the scene within the GPU's texture buffer limit (drop the farthest objects first).
    GLint maxTexels = 0;
    glGetIntegerv(GL_MAX_TEXTURE_BUFFER_SIZE, &maxTexels);
    if (maxTexels <= 0) maxTexels = 1 << 24;
    auto unique = [&](size_t count, size_t& tris, size_t& nodes) {
        std::vector<Blas*> seen;
        tris = nodes = 0;
        for (size_t k = 0; k < count; ++k) {
            Blas* b = inst[k].blas;
            if (std::find(seen.begin(), seen.end(), b) != seen.end()) continue;
            seen.push_back(b);
            tris += b->tris.size() / 3;
            nodes += b->nodes.size();
        }
    };
    std::sort(inst.begin(), inst.end(), [&](const Inst& a, const Inst& b) {
        auto d = [&](const Inst& i) { return glm::distance((i.world.mn + i.world.mx) * 0.5f, in.camPos) - glm::length(i.world.mx - i.world.mn) * 0.5f; };
        return d(a) < d(b);
    });
    size_t count = inst.size(), tris = 0, nodes = 0;
    unique(count, tris, nodes);
    while (count > 1 && (tris * 3 > (size_t)maxTexels || (nodes + count * 2) * 2 > (size_t)maxTexels)) {
        count = count * 3 / 4;
        unique(count, tris, nodes);
    }
    if (count < inst.size()) EMBER_WARN("Path tracer: scene too big for this GPU, %zu of %zu objects kept", count, inst.size());
    inst.resize(count);

    // Concatenate the mesh hierarchies used this time
    std::vector<Node> allNodes;
    std::vector<glm::vec4> allTris;
    allNodes.reserve(nodes + count * 2);
    allTris.reserve(tris * 3);
    std::unordered_map<Blas*, int> root;
    for (auto& i : inst) {
        if (root.count(i.blas)) continue;
        int nodeBase = (int)allNodes.size(), triBase = (int)(allTris.size() / 3);
        root[i.blas] = nodeBase;
        for (Node nd : i.blas->nodes) {
            if (nd.b > 0) nd.a += triBase; else nd.a += nodeBase;
            allNodes.push_back(nd);
        }
        allTris.insert(allTris.end(), i.blas->tris.begin(), i.blas->tris.end());
        ++st.meshes;
    }
    // Top level over the instances
    std::vector<Box> boxes(inst.size());
    for (size_t k = 0; k < inst.size(); ++k) boxes[k] = inst[k].world;
    std::vector<Node> tlas;
    std::vector<uint32_t> order;
    BuildBvh(boxes, tlas, order, 2);
    int tlasBase = (int)allNodes.size();
    for (Node nd : tlas) {
        if (nd.b == 0) nd.a += tlasBase;
        allNodes.push_back(nd);
    }
    // Instances in leaf order: inverse model rows, info, tint
    std::vector<glm::vec4> instData(inst.size() * 5);
    for (size_t k = 0; k < order.size(); ++k) {
        const Inst& i = inst[order[k]];
        glm::mat4 inv = glm::inverse(i.model);
        glm::mat4 t = glm::transpose(inv);   // rows of the inverse
        instData[k * 5 + 0] = t[0];
        instData[k * 5 + 1] = t[1];
        instData[k * 5 + 2] = t[2];
        instData[k * 5 + 3] = glm::vec4(IntBits(root[i.blas]), IntBits(i.material), 0.0f, 0.0f);
        instData[k * 5 + 4] = glm::vec4(Lin(glm::vec3(i.tint)), i.tint.a);
    }
    // Materials: average colour (texture mean x colour), coverage for cut-out leaves, glow
    std::vector<glm::vec4> mats;
    if (in.materials) {
        mats.reserve(in.materials->size() * 2);
        for (const Material& m : *in.materials) {
            glm::vec4 avg = m.albedo ? m.albedo->Average() : glm::vec4(1.0f);
            glm::vec3 albedo = Lin(glm::vec3(m.color)) * Lin(glm::vec3(avg));
            float coverage = m.alphaCutoff > 0.0f ? glm::clamp(avg.a * 1.1f, 0.2f, 1.0f) : 1.0f;
            glm::vec3 glow = m.emissive * (m.nightGlow ? glm::smoothstep(0.15f, 0.7f, in.night) : 1.0f);
            int flags = (m.terrain ? 1 : 0) | (m.unlit ? 2 : 0) | (m.terrain && m.normalStrength <= 0.0f ? 4 : 0);
            if (m.unlit) glow += albedo;
            mats.push_back(glm::vec4(glm::min(albedo, glm::vec3(0.95f)), coverage));
            mats.push_back(glm::vec4(glow, IntBits(flags)));
        }
    }
    if (mats.empty()) mats.push_back(glm::vec4(0.5f));
    // Lights: the 64 that matter most around the camera
    std::vector<LightIn> near;
    for (auto& l : in.lights)
        if (glm::distance(l.position, in.camPos) <= in.radius + l.range) near.push_back(l);
    if (near.size() > 64) {
        auto score = [&](const LightIn& l) { return glm::distance(l.position, in.camPos) / std::max(l.range * std::sqrt(glm::dot(l.color, glm::vec3(0.333f))), 0.01f); };
        std::partial_sort(near.begin(), near.begin() + 64, near.end(), [&](const LightIn& a, const LightIn& b) { return score(a) < score(b); });
        near.resize(64);
    }
    std::vector<glm::vec4> lights;
    for (auto& l : near) {
        lights.push_back(glm::vec4(l.position, std::max(l.range, 0.01f)));
        lights.push_back(glm::vec4(l.color, 0.0f));
    }
    Upload(0, allNodes.data(), allNodes.size() * sizeof(Node));
    Upload(1, allTris.data(), allTris.size() * sizeof(glm::vec4));
    Upload(2, instData.data(), instData.size() * sizeof(glm::vec4));
    Upload(3, mats.data(), mats.size() * sizeof(glm::vec4));
    Upload(4, lights.data(), lights.size() * sizeof(glm::vec4));
    S->gpu.tlasRoot = tlasBase;
    S->gpu.lightCount = (int)(lights.size() / 2);

    // forget meshes not used for a while (streamed-out terrain, deleted objects)
    for (auto it = S->blas.begin(); it != S->blas.end();) {
        if (S->frame - it->second.lastUse > 8) it = S->blas.erase(it); else ++it;
    }
    st.triangles = allTris.size() / 3;
    st.instances = inst.size();
    st.lights = lights.size() / 2;
    st.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    return true;
}

void SetTerrainColors(const glm::vec3 colors[4]) {
    if (!S) S = new State();
    for (int i = 0; i < 4; ++i) S->terrain[i] = colors[i];
}

void Bind(Shader& s, int unit) {
    if (!S) return;
    static const char* names[5] = {"uNodes", "uTris", "uInst", "uMats", "uLights"};
    for (int i = 0; i < 5; ++i) {
        glActiveTexture(GL_TEXTURE0 + unit + i);
        glBindTexture(GL_TEXTURE_BUFFER, S->gpu.tex[i]);
        s.Set(names[i], unit + i);
    }
    glActiveTexture(GL_TEXTURE0);
    s.Set("uTlasRoot", S->gpu.tlasRoot);
    s.Set("uLightCount", S->gpu.lightCount);
    s.Set("uTerrainGrass", S->terrain[0]);
    s.Set("uTerrainDirt", S->terrain[1]);
    s.Set("uTerrainRock", S->terrain[2]);
}

void Shutdown() {
    if (!S) return;
    for (int i = 0; i < 5; ++i) {
        if (S->gpu.buf[i]) glDeleteBuffers(1, &S->gpu.buf[i]);
        if (S->gpu.tex[i]) glDeleteTextures(1, &S->gpu.tex[i]);
    }
    delete S;
    S = nullptr;
}

} // namespace ember::pt
