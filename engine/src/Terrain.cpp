#include "ember/Terrain.h"
#include "ember/Assets.h"
#include "ember/Core.h"
#include "ember/Noise.h"
#include "ember/Procedural.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtx/euler_angles.hpp>
#include <atomic>
#include <unordered_map>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <random>
#include <thread>

namespace ember {

// ============================================================ height ========
float TerrainSystem::Height(const TerrainComponent& c, float x, float z) {
    float f = c.frequency;
    float base = noise::Fbm(x * f, z * f, c.octaves, c.seed);
    float ridge = noise::Ridged(x * f * 0.7f, z * f * 0.7f, 5, c.seed + 7);
    float hills = noise::Fbm(x * f * 3.0f, z * f * 3.0f, 3, c.seed + 3) * 0.15f;
    float h = (base * 1.2f + ridge * 0.55f + hills) * c.heightScale;
    if (c.flatRadius > 0.0f) {
        float d = glm::length(glm::vec2(x, z) - c.flatCenter);
        float t = glm::smoothstep(c.flatRadius, c.flatRadius * 2.4f, d);
        float flat = c.flatHeight + noise::Perlin(x * 0.15f, z * 0.15f, c.seed + 5) * 0.12f;
        h = glm::mix(flat, h, t);
    }
    if (c.pondRadius > 0.0f && c.pondDepth > 0.0f) {
        float d = glm::length(glm::vec2(x, z) - c.pondCenter);
        h -= c.pondDepth * glm::smoothstep(c.pondRadius, c.pondRadius * 0.3f, d);
    }
    if (c.edits) h += c.edits->Sample(x, z);
    if (c.islandRadius > 0.0f) {
        // wobbly coastline, then a shelf that drops to the sea floor
        glm::vec2 v = glm::vec2(x, z) - c.islandCenter;
        float d = glm::length(v);
        float wob = noise::Fbm(x * 0.0021f, z * 0.0021f, 3, c.seed + 31) * 0.38f;
        float r = c.islandRadius * (1.0f + wob);
        float sea = std::min(c.seaLevel, 0.0f) < -500.0f ? -6.0f : c.seaLevel;
        float t = glm::smoothstep(r * 0.78f, r * 1.05f, d);
        float floor_ = sea - 4.0f - 26.0f * glm::smoothstep(r, r * 1.6f, d);
        h = glm::mix(h, std::min(h, sea + 1.5f), glm::smoothstep(r * 0.6f, r * 0.85f, d) * 0.6f);
        h = glm::mix(h, floor_, t);
    }
    return h;
}

glm::vec3 TerrainSystem::Normal(const TerrainComponent& c, float x, float z) {
    const float e = 0.5f;
    float hx = Height(c, x + e, z) - Height(c, x - e, z);
    float hz = Height(c, x, z + e) - Height(c, x, z - e);
    return glm::normalize(glm::vec3(-hx, 2.0f * e, -hz));
}

// ======================================================== foliage kinds =====
enum Category { Tree, Bush, RockK, FernK };
struct Kind { std::string model; Category cat; };
static const std::vector<Kind>& Kinds() {
    static std::vector<Kind> k = {
        {"Tree 1", Tree}, {"Tree 2", Tree}, {"Tree 3", Tree}, {"Tree 4", Tree}, {"Tree 5", Tree}, {"Tree 6", Tree},
        {"Pine 1", Tree}, {"Pine 2", Tree}, {"Pine 3", Tree}, {"Pine 4", Tree}, {"Pine 5", Tree}, {"Pine 6", Tree},
        {"Bush 1", Bush}, {"Bush 2", Bush}, {"Bush 3", Bush},
        {"Rock 1", RockK}, {"Rock 2", RockK}, {"Rock 3", RockK}, {"Rock 4", RockK}, {"Rock 5", RockK}, {"Rock 6", RockK},
        {"Fern 1", FernK}, {"Fern 2", FernK}, {"Fern 3", FernK}};
    return k;
}

// =========================================================== blockers =======
// Spatial hash over the vegetation blockers so thousands of grass samples test only nearby footprints.
struct BlockerGrid {
    const std::vector<VegetationBlocker>* list = nullptr;
    std::unordered_map<int64_t, std::vector<int>> cells;
    static constexpr float kCell = 24.0f;
    static int64_t Key(int x, int z) { return ((int64_t)x << 32) | (uint32_t)z; }
    explicit BlockerGrid(const std::vector<VegetationBlocker>* l) : list(l) {
        if (!list) return;
        for (int i = 0; i < (int)list->size(); ++i) {
            const auto& b = (*list)[i];
            float c = std::abs(std::cos(b.yaw)), s = std::abs(std::sin(b.yaw));
            glm::vec2 ext(c * b.half.x + s * b.half.y, s * b.half.x + c * b.half.y);
            ext += 3.0f;
            int x0 = (int)std::floor((b.center.x - ext.x) / kCell), x1 = (int)std::floor((b.center.x + ext.x) / kCell);
            int z0 = (int)std::floor((b.center.y - ext.y) / kCell), z1 = (int)std::floor((b.center.y + ext.y) / kCell);
            for (int z = z0; z <= z1; ++z)
                for (int x = x0; x <= x1; ++x) cells[Key(x, z)].push_back(i);
        }
    }
    bool Inside(float x, float z, float margin) const {
        if (!list || cells.empty()) return false;
        auto it = cells.find(Key((int)std::floor(x / kCell), (int)std::floor(z / kCell)));
        if (it == cells.end()) return false;
        for (int i : it->second) {
            const auto& b = (*list)[i];
            glm::vec2 d(x - b.center.x, z - b.center.y);
            float c = std::cos(b.yaw), s = std::sin(b.yaw);
            glm::vec2 l(c * d.x - s * d.y, s * d.x + c * d.y);
            if (std::abs(l.x) <= b.half.x + margin && std::abs(l.y) <= b.half.y + margin) return true;
        }
        return false;
    }
};

// ============================================================== impl ========
struct ChunkData {   // CPU side (worker output)
    int cx, cz;
    const void* edits = nullptr;   // edits snapshot it was built from
    const void* blockers = nullptr;
    proc::MeshData lods[3];
    std::vector<std::vector<InstanceData>> foliage;
    float minY, maxY;
    uint64_t generation;
};

struct Chunk {
    std::unique_ptr<Mesh> lods[3];
    std::vector<std::vector<InstanceData>> foliage;
    glm::vec3 bmin, bmax;
    InstanceData identity;
};

struct GrassData { std::vector<float> rg; glm::vec2 origin; float size; uint64_t generation; };
struct FarData { proc::MeshData mesh; glm::vec2 center; float inner, outer; uint64_t generation; };

struct TerrainSystem::Impl {
    TerrainComponent params;
    bool configured = false;
    uint64_t generation = 0;
    std::map<std::pair<int, int>, Chunk> chunks;
    std::map<std::pair<int, int>, bool> pending;
    std::map<std::pair<int, int>, bool> dirtyChunks;   // sculpted, waiting for a rebuild with the latest edits

