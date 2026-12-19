// The whole level's walk map (4.0): floors found from above in every cell, kept where a walker fits standing up,
// joined where the step between neighbours is small enough; A* over (cell, floor) and a straightened path.
#include "ember/Core.h"
#include "ember/Scene.h"
#include "ember/Shapes.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <queue>

namespace ember {

namespace {
struct Solid {
    glm::vec3 c, half;
    glm::mat3 R;
    glm::vec3 lo, hi;   // world bounding box
};

void AddSolid(std::vector<Solid>& out, const glm::vec3& c, const glm::mat3& R, const glm::vec3& half) {
    Solid s{c, half, R, {}, {}};
    glm::vec3 ext(0.0f);
    for (int k = 0; k < 3; ++k) ext += glm::abs(R[k]) * half[k];
    s.lo = c - ext;
    s.hi = c + ext;
    out.push_back(s);
}

// top of a solid under (x, z): a ray straight down; false when it misses or the face is too steep to stand on
bool TopAt(const Solid& s, float x, float z, float& y) {
    glm::vec3 o = glm::transpose(s.R) * (glm::vec3(x, s.hi.y + 1.0f, z) - s.c), d = glm::transpose(s.R) * glm::vec3(0, -1, 0);
    float tmin = 0.0f, tmax = 1e6f;
    int axis = -1;
    float sign = 1.0f;
    for (int a = 0; a < 3; ++a) {
        if (std::abs(d[a]) < 1e-8f) { if (std::abs(o[a]) > s.half[a]) return false; continue; }
        float t1 = (-s.half[a] - o[a]) / d[a], t2 = (s.half[a] - o[a]) / d[a];
        float sg = -1.0f;
        if (t1 > t2) { std::swap(t1, t2); sg = 1.0f; }
        if (t1 > tmin) { tmin = t1; axis = a; sign = sg; }
        tmax = std::min(tmax, t2);
        if (tmin > tmax) return false;
    }
    if (axis < 0) return false;
    glm::vec3 n(0.0f);
    n[axis] = sign;
    if ((s.R * n).y < 0.65f) return false;   // walls and steep slopes
    y = s.hi.y + 1.0f - tmin;
    return true;
}

bool Inside(const Solid& s, const glm::vec3& p, float grow) {
    glm::vec3 l = glm::transpose(s.R) * (p - s.c);
    return std::abs(l.x) <= s.half.x + grow && std::abs(l.y) <= s.half.y && std::abs(l.z) <= s.half.z + grow;
}
}   // namespace

bool LevelNav::Cell(const glm::vec3& p, int& x, int& z) const {
    x = (int)std::floor((p.x - origin.x) / cell);
    z = (int)std::floor((p.z - origin.z) / cell);
    return x >= 0 && z >= 0 && x < nx && z < nz;
}

int LevelNav::FloorNear(int x, int z, float y, float tolerance) const {
    if (x < 0 || z < 0 || x >= nx || z >= nz) return -1;
    int best = -1;
    float bd = tolerance;
    for (int f = 0; f < kFloors; ++f) {
        float h = Y(x, z, f);
        if (h != h) continue;
        float d = std::abs(h - y);
        if (d <= bd) { bd = d; best = f; }
    }
    return best;
}

bool LevelNav::Nearest(const glm::vec3& p, int& x, int& z, int& f) const {
    int cx, cz;
    Cell(p, cx, cz);
    float feet = p.y - 0.3f;   // feet, or a little under a body's centre
    float best = 1e30f;
    for (int r = 0; r <= 12; ++r) {
        if ((r - 1) * cell > best) break;   // nothing further can be closer
        for (int dz = -r; dz <= r; ++dz)
            for (int dx = -r; dx <= r; ++dx) {
                if (std::max(std::abs(dx), std::abs(dz)) != r) continue;
                int ax = cx + dx, az = cz + dz;
                if (ax < 0 || az < 0 || ax >= nx || az >= nz) continue;
                for (int k = 0; k < kFloors; ++k) {
                    if (!Has(ax, az, k)) continue;
                    float dy = std::abs(Y(ax, az, k) - feet);
                    if (dy > 1.6f) continue;
                    float score = std::sqrt(float(dx * dx + dz * dz)) * cell + dy * 2.0f;   // the floor under the feet beats a coffin lid beside them
                    if (score < best) { best = score; x = ax; z = az; f = k; }
                }
            }
    }
    return best < 1e29f;
}

void LevelNav::Bake(Scene& w, float cellSize, float radius) {
    auto t0 = std::chrono::steady_clock::now();
    auto& reg = w.Registry();
    std::vector<Solid> solids;
    glm::vec3 lo(1e9f), hi(-1e9f);
    auto grow = [&](const glm::vec3& a, const glm::vec3& b) { lo = glm::min(lo, a); hi = glm::max(hi, b); };
    // what stands still and blocks: box colliders and the collision of shapes (buildings, stairs, roads...)
    for (auto [h, tf, bc, tag] : reg.view<TransformComponent, BoxColliderComponent, TagComponent>().each()) {
        if (!tag.active || bc.isTrigger) continue;
        if (reg.any_of<AnimatorComponent, BrainComponent>(h)) continue;
        if (auto* rb = reg.try_get<RigidBodyComponent>(h); rb && rb->type == BodyType::Dynamic) continue;
        glm::mat3 R = glm::mat3_cast(glm::quat(glm::radians(tf.rotation)));
        AddSolid(solids, tf.position + R * (bc.offset * tf.scale), R, bc.halfExtents * glm::abs(tf.scale));
    }
    for (auto [h, sh, tf, tag] : reg.view<ShapeComponent, TransformComponent, TagComponent>().each()) {
        if (!tag.active || !sh.collision || reg.any_of<BoxColliderComponent>(h)) continue;
        auto* mr = reg.try_get<MeshRendererComponent>(h);
        std::string key = mr && ShapeRegistry::IsShape(mr->mesh) ? mr->mesh : ShapeRegistry::Key(sh.type, sh.params);   // not built yet: from its settings
        glm::mat3 R = glm::mat3_cast(glm::quat(glm::radians(tf.rotation)));
        for (auto& lb : ShapeRegistry::PhysicsOf(key).colliders)
            AddSolid(solids, tf.position + R * (lb.center * tf.scale), R * glm::mat3_cast(glm::quat(glm::radians(lb.rotation))), lb.half * glm::abs(tf.scale));
    }
    for (auto& s : solids) grow(s.lo, s.hi);
    bool terrain = false;
    for (auto [h, tc, tag] : reg.view<TerrainComponent, TagComponent>().each()) { (void)tc; terrain |= tag.active; }
    for (auto [h, tf, tag] : reg.view<TransformComponent, TagComponent>().each()) {   // where things are (on terrain: the land around them)
        if (!tag.active) continue;
        if (reg.any_of<BrainComponent, AnimatorComponent>(h) || terrain) grow(tf.position - glm::vec3(terrain ? 40.0f : 4.0f), tf.position + glm::vec3(terrain ? 40.0f : 4.0f));
    }
    if (lo.x > hi.x) { nx = nz = 0; floors.clear(); return; }
    // at most 700 x 700 cells: big levels get bigger cells
    float span = std::max(hi.x - lo.x, hi.z - lo.z);
    cell = std::max(cellSize, span / 700.0f);
    origin = glm::vec3(lo.x, 0.0f, lo.z);
    nx = std::max(1, (int)std::ceil((hi.x - lo.x) / cell));
    nz = std::max(1, (int)std::ceil((hi.z - lo.z) / cell));
    floors.assign((size_t)nx * nz * kFloors, std::numeric_limits<float>::quiet_NaN());
    // solids in 8 m buckets
    const float B = 8.0f;
    int bx = (int)std::ceil((hi.x - lo.x) / B) + 1, bz = (int)std::ceil((hi.z - lo.z) / B) + 1;
    std::vector<std::vector<int>> buckets((size_t)bx * bz);
    for (int i = 0; i < (int)solids.size(); ++i) {
        int x0 = std::max(0, (int)((solids[i].lo.x - radius - lo.x) / B)), x1 = std::min(bx - 1, (int)((solids[i].hi.x + radius - lo.x) / B));
        int z0 = std::max(0, (int)((solids[i].lo.z - radius - lo.z) / B)), z1 = std::min(bz - 1, (int)((solids[i].hi.z + radius - lo.z) / B));
        for (int z = z0; z <= z1; ++z) for (int x = x0; x <= x1; ++x) buckets[(size_t)z * bx + x].push_back(i);
    }
    std::vector<float> cand;
    for (int z = 0; z < nz; ++z)
        for (int x = 0; x < nx; ++x) {
            float px = origin.x + (x + 0.5f) * cell, pz = origin.z + (z + 0.5f) * cell;
            const auto& near = buckets[(size_t)std::min(bz - 1, (int)((pz - lo.z) / B)) * bx + std::min(bx - 1, (int)((px - lo.x) / B))];
            cand.clear();
            float y;
            for (int i : near) if (TopAt(solids[i], px, pz, y)) cand.push_back(y);
            if (terrain && w.TerrainHeight(px, pz, y)) {
                float hx, hz;   // too steep to walk?
                bool okx = w.TerrainHeight(px + cell, pz, hx), okz = w.TerrainHeight(px, pz + cell, hz);
                if (!okx || !okz || (std::abs(hx - y) < cell * 1.2f && std::abs(hz - y) < cell * 1.2f)) cand.push_back(y);
            }
            std::sort(cand.begin(), cand.end());
            {   // tops closer than 30 cm are one floor: you stand on the highest (a stair's tread over the block under it)
                size_t m = 0;
                for (float c : cand) {
                    if (m > 0 && c - cand[m - 1] < 0.3f) cand[m - 1] = c;
                    else cand[m++] = c;
                }
                cand.resize(m);
            }
            int n = 0;
            for (float c : cand) {
                bool fits = true;   // room to stand: nothing solid from the knees to above the head
                for (int i : near) {
                    const Solid& s = solids[i];
                    if (s.hi.y < c + step || s.lo.y > c + 1.8f) continue;
                    for (float hgt : {step + 0.05f, 1.0f, 1.7f})   // knees just above the highest step
                        if (Inside(s, {px, c + hgt, pz}, radius)) { fits = false; break; }
                    if (!fits) break;
                }
                if (!fits) continue;
                floors[((size_t)z * nx + x) * kFloors + n] = c;
                if (++n == kFloors) break;
            }
        }
    // edges: a floor whose neighbours on a side are missing (a ledge, a wall) is too close for a walker's shoulders
    if (cell < radius * 1.8f) {
        std::vector<float> keep = floors;
        for (int z = 0; z < nz; ++z)
            for (int x = 0; x < nx; ++x)
                for (int f = 0; f < kFloors; ++f) {
                    float h = Y(x, z, f);
                    if (h != h) continue;
                    const int d4[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                    for (auto& d : d4) {
                        int ax = x + d[0], az = z + d[1];
                        if (ax < 0 || az < 0 || ax >= nx || az >= nz) continue;   // the map's border is not a wall
                        if (FloorNear(ax, az, h, step) < 0) { keep[((size_t)z * nx + x) * kFloors + f] = std::numeric_limits<float>::quiet_NaN(); break; }
                    }
                }
        floors.swap(keep);
    }
    walkable = 0;
    layers = 0;
    for (int z = 0; z < nz; ++z)
        for (int x = 0; x < nx; ++x) {
            int n = 0;
            for (int f = 0; f < kFloors; ++f) if (Has(x, z, f)) ++n;
            walkable += n;
            layers = std::max(layers, n);
        }
    bakeMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
    EMBER_INFO("Navigation: %d x %d cells of %.2f m, %d walkable, up to %d floors (%.0f ms)", nx, nz, cell, walkable, layers, bakeMs);
}

bool LevelNav::FindPath(const glm::vec3& from, const glm::vec3& to, std::vector<glm::vec3>& out) const {
    out.clear();
    if (!Ready()) return false;
    int sx, sz, sf, gx, gz, gf;
    if (!Nearest(from, sx, sz, sf) || !Nearest(to, gx, gz, gf)) return false;
    auto id = [&](int x, int z, int f) { return ((size_t)z * nx + x) * kFloors + f; };
    size_t start = id(sx, sz, sf), goal = id(gx, gz, gf);
    std::vector<float> g(floors.size(), 1e30f);
    std::vector<int64_t> came(floors.size(), -1);
    using Node = std::pair<float, size_t>;
    std::priority_queue<Node, std::vector<Node>, std::greater<Node>> open;
    auto hcost = [&](int x, int z) { return std::sqrt(float((x - gx) * (x - gx) + (z - gz) * (z - gz))); };
    g[start] = 0.0f;
    open.push({hcost(sx, sz), start});
    const int dirs[8][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1}};
    int expanded = 0;
    bool found = false;
    while (!open.empty() && expanded < 400000) {
        auto [fcost, cur] = open.top();
        open.pop();
        if (cur == goal) { found = true; break; }
        ++expanded;
        int f = (int)(cur % kFloors), cz = (int)(cur / kFloors / nx), cx = (int)(cur / kFloors % nx);
        float cy = Y(cx, cz, f);
        if (fcost - hcost(cx, cz) > g[cur] + 1e-3f) continue;   // an older, longer way here
        for (auto& d : dirs) {
            int ax = cx + d[0], az = cz + d[1];
            int af = FloorNear(ax, az, cy, step + cell * 0.6f);
            if (af < 0) continue;
            if (d[0] && d[1] && (FloorNear(cx + d[0], cz, cy, step + cell * 0.6f) < 0 || FloorNear(cx, cz + d[1], cy, step + cell * 0.6f) < 0)) continue;
            float ny = Y(ax, az, af);
            float cost = (d[0] && d[1] ? 1.4142f : 1.0f) + std::abs(ny - cy) / cell * 0.5f;
            size_t n = id(ax, az, af);
            if (g[cur] + cost < g[n]) {
                g[n] = g[cur] + cost;
                came[n] = (int64_t)cur;
                open.push({g[n] + hcost(ax, az), n});
            }
        }
    }
    if (!found) return false;
    std::vector<size_t> chain;
    for (int64_t c = (int64_t)goal; c >= 0; c = came[(size_t)c]) chain.push_back((size_t)c);
    std::reverse(chain.begin(), chain.end());
    auto point = [&](size_t c) {
        int f = (int)(c % kFloors), z = (int)(c / kFloors / nx), x = (int)(c / kFloors % nx);
        return glm::vec3(origin.x + (x + 0.5f) * cell, Y(x, z, f), origin.z + (z + 0.5f) * cell);
    };
    // straighten: skip cells while the straight walk between two points stays on floors close in height
    auto straight = [&](const glm::vec3& a, const glm::vec3& b) {
        float len = glm::length(glm::vec2(b.x - a.x, b.z - a.z));
        int steps = std::max(1, (int)(len / (cell * 0.5f)));
        float y = a.y;
        for (int k = 1; k <= steps; ++k) {
            glm::vec3 p = glm::mix(a, b, (float)k / steps);
            int x, z;
            if (!Cell(p, x, z)) return false;
            int f = FloorNear(x, z, y, step + cell * 0.3f);
            if (f < 0) return false;
            y = Y(x, z, f);
        }
        return std::abs(y - b.y) < step + 0.2f;
    };
    glm::vec3 here = from;
    size_t i = 0;
    while (i + 1 < chain.size()) {
        size_t far = i + 1;
        for (size_t j = std::min(chain.size() - 1, i + 60); j > i + 1; --j)
            if (straight(here, point(chain[j]))) { far = j; break; }
        here = point(chain[far]);
        out.push_back(here);
        i = far;
    }
    if (!out.empty()) out.back() = glm::vec3(to.x, out.back().y, to.z);
    return true;
}

const LevelNav& Scene::BakeNavigation() {
    if (!m_levelNav) m_levelNav = std::make_shared<LevelNav>();
    m_levelNav->Bake(*this, std::clamp(navigation.cell, 0.2f, 2.0f));
    return *m_levelNav;
}

}   // namespace ember