    std::thread worker;
    std::mutex mutex;
    std::condition_variable cv;
    bool quit = false;
    std::deque<std::pair<int, int>> jobs;
    std::deque<ChunkData> done;
    bool grassJob = false;
    glm::vec2 grassJobCenter{0};
    float grassJobSize = 128.0f;
    std::unique_ptr<GrassData> grassDone;
    // far field: low-detail terrain from the edge of the loaded chunks to the horizon
    bool farJob = false, farPending = false;
    glm::vec2 farJobCenter{0}, farCenter{1e9f};
    float farJobInner = 0, farJobOuter = 0, farInner = 0, farOuter = 0;
    std::unique_ptr<FarData> farDone;
    std::unique_ptr<Mesh> farMesh;
    glm::vec3 farMin{0}, farMax{0};
    InstanceData farIdentity;

    std::unique_ptr<Texture> grassTex;
    glm::vec2 grassOrigin{0}, grassCenter{1e9f};
    float grassSize = 128.0f;
    bool grassPending = false;
    static constexpr int kGrassRes = 256;

    void Work();
    ChunkData Generate(int cx, int cz, const TerrainComponent& p, uint64_t gen);
    std::unique_ptr<GrassData> GenerateGrass(glm::vec2 center, float size, const TerrainComponent& p, uint64_t gen);
    std::unique_ptr<FarData> GenerateFar(glm::vec2 center, float inner, float outer, const TerrainComponent& p, uint64_t gen);
};

TerrainSystem::TerrainSystem() : m(std::make_unique<Impl>()) {
    m->worker = std::thread([this] { m->Work(); });
}

TerrainSystem::~TerrainSystem() {
    {
        std::lock_guard<std::mutex> lock(m->mutex);
        m->quit = true;
    }
    m->cv.notify_all();
    if (m->worker.joinable()) m->worker.join();
}

void TerrainSystem::Impl::Work() {
    for (;;) {
        std::pair<int, int> job;
        bool doGrass = false, doFar = false;
        TerrainComponent p;
        uint64_t gen;
        glm::vec2 gc;
        float gs, fi = 0, fo = 0;
        {
            std::unique_lock<std::mutex> lock(mutex);
            cv.wait(lock, [&] { return quit || !jobs.empty() || grassJob || farJob; });
            if (quit) return;
            p = params;
            gen = generation;
            if (grassJob) { doGrass = true; grassJob = false; gc = grassJobCenter; gs = grassJobSize; }
            else if (farJob && jobs.size() < 6) { doFar = true; farJob = false; gc = farJobCenter; fi = farJobInner; fo = farJobOuter; }
            else if (!jobs.empty()) { job = jobs.front(); jobs.pop_front(); }
            else { doFar = true; farJob = false; gc = farJobCenter; fi = farJobInner; fo = farJobOuter; }
        }
        if (doFar) {
            auto f = GenerateFar(gc, fi, fo, p, gen);
            std::lock_guard<std::mutex> lock(mutex);
            farDone = std::move(f);
        } else if (doGrass) {
            auto g = GenerateGrass(gc, gs, p, gen);
            std::lock_guard<std::mutex> lock(mutex);
            grassDone = std::move(g);
        } else {
            ChunkData d = Generate(job.first, job.second, p, gen);
            std::lock_guard<std::mutex> lock(mutex);
            done.push_back(std::move(d));
        }
    }
}

static void TriOut(proc::MeshData& m, uint32_t a, uint32_t b, uint32_t c, const glm::vec3& want) {
    glm::vec3 n = glm::cross(m.vertices[b].position - m.vertices[a].position, m.vertices[c].position - m.vertices[a].position);
    if (glm::dot(n, want) < 0.0f) std::swap(b, c);
    m.indices.insert(m.indices.end(), {a, b, c});
}

ChunkData TerrainSystem::Impl::Generate(int cx, int cz, const TerrainComponent& p, uint64_t gen) {
    ChunkData d;
    d.cx = cx; d.cz = cz; d.generation = gen;
    d.edits = p.edits.get();
    d.blockers = p.blockers.get();
    BlockerGrid bgrid(p.blockers.get());
    float size = p.chunkSize;
    float x0 = cx * size, z0 = cz * size;
    d.minY = 1e9f; d.maxY = -1e9f;
    for (int l = 0; l < 3; ++l) {
        int res = std::max(p.resolution >> l, 6);
        float step = size / res;
        auto& m = d.lods[l];
        int n = res + 1;
        for (int z = 0; z <= res; ++z)
            for (int x = 0; x <= res; ++x) {
                float wx = x0 + x * step, wz = z0 + z * step;
                float h = Height(p, wx, wz);
                d.minY = std::min(d.minY, h); d.maxY = std::max(d.maxY, h);
                m.vertices.push_back({{wx, h, wz}, Normal(p, wx, wz), {wx, wz}});
            }
        for (int z = 0; z < res; ++z)
            for (int x = 0; x < res; ++x) {
                uint32_t a = z * n + x, b = a + 1, c = a + n, e = c + 1;
                TriOut(m, a, c, b, {0, 1, 0});
                TriOut(m, b, c, e, {0, 1, 0});
            }
        // skirts hide cracks between neighbouring LODs
        float drop = 1.5f + l * 2.0f;
        auto skirt = [&](int i0, int di, int count, glm::vec3 out) {
            for (int k = 0; k < count; ++k) {
                uint32_t a = i0 + k * di, b = i0 + (k + 1) * di;
                Vertex va = m.vertices[a], vb = m.vertices[b];
                va.position.y -= drop; vb.position.y -= drop;
                uint32_t ia = (uint32_t)m.vertices.size();
                m.vertices.push_back(va); m.vertices.push_back(vb);
                TriOut(m, a, b, ia, out);
                TriOut(m, b, ia + 1, ia, out);
            }
        };
        skirt(0, 1, res, {0, 0, -1});
        skirt(res * n, 1, res, {0, 0, 1});
        skirt(0, n, res, {-1, 0, 0});
        skirt(res, n, res, {1, 0, 0});
    }

    // ---- vegetation scatter ----------------------------------------------
    const auto& kinds = Kinds();
    d.foliage.resize(kinds.size());
    auto scatter = [&](Category cat, float cell, float density, uint32_t salt) {
        if (density <= 0.0f) return;
        int cells = std::max(1, (int)(size / cell));
        float cs = size / cells;
        std::vector<int> ids;
        for (size_t k = 0; k < kinds.size(); ++k) {
            if (kinds[k].cat != cat) continue;
            if (cat == Tree) {   // 4.0: which trees grow (0 leafy, 1 mixed, 2 pines)
                bool pine = kinds[k].model.rfind("Pine", 0) == 0;
                if ((p.forest == 0 && pine) || (p.forest == 2 && !pine)) continue;
            }
            ids.push_back((int)k);
        }
        for (int iz = 0; iz < cells; ++iz)
            for (int ix = 0; ix < cells; ++ix) {
                uint32_t h = noise::Hash3(cx * 4096 + ix, cz * 4096 + iz, (int)salt, p.seed);
                float r0 = noise::Rand01(h), r1 = noise::Rand01(noise::Hash(h + 1)), r2 = noise::Rand01(noise::Hash(h + 2));
                float r3 = noise::Rand01(noise::Hash(h + 3)), r4 = noise::Rand01(noise::Hash(h + 4));
                float wx = x0 + (ix + r1) * cs, wz = z0 + (iz + r2) * cs;
                float forest = noise::Fbm(wx * 0.012f, wz * 0.012f, 3, p.seed + 99) + 0.5f;
                float prob = density;
                if (cat == Tree) prob *= glm::smoothstep(0.35f, 0.6f, forest);
                if (cat == FernK) prob *= 0.4f + forest;
                if (cat == Bush) prob *= 0.3f + forest * 0.8f;
                if (r0 > prob) continue;
                if (p.flatRadius > 0.0f) {
                    float fd = glm::length(glm::vec2(wx, wz) - p.flatCenter);
                    float inner = cat == Tree ? 0.95f : cat == Bush ? 0.8f : cat == FernK ? 0.55f : 0.45f;
                    if (fd < p.flatRadius * inner) continue;
                }
                if (p.pondRadius > 0.0f && glm::length(glm::vec2(wx, wz) - p.pondCenter) < p.pondRadius * (cat == RockK ? 0.7f : 1.05f)) continue;
                if (bgrid.Inside(wx, wz, cat == Tree ? 2.5f : 0.6f)) continue;   // roads, buildings, plazas
                glm::vec3 nrm = Normal(p, wx, wz);
                float maxSlope = cat == RockK ? 0.0f : cat == Tree ? 0.75f : 0.6f;
                if (nrm.y < maxSlope) continue;
                float y = Height(p, wx, wz);
                if (y < p.seaLevel + (cat == Tree ? 1.8f : cat == RockK ? -1.0f : 1.2f)) continue;   // nothing growing in the sea
                float scale, sink = 0.0f;
                switch (cat) {
                    case Tree: scale = 0.75f + r3 * 0.6f; sink = 0.4f; break;
                    case Bush: scale = 0.7f + r3 * 0.8f; break;
                    case RockK: scale = r3 < 0.85f ? 0.4f + r3 * 1.2f : 2.0f + r4 * 3.0f; sink = scale * 0.12f; break;
                    default: scale = 0.7f + r3 * 0.9f; break;
                }
                glm::mat4 t = glm::translate(glm::mat4(1.0f), {wx, y - sink, wz}) * glm::rotate(glm::mat4(1.0f), r4 * 6.2831f, {0, 1, 0});
                if (cat == RockK) t = t * glm::eulerAngleXZ((r1 - 0.5f) * 0.4f, (r2 - 0.5f) * 0.4f);
                t = glm::scale(t, glm::vec3(scale));
                glm::vec4 tint(1.0f);
                if (cat != RockK) tint = glm::vec4(glm::mix(glm::vec3(0.85f, 0.95f, 0.8f), glm::vec3(1.1f, 1.05f, 0.95f), r2) * p.tint, 1.0f);
                int kind = ids[(int)(r4 * 997) % ids.size()];
                d.foliage[kind].push_back({t, tint});
                d.maxY = std::max(d.maxY, y + (cat == Tree ? 28.0f * scale : 3.0f * scale));
            }
    };
    scatter(Tree, 8.0f, p.treeDensity, 11);
    scatter(Bush, 5.0f, p.bushDensity * 0.5f, 23);
    scatter(RockK, 6.0f, p.rockDensity * 0.35f, 37);
    scatter(FernK, 2.0f, p.fernDensity * 0.55f, 41);
    return d;
}

std::unique_ptr<GrassData> TerrainSystem::Impl::GenerateGrass(glm::vec2 center, float size, const TerrainComponent& p, uint64_t gen) {
    auto g = std::make_unique<GrassData>();
    g->origin = center - glm::vec2(size * 0.5f);
    g->size = size;
    g->generation = gen;
    g->rg.resize(kGrassRes * kGrassRes * 2);
    BlockerGrid bgrid(p.blockers.get());
    float step = size / (kGrassRes - 1);
    for (int z = 0; z < kGrassRes; ++z)
        for (int x = 0; x < kGrassRes; ++x) {
            float wx = g->origin.x + x * step, wz = g->origin.y + z * step;
            float h = Height(p, wx, wz);
            glm::vec3 n = Normal(p, wx, wz);
            float dens = glm::smoothstep(0.7f, 0.85f, n.y);
            dens *= glm::mix(0.55f, 1.0f, glm::smoothstep(0.3f, 0.7f, noise::Fbm(wx * 0.05f, wz * 0.05f, 3, p.seed + 55) + 0.5f));
            if (p.flatRadius > 0.0f) {
                float fd = glm::length(glm::vec2(wx, wz) - p.flatCenter);
                dens *= glm::mix(0.55f, 1.0f, glm::smoothstep(p.flatRadius * 0.2f, p.flatRadius * 0.8f, fd));
            }
            if (p.pondRadius > 0.0f) {
                float pd = glm::length(glm::vec2(wx, wz) - p.pondCenter);
                dens *= glm::smoothstep(p.pondRadius * 0.85f, p.pondRadius * 1.1f, pd);
            }
            dens *= glm::smoothstep(p.seaLevel + 1.0f, p.seaLevel + 2.2f, h);   // sand, not grass, at the beach
            if (dens > 0.0f && bgrid.Inside(wx, wz, 0.25f)) dens = 0.0f;
            g->rg[(z * kGrassRes + x) * 2] = h;
            g->rg[(z * kGrassRes + x) * 2 + 1] = dens * std::min(p.grassDensity, 1.0f);
        }
    return g;
}

// Polar grid around the camera: rings get exponentially wider toward the horizon. uv.x carries the
// forest density so the terrain shader can darken wooded areas seen from far away.
std::unique_ptr<FarData> TerrainSystem::Impl::GenerateFar(glm::vec2 center, float inner, float outer, const TerrainComponent& p, uint64_t gen) {
    auto f = std::make_unique<FarData>();
    f->center = center; f->inner = inner; f->outer = outer; f->generation = gen;
    const int rings = 44, segs = 128;
    auto& m = f->mesh;
    for (int r = 0; r <= rings; ++r) {
        float t = (float)r / rings;
        float rad = inner * std::pow(outer / inner, t);
        for (int sgi = 0; sgi <= segs; ++sgi) {
            float a = (float)sgi / segs * 6.2831853f;
            float wx = center.x + std::cos(a) * rad, wz = center.y + std::sin(a) * rad;
            float h = Height(p, wx, wz);
            // tuck the inner edge under the detailed chunks so they always win
            h -= 1.5f * (1.0f - glm::smoothstep(0.0f, 0.05f, t));
            float forest = glm::smoothstep(0.35f, 0.6f, noise::Fbm(wx * 0.012f, wz * 0.012f, 3, p.seed + 99) + 0.5f) * std::min(p.treeDensity, 1.0f);
            forest *= glm::smoothstep(p.seaLevel + 1.5f, p.seaLevel + 3.0f, h);
            Vertex v{};
            v.position = {wx, h, wz};
            v.normal = Normal(p, wx, wz);
            v.uv = {forest, 1.0f};
            m.vertices.push_back(v);
        }
    }
    for (int r = 0; r < rings; ++r)
        for (int sgi = 0; sgi < segs; ++sgi) {
            uint32_t a = r * (segs + 1) + sgi, b = a + 1, c = a + segs + 1, d = c + 1;
            m.indices.insert(m.indices.end(), {a, b, c, b, d, c});   // counter-clockwise seen from above
        }
    return f;
}

static bool SameParams(const TerrainComponent& a, const TerrainComponent& b) {
    return a.seed == b.seed && a.chunkSize == b.chunkSize && a.resolution == b.resolution && a.heightScale == b.heightScale &&
           a.frequency == b.frequency && a.octaves == b.octaves && a.flatCenter == b.flatCenter && a.flatRadius == b.flatRadius &&
           a.flatHeight == b.flatHeight && a.pondCenter == b.pondCenter && a.pondRadius == b.pondRadius && a.pondDepth == b.pondDepth &&
           a.treeDensity == b.treeDensity && a.rockDensity == b.rockDensity && a.fernDensity == b.fernDensity &&
           a.bushDensity == b.bushDensity && a.grassDensity == b.grassDensity && a.tint == b.tint &&
           a.islandRadius == b.islandRadius && a.islandCenter == b.islandCenter && a.seaLevel == b.seaLevel && a.forest == b.forest;
}

glm::vec4 TerrainSystem::Sculpt(TerrainComponent& c, glm::vec2 center, float radius, float strength, int mode, float target) {
    using T = TerrainEdits;
    radius = std::max(radius, 0.5f);
    auto next = std::make_shared<T>();
    if (c.edits) next->tiles = c.edits->tiles;            // share untouched tiles
    TerrainComponent base = c;                             // reads the old snapshot while writing the new one
    int tx0 = (int)std::floor((center.x - radius) / T::kTile), tx1 = (int)std::floor((center.x + radius) / T::kTile);
    int tz0 = (int)std::floor((center.y - radius) / T::kTile), tz1 = (int)std::floor((center.y + radius) / T::kTile);
    const float step = T::kTile / (T::kRes - 1);
    for (int tz = tz0; tz <= tz1; ++tz)
        for (int tx = tx0; tx <= tx1; ++tx) {
            auto key = T::Key(tx, tz);
            auto tile = std::make_shared<T::Tile>();
            auto it = next->tiles.find(key);
            if (it != next->tiles.end()) *tile = *it->second;
            else { tile->tx = tx; tile->tz = tz; tile->h.assign(T::kRes * T::kRes, 0.0f); }
            bool touched = false;
            for (int iz = 0; iz < T::kRes; ++iz)
                for (int ix = 0; ix < T::kRes; ++ix) {
                    float wx = tx * T::kTile + ix * step, wz = tz * T::kTile + iz * step;
                    float d = glm::length(glm::vec2(wx, wz) - center);
                    if (d >= radius) continue;
                    float w = glm::smoothstep(1.0f, 0.0f, d / radius);
                    float& v = tile->h[iz * T::kRes + ix];
                    float cur = Height(base, wx, wz);
                    switch (mode) {
                        case 0: v += strength * w; break;
                        case 1: v -= strength * w; break;
                        case 2: v += (target - cur) * std::min(1.0f, strength * 0.35f * w); break;
                        case 3: {
                            float avg = 0.0f;
                            for (int k = 0; k < 8; ++k) {
                                float a = k * 0.785398f;
                                avg += Height(base, wx + std::cos(a) * 2.0f, wz + std::sin(a) * 2.0f);
                            }
                            avg /= 8.0f;
                            v += (avg - cur) * std::min(1.0f, strength * 0.5f * w);
                            break;
                        }
                        default: {
                            uint32_t hsh = noise::Hash3((int)std::floor(wx), (int)std::floor(wz), 77, c.seed);
                            v += (noise::Rand01(hsh) - 0.5f) * strength * w;
                            break;
                        }
                    }
                    v = glm::clamp(v, -320.0f, 320.0f);
                    touched = true;
                }
            if (touched) next->tiles[key] = tile;
        }
    c.edits = next;
    return {center.x - radius, center.y - radius, center.x + radius, center.y + radius};
}

void TerrainSystem::Invalidate(glm::vec2 mn, glm::vec2 mx) {
    std::lock_guard<std::mutex> lock(m->mutex);
    float cs = m->params.chunkSize;
    int x0 = (int)std::floor((mn.x - 2.0f) / cs), x1 = (int)std::floor((mx.x + 2.0f) / cs);
    int z0 = (int)std::floor((mn.y - 2.0f) / cs), z1 = (int)std::floor((mx.y + 2.0f) / cs);
    for (int cz = z0; cz <= z1; ++cz)
        for (int cx = x0; cx <= x1; ++cx) {
            auto key = std::make_pair(cx, cz);
            if (!m->chunks.count(key)) continue;
            m->dirtyChunks[key] = true;
            if (m->pending.count(key)) continue;
            m->jobs.push_front(key);
            m->pending[key] = true;
        }
    m->grassCenter = glm::vec2(1e9f);
    m->farCenter = glm::vec2(1e9f);
    m->cv.notify_one();
}

void TerrainSystem::Configure(const TerrainComponent& c) {
    bool changed = !m->configured || !SameParams(c, m->params);
    std::lock_guard<std::mutex> lock(m->mutex);
    if (changed) {
        m->generation++;
        m->chunks.clear();
        m->pending.clear();
        m->jobs.clear();
        m->done.clear();
        m->farCenter = glm::vec2(1e9f);
        m->farPending = false;
        m->farMesh.reset();
        m->grassCenter = glm::vec2(1e9f);
        m->grassPending = false;
    }
    m->params = c;   // non-structural values (grass colour etc.) apply immediately
    m->configured = true;
}

void TerrainSystem::Update(const glm::vec3& cam) {
    auto& p = m->params;
    int ccx = (int)std::floor(cam.x / p.chunkSize), ccz = (int)std::floor(cam.z / p.chunkSize);
    int radius = std::max(1, std::min(p.viewChunks, (int)std::ceil(Renderer::Settings().drawDistance / p.chunkSize)));
    {
        std::lock_guard<std::mutex> lock(m->mutex);
        // schedule missing chunks nearest-first
        std::vector<std::pair<float, std::pair<int, int>>> want;
        for (int dz = -radius; dz <= radius; ++dz)
            for (int dx = -radius; dx <= radius; ++dx) {
                if (dx * dx + dz * dz > (radius + 0.5f) * (radius + 0.5f)) continue;
                auto key = std::make_pair(ccx + dx, ccz + dz);
                if (m->chunks.count(key) || m->pending.count(key)) continue;
                want.push_back({(float)(dx * dx + dz * dz), key});
            }
        std::sort(want.begin(), want.end());
        for (auto& w : want) { m->jobs.push_back(w.second); m->pending[w.second] = true; }
        // grass heightfield follows the camera
        float gsize = Renderer::Settings().grassDistance * 2.0f + 16.0f;
        glm::vec2 c2(cam.x, cam.z);
        float horizon = Renderer::Settings().viewDistance;
        float inner = (radius - 0.5f) * p.chunkSize - 16.0f;   // starts just inside the seam (see terrainCut)
        if (horizon > inner * 1.5f && !m->farPending &&
            (glm::length(c2 - m->farCenter) > p.chunkSize * 2.0f || std::abs(horizon - m->farOuter) > 1.0f || std::abs(inner - m->farInner) > 1.0f)) {
            m->farJob = true;
            m->farJobCenter = (glm::floor(c2 / p.chunkSize) + 0.5f) * p.chunkSize;   // same centre as the chunk disc
            m->farJobInner = inner;
            m->farJobOuter = horizon;
            m->farPending = true;
        }
        if (horizon <= inner * 1.5f) m->farMesh.reset();
        if (!m->grassPending && (glm::length(c2 - m->grassCenter) > 8.0f || std::abs(gsize - m->grassSize) > 1.0f)) {
            m->grassJob = true;
            m->grassJobCenter = glm::floor(c2 / 4.0f) * 4.0f;
            m->grassJobSize = gsize;
            m->grassPending = true;
        }
    }
    m->cv.notify_one();

    // upload finished work (bounded per frame)
    std::deque<ChunkData> ready;
    std::unique_ptr<GrassData> grass;
    std::unique_ptr<FarData> far;
    {
        std::lock_guard<std::mutex> lock(m->mutex);
        for (int i = 0; i < 4 && !m->done.empty(); ++i) { ready.push_back(std::move(m->done.front())); m->done.pop_front(); }
        grass = std::move(m->grassDone);
        far = std::move(m->farDone);
    }
    if (far) {
        m->farPending = false;
        if (far->generation == m->generation && GpuReady()) {
            m->farMesh = std::make_unique<Mesh>(far->mesh.vertices, far->mesh.indices);
            m->farCenter = far->center; m->farInner = far->inner; m->farOuter = far->outer;
            m->farMin = m->farMesh->boundsMin - glm::vec3(1.0f);
            m->farMax = m->farMesh->boundsMax + glm::vec3(1.0f);
        }
    }
    for (auto& d : ready) {
        auto key = std::make_pair(d.cx, d.cz);
        m->pending.erase(key);
        if (d.generation != m->generation) continue;
        bool stale = d.edits != (const void*)m->params.edits.get() || d.blockers != (const void*)m->params.blockers.get();
        if (stale && m->dirtyChunks.count(key)) {   // sculpted / built on meanwhile: build again
            std::lock_guard<std::mutex> lock(m->mutex);
            m->jobs.push_front(key);
            m->pending[key] = true;
        } else m->dirtyChunks.erase(key);
        Chunk c;
        for (int l = 0; l < 3; ++l) c.lods[l] = std::make_unique<Mesh>(d.lods[l].vertices, d.lods[l].indices);
        c.foliage = std::move(d.foliage);
        c.bmin = {d.cx * p.chunkSize, d.minY - 4.0f, d.cz * p.chunkSize};
        c.bmax = {(d.cx + 1) * p.chunkSize, d.maxY, (d.cz + 1) * p.chunkSize};
        m->chunks[key] = std::move(c);
    }
    if (grass) {
        m->grassPending = false;
        if (grass->generation == m->generation) {
            if (!m->grassTex) m->grassTex = std::make_unique<Texture>(Impl::kGrassRes, Impl::kGrassRes, TextureFormat::RG32F, true);
            m->grassTex->Update(grass->rg.data());
            m->grassOrigin = grass->origin;
            m->grassSize = grass->size;
            m->grassCenter = grass->origin + glm::vec2(grass->size * 0.5f);
        }
    }
    // unload far chunks
    float keep = (radius + 2) * p.chunkSize;
    for (auto it = m->chunks.begin(); it != m->chunks.end();) {
        glm::vec2 c((it->first.first + 0.5f) * p.chunkSize, (it->first.second + 0.5f) * p.chunkSize);
        if (glm::length(c - glm::vec2(cam.x, cam.z)) > keep) it = m->chunks.erase(it); else ++it;
    }
}

void TerrainSystem::Submit(const glm::vec3& cam) {
    auto& p = m->params;
    auto& s = Renderer::Settings();
    static Texture* layers[8];
    layers[0] = Assets::GetTexture("textures/nature/ground_grass_albedo.png").get();
    layers[1] = Assets::GetTexture("textures/nature/ground_dirt_albedo.png").get();
    layers[2] = Assets::GetTexture("textures/nature/rock_albedo.png").get();
    layers[3] = Assets::GetTexture("textures/nature/moss_albedo.png").get();
    layers[4] = Assets::GetTexture("textures/nature/ground_grass_normal.png").get();
    layers[5] = Assets::GetTexture("textures/nature/ground_dirt_normal.png").get();
    layers[6] = Assets::GetTexture("textures/nature/rock_normal.png").get();
    layers[7] = Assets::GetTexture("textures/nature/moss_normal.png").get();
    Renderer::SetTerrainTextures(layers);
    Material terrain;
    terrain.terrain = true;
    terrain.seaLevel = p.seaLevel;
    terrain.snowHeight = p.snowHeight;
    terrain.color = glm::vec4(p.tint, 1.0f);
    terrain.roughness = 0.9f;
    // Seam between chunks and horizon: chunks are drawn inside a circle that is always fully loaded, the
    // horizon mesh outside it (each discards the other side), so the two never overlap or leave gaps.
    bool far = m->farMesh && s.viewDistance > 0.0f;
    float cutR = m->farInner + 16.0f;
    if (far) terrain.terrainCut = glm::vec4(m->farCenter.x, 2.0f, m->farCenter.y, cutR);
    const auto& kinds = Kinds();
    for (auto& [key, c] : m->chunks) {
        glm::vec3 center = (c.bmin + c.bmax) * 0.5f;
        float dist = glm::length(glm::vec2(center.x - cam.x, center.z - cam.z));
        if (dist > s.drawDistance + p.chunkSize) continue;
        int lod = dist < p.chunkSize * 1.6f ? 0 : dist < p.chunkSize * 3.5f ? 1 : 2;
        c.identity = InstanceData{};
        Renderer::SubmitInstances(c.lods[lod].get(), terrain, &c.identity, 1, true, c.bmin, c.bmax);
        for (size_t k = 0; k < kinds.size(); ++k) {
            auto& inst = c.foliage[k];
            if (inst.empty()) continue;
            float limit = kinds[k].cat == FernK ? 70.0f : kinds[k].cat == Bush ? 140.0f : kinds[k].cat == RockK ? 180.0f : 1e9f;
            if (dist - p.chunkSize * 0.7f > limit * s.lodBias) continue;
            Model* model = Assets::GetModel(kinds[k].model);
            if (!model) continue;
            if (!model->lods.empty()) {
                int li = 0;
                for (size_t q = 0; q < model->lodDistances.size(); ++q) if (dist > model->lodDistances[q] * s.lodBias) li = (int)q + 1;
                if (li < (int)model->lods.size() && model->lods[li]) model = model->lods[li];
            }
            bool shadows = kinds[k].cat != FernK && dist < 120.0f;
            for (auto& sm : model->meshes)
                Renderer::SubmitInstances(sm.mesh.get(), model->materials[sm.material].material, inst.data(), (int)inst.size(), shadows, c.bmin, c.bmax);
        }
    }
    if (far) {
        Material farMat = terrain;
        farMat.normalStrength = 0.0f;   // marks the far field: no detail normals, forest tint from uv.x
        farMat.terrainCut = glm::vec4(m->farCenter.x, 1.0f, m->farCenter.y, cutR);
        m->farIdentity = InstanceData{};
        Renderer::SubmitInstances(m->farMesh.get(), farMat, &m->farIdentity, 1, false, m->farMin, m->farMax);
    }
    if (m->grassTex && p.grassDensity > 0.0f) {
        GrassParams g;
        g.heightTexture = m->grassTex->Id();
        g.heightOrigin = m->grassOrigin;
        g.heightSize = m->grassSize;
        g.colorBase = p.grassColorBase;
        g.colorTip = p.grassColorTip;
        g.bladeHeight = p.grassHeight;
        Renderer::SetGrass(&g);
    }
}

int TerrainSystem::ChunksLoaded() const { return (int)m->chunks.size(); }
size_t TerrainSystem::FoliageInstances() const {
    size_t n = 0;
    for (auto& [k, c] : m->chunks) for (auto& v : c.foliage) n += v.size();
    return n;
}

} // namespace ember
