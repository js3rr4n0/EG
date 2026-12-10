// Parametric shapes: buildings, stairs, ramps, walls, roads, crossings, fences, lamps, cars, props.
// Every value is editable in the editor; collision boxes follow the geometry.
#include "ember/Shapes.h"
#include "ember/Assets.h"
#include "ember/Procedural.h"

#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <unordered_map>

namespace ember {

// =============================================================== registry ===
float ShapeArgs::F(const std::string& key) const {
    if (params) { auto it = params->num.find(key); if (it != params->num.end()) return it->second; }
    if (info) if (auto* p = info->Find(key)) return p->def;
    return 0.0f;
}
glm::vec4 ShapeArgs::C(const std::string& key) const {
    glm::vec4 d(1.0f);
    if (info) if (auto* p = info->Find(key)) d = p->defVec;
    if (params)
        for (int i = 0; i < 4; ++i) { auto it = params->num.find(key + "." + "rgba"[i]); if (it != params->num.end()) d[i] = it->second; }
    return d;
}
glm::vec3 ShapeArgs::V(const std::string& key) const {
    glm::vec3 d(0.0f);
    if (info) if (auto* p = info->Find(key)) d = glm::vec3(p->defVec);
    if (params)
        for (int i = 0; i < 3; ++i) { auto it = params->num.find(key + "." + "xyz"[i]); if (it != params->num.end()) d[i] = it->second; }
    return d;
}

std::map<std::string, ShapeRegistry::Entry>& ShapeRegistry::All() {
    static std::map<std::string, Entry> all;
    return all;
}
bool ShapeRegistry::Register(const std::string& id, BehaviourInfo info, Builder build) {
    info.id = id;
    All()[id] = {std::move(info), std::move(build)};
    return true;
}
const BehaviourInfo* ShapeRegistry::Info(const std::string& id) {
    auto it = All().find(id);
    return it == All().end() ? nullptr : &it->second.info;
}

static float DefaultOf(const BehaviourInfo* info, const std::string& key) {
    if (!info) return NAN;
    if (auto* p = info->Find(key)) return p->def;
    size_t dot = key.rfind('.');
    if (dot != std::string::npos && dot + 2 == key.size())
        if (auto* p = info->Find(key.substr(0, dot))) {
            const char* comp = p->type == ParamType::Color ? "rgba" : "xyz";
            const char* f = std::strchr(comp, key.back());
            if (f) return p->defVec[(int)(f - comp)];
        }
    return NAN;
}

std::string ShapeRegistry::Key(const std::string& type, const BehaviourParams& params) {
    const BehaviourInfo* info = Info(type);
    std::string k = "shape:" + type;
    char sep = '?';
    for (auto& [name, v] : params.num) {
        float d = DefaultOf(info, name);
        if (!std::isnan(d) && std::abs(d - v) < 1e-5f) continue;
        char buf[48];
        std::snprintf(buf, sizeof(buf), "%.4g", v);
        k += sep; k += name; k += '='; k += buf;
        sep = '&';
    }
    return k;
}

bool ShapeRegistry::Parse(const std::string& key, std::string& type, BehaviourParams& params) {
    if (!IsShape(key)) return false;
    size_t q = key.find('?');
    type = key.substr(6, q == std::string::npos ? std::string::npos : q - 6);
    params.num.clear();
    if (q == std::string::npos) return true;
    size_t i = q + 1;
    while (i < key.size()) {
        size_t amp = key.find('&', i);
        std::string kv = key.substr(i, amp == std::string::npos ? std::string::npos : amp - i);
        size_t eq = kv.find('=');
        if (eq != std::string::npos) params.num[kv.substr(0, eq)] = (float)std::atof(kv.c_str() + eq + 1);
        if (amp == std::string::npos) break;
        i = amp + 1;
    }
    return true;
}

static std::unordered_map<std::string, ShapeRegistry::Physics>& PhysicsCache() {
    static std::unordered_map<std::string, ShapeRegistry::Physics> cache;
    return cache;
}

ShapeResult ShapeRegistry::Build(const std::string& key) {
    std::string type;
    BehaviourParams params;
    ShapeResult r;
    if (!Parse(key, type, params)) return r;
    auto it = All().find(type);
    if (it == All().end()) return r;
    ShapeArgs a{&it->second.info, &params};
    r = it->second.build(a);
    Physics ph;
    ph.colliders = r.colliders;
    ph.mapKind = r.mapKind;
    glm::vec3 mn(1e30f), mx(-1e30f);
    for (auto& p : r.parts)
        for (auto& v : p.mesh.vertices) { mn = glm::min(mn, v.position); mx = glm::max(mx, v.position); }
    if (mn.x > mx.x) mn = mx = glm::vec3(0.0f);
    ph.bmin = mn; ph.bmax = mx;
    PhysicsCache()[key] = std::move(ph);
    return r;
}

const ShapeRegistry::Physics& ShapeRegistry::PhysicsOf(const std::string& key) {
    auto& cache = PhysicsCache();
    auto it = cache.find(key);
    if (it != cache.end()) return it->second;
    Build(key);
    return cache[key];
}

// ================================================================ helpers ===
namespace {
using proc::MeshData;
using proc::PropPart;

glm::mat4 TRS(glm::vec3 t, glm::vec3 s, glm::vec3 rDeg = glm::vec3(0.0f)) {
    glm::mat4 m = glm::translate(glm::mat4(1.0f), t);
    if (rDeg.y != 0.0f) m = glm::rotate(m, glm::radians(rDeg.y), {0, 1, 0});
    if (rDeg.x != 0.0f) m = glm::rotate(m, glm::radians(rDeg.x), {1, 0, 0});
    if (rDeg.z != 0.0f) m = glm::rotate(m, glm::radians(rDeg.z), {0, 0, 1});
    return glm::scale(m, s);
}
void Box(MeshData& d, glm::vec3 c, glm::vec3 s, glm::vec3 r = glm::vec3(0.0f)) { d.Append(proc::Cube(), TRS(c, s, r)); }
void Cyl(MeshData& d, glm::vec3 c, glm::vec3 s, glm::vec3 r = glm::vec3(0.0f), int seg = 16) { d.Append(proc::Cylinder(seg), TRS(c, s, r)); }

void Tri(MeshData& d, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 n) {
    if (glm::dot(glm::cross(b - a, c - a), n) < 0.0f) std::swap(b, c);
    uint32_t base = (uint32_t)d.vertices.size();
    glm::vec3 t = std::abs(n.y) > 0.7f ? glm::vec3(1, 0, 0) : glm::normalize(glm::cross(glm::vec3(0, 1, 0), n));
    glm::vec3 bt = glm::cross(n, t);
    for (auto& p : {a, b, c}) d.vertices.push_back({p, n, glm::vec2(glm::dot(p, t), glm::dot(p, bt))});
    d.indices.insert(d.indices.end(), {base, base + 1, base + 2});
}
void Quad(MeshData& d, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 e, glm::vec3 n) { Tri(d, a, b, c, n); Tri(d, a, c, e, n); }

// Convex profile in the (z, y) plane extruded along X from x0 to x1 (ramps, gables, wedges).
void Prism(MeshData& d, const std::vector<glm::vec2>& zy, float x0, float x1) {
    glm::vec2 cen(0.0f);
    for (auto& p : zy) cen += p;
    cen /= (float)zy.size();
    for (size_t i = 0; i < zy.size(); ++i) {
        glm::vec2 a = zy[i], b = zy[(i + 1) % zy.size()];
        glm::vec2 e = b - a;
        glm::vec2 n2 = glm::normalize(glm::vec2(-e.y, e.x));
        if (glm::dot(n2, (a + b) * 0.5f - cen) < 0.0f) n2 = -n2;
        glm::vec3 n(0.0f, n2.y, n2.x);
        Quad(d, {x0, a.y, a.x}, {x1, a.y, a.x}, {x1, b.y, b.x}, {x0, b.y, b.x}, n);
    }
    for (size_t i = 1; i + 1 < zy.size(); ++i) {
        Tri(d, {x0, zy[0].y, zy[0].x}, {x0, zy[i].y, zy[i].x}, {x0, zy[i + 1].y, zy[i + 1].x}, {-1, 0, 0});
        Tri(d, {x1, zy[0].y, zy[0].x}, {x1, zy[i].y, zy[i].x}, {x1, zy[i + 1].y, zy[i + 1].x}, {1, 0, 0});
    }
}

uint32_t Hash(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
    return x;
}
float Rand(uint32_t a, uint32_t b, uint32_t c, uint32_t d = 0) {
    return (Hash(a * 73856093U ^ Hash(b * 19349663U ^ Hash(c * 83492791U ^ d))) & 0xffffff) / 16777216.0f;
}

Material Flat(glm::vec3 c, float rough, float metal = 0.0f, glm::vec3 emissive = glm::vec3(0.0f)) {
    Material m;
    m.color = glm::vec4(c, 1.0f);
    m.roughness = rough;
    m.metallic = metal;
    m.emissive = emissive;
    return m;
}

// Surface materials share one list everywhere so the editor shows the same names.
const char* kSurfaces = "Plaster|Brick|Concrete|Wood planks|Stone|Painted metal|Asphalt|Roof tiles|Paving|Plain colour";
Material Surface(int kind, glm::vec4 color, float scale = 0.5f) {
    static const char* tex[] = {"textures/urban/plaster", "textures/urban/brick", "textures/urban/concrete", "textures/urban/planks",
                                "textures/nature/stone", "", "textures/urban/asphalt", "textures/urban/rooftile", "textures/urban/sidewalk", ""};
    static const float rough[] = {0.9f, 0.85f, 0.85f, 0.75f, 0.9f, 0.35f, 0.92f, 0.7f, 0.85f, 0.7f};
    static const float scl[] = {0.35f, 0.5f, 0.45f, 0.45f, 0.32f, 1.0f, 0.25f, 0.5f, 0.5f, 1.0f};
    kind = glm::clamp(kind, 0, 9);
    Material m;
    m.color = glm::vec4(glm::vec3(color), 1.0f);
    m.roughness = rough[kind];
    m.metallic = kind == 5 ? 0.6f : 0.0f;
    if (tex[kind][0]) {
        std::string base = tex[kind];
        m.albedo = Assets::GetTexture(base + "_albedo.png").get();
        m.normal = Assets::GetTexture(base + "_normal.png").get();
        if (m.albedo) {
            m.triplanar = true;
            m.triplanarScale = scl[kind] * scale / 0.5f;
        }
    }
    return m;
}
Material Glass(glm::vec4 c) { return Flat(glm::vec3(c), 0.06f, 0.6f); }
Material LitGlass(glm::vec4 c) {   // looks like the other windows by day, glows warm after sunset
    Material m = Flat(glm::vec3(c), 0.06f, 0.6f, {2.0f, 1.35f, 0.62f});
    m.nightGlow = true;
    return m;
}

// Sloped box whose top face runs from (zLow, yLow) up to (zHigh, yHigh); plus slabs underneath so
// nothing can walk into the solid part (stairs, ramps, roofs).
void SlopeColliders(std::vector<LocalBox>& out, float width, float zLow, float yLow, float zHigh, float yHigh, bool fillBelow,
                    float thickness = 0.4f) {
    glm::vec2 a(zLow, yLow), b(zHigh, yHigh);
    glm::vec2 dir = b - a;
    float len = glm::length(dir);
    if (len < 1e-4f) return;
    dir /= len;
    // rotation about X: local +Z points down-slope (toward a), local +Y is the surface normal
    glm::vec2 down = -dir;                                          // (z, y)
    float ang = glm::degrees(std::atan2(-down.y, down.x));           // R_x(t) * (0,0,1) = (0, -sin t, cos t)
    glm::vec2 nrm(-down.y, down.x);                                 // rotate +90: normal (z, y)
    if (nrm.y < 0.0f) nrm = -nrm;
    glm::vec2 mid = (a + b) * 0.5f - nrm * (thickness * 0.5f);
    out.push_back({{0.0f, mid.y, mid.x}, {width * 0.5f, thickness * 0.5f, len * 0.5f}, {ang, 0.0f, 0.0f}});
    if (!fillBelow) return;
    const int slabs = 4;
    for (int i = 0; i < slabs; ++i) {
        float t0 = (float)i / slabs, t1 = (float)(i + 1) / slabs;
        float z0 = glm::mix(zLow, zHigh, t0), z1 = glm::mix(zLow, zHigh, t1);
        float top = std::min(glm::mix(yLow, yHigh, t0), glm::mix(yLow, yHigh, t1)) - thickness * 0.5f;
        float bottom = std::min(yLow, yHigh);
        if (top - bottom < 0.05f) continue;
        out.push_back({{0.0f, (top + bottom) * 0.5f, (z0 + z1) * 0.5f}, {width * 0.5f, (top - bottom) * 0.5f, std::abs(z1 - z0) * 0.5f}, {0, 0, 0}});
    }
}
} // namespace

// =============================================================== building ===
static ShapeResult BuildBuilding(const ShapeArgs& a) {
    int floors = std::max(1, a.I("floors"));
    float w = std::max(2.0f, a.F("width")), d = std::max(2.0f, a.F("depth")), fh = std::max(2.2f, a.F("floorHeight"));
    float h = floors * fh;
    int roof = a.I("roof"), style = a.I("windows");
    uint32_t seed = (uint32_t)a.I("seed");
    glm::vec4 wallC = a.C("wallColor"), trimC = a.C("trimColor"), roofC = a.C("roofColor"), glassC = a.C("glassColor");
    float lit = a.F("litWindows"), spacing = std::max(1.2f, a.F("windowSpacing"));
    bool shop = a.B("shopFront"), balconies = a.B("balconies"), door = a.B("door");

    MeshData wall, trim, glass, glow, roofM, doorM, awning, metal;
    Box(wall, {0, h * 0.5f, 0}, {w, h, d});
    Box(trim, {0, 0.2f, 0}, {w + 0.16f, 0.4f, d + 0.16f});
    for (int f = 1; f < floors; ++f) Box(trim, {0, f * fh, 0}, {w + 0.1f, 0.14f, d + 0.1f});
    Box(trim, {0, h - 0.1f, 0}, {w + 0.26f, 0.2f, d + 0.26f});

    // windows on the four facades: side 0 front (-Z), 1 back (+Z), 2 left (-X), 3 right (+X)
    auto facade = [&](int side, float len, int f) {
        float half = (side < 2 ? d : w) * 0.5f;
        float s = (side == 0 || side == 2) ? -1.0f : 1.0f;
        auto place = [&](float u, float y, glm::vec3 size) -> glm::vec3 {   // u along the facade, y height, out = normal offset
            return side < 2 ? glm::vec3(u, y, s * (half + size.z)) : glm::vec3(s * (half + size.z), y, u);
        };
        auto sz = [&](float along, float hgt, float depth) { return side < 2 ? glm::vec3(along, hgt, depth) : glm::vec3(depth, hgt, along); };
        float y0 = f * fh;
        if (f == 0 && side == 0 && shop) {
            float gw = std::max(1.0f, len - 1.4f);
            Box(glass, place(0, y0 + 1.45f, {0, 0, 0.02f}), sz(gw, 2.3f, 0.04f));
            Box(trim, place(0, y0 + 0.3f, {0, 0, 0.08f}), sz(gw + 0.2f, 0.12f, 0.16f));
            Box(trim, place(0, y0 + 2.66f, {0, 0, 0.06f}), sz(gw + 0.2f, 0.12f, 0.12f));
            for (float u = -gw * 0.5f; u <= gw * 0.5f + 0.01f; u += std::max(1.0f, gw / std::max(1, (int)(gw / 2.2f))))
                Box(trim, place(u, y0 + 1.45f, {0, 0, 0.05f}), sz(0.08f, 2.3f, 0.1f));
            awning.Append(proc::Cube(), TRS(place(0, y0 + fh - 0.35f, {0, 0, 0.75f}), sz(gw + 0.4f, 0.08f, 1.5f),
                                            side < 2 ? glm::vec3(s * 14.0f, 0, 0) : glm::vec3(0, 0, -s * 14.0f)));
            return;
        }
        if (style == 3) return;
        if (style == 1) {   // wide strips
            float sw = std::max(0.8f, len - 1.0f);
            bool on = Rand(seed, f, side, 7) < lit;
            Box(on ? glow : glass, place(0, y0 + fh * 0.55f, {0, 0, 0.02f}), sz(sw, 1.25f, 0.04f));
            Box(trim, place(0, y0 + fh * 0.55f - 0.68f, {0, 0, 0.08f}), sz(sw + 0.1f, 0.1f, 0.16f));
            return;
        }
        int n = std::max(1, (int)((len - 0.8f) / spacing));
        if (style == 2) n = std::max(1, n / 2);
        float step = len / n;
        for (int i = 0; i < n; ++i) {
            float u = -len * 0.5f + step * (i + 0.5f);
            if (f == 0 && side == 0 && door && std::abs(u) < step * 0.55f) continue;   // door goes here
            float ww = std::min(1.2f, step * 0.6f), wh = std::min(1.45f, fh * 0.48f);
            float y = y0 + fh * 0.55f;
            bool on = Rand(seed, f * 64 + i, side, 3) < lit;
            Box(on ? glow : glass, place(u, y, {0, 0, 0.015f}), sz(ww, wh, 0.03f));
            Box(trim, place(u, y - wh * 0.5f - 0.05f, {0, 0, 0.07f}), sz(ww + 0.22f, 0.1f, 0.14f));   // sill
            Box(trim, place(u, y + wh * 0.5f + 0.06f, {0, 0, 0.04f}), sz(ww + 0.16f, 0.12f, 0.08f));  // lintel
            if (balconies && f > 0 && side == 0 && i % 2 == 0) {
                Box(trim, place(u, y0 + 0.06f, {0, 0, 0.55f}), sz(ww + 0.9f, 0.14f, 1.1f));
                Box(metal, place(u, y0 + 0.6f, {0, 0, 1.08f}), sz(ww + 0.9f, 0.06f, 0.05f));
                for (int k = -2; k <= 2; ++k) Box(metal, place(u + k * (ww + 0.8f) / 4.0f, y0 + 0.36f, {0, 0, 1.08f}), sz(0.04f, 0.5f, 0.04f));
            }
        }
    };
    for (int f = 0; f < floors; ++f) {
        facade(0, w, f); facade(1, w, f); facade(2, d, f); facade(3, d, f);
    }
    if (door) {
        float dw = shop ? 1.6f : 1.2f;
        Box(doorM, {0, 1.1f, -(d * 0.5f + 0.03f)}, {dw, 2.2f, 0.06f});
        Box(trim, {0, 2.32f, -(d * 0.5f + 0.06f)}, {dw + 0.3f, 0.14f, 0.12f});
        if (!shop) Box(trim, {0, 2.55f, -(d * 0.5f + 0.4f)}, {dw + 0.9f, 0.1f, 0.8f});   // canopy
        Box(trim, {0, 0.08f, -(d * 0.5f + 0.35f)}, {dw + 0.6f, 0.16f, 0.7f});         // step
    }

    ShapeResult r;
    r.colliders.push_back({{0, h * 0.5f, 0}, {w * 0.5f, h * 0.5f, d * 0.5f}, {0, 0, 0}});
    float ov = 0.35f;
    if (roof == 0 || roof == 3) {   // flat (with railing)
        Box(roofM, {0, h + 0.05f, 0}, {w - 0.1f, 0.1f, d - 0.1f});
        if (roof == 0) {
            Box(trim, {0, h + 0.45f, d * 0.5f}, {w + 0.26f, 0.7f, 0.22f});
            Box(trim, {0, h + 0.45f, -d * 0.5f}, {w + 0.26f, 0.7f, 0.22f});
            Box(trim, {w * 0.5f, h + 0.45f, 0}, {0.22f, 0.7f, d});
            Box(trim, {-w * 0.5f, h + 0.45f, 0}, {0.22f, 0.7f, d});
            r.colliders.push_back({{0, h + 0.45f, d * 0.5f}, {w * 0.5f, 0.35f, 0.11f}, {0, 0, 0}});
            r.colliders.push_back({{0, h + 0.45f, -d * 0.5f}, {w * 0.5f, 0.35f, 0.11f}, {0, 0, 0}});
            r.colliders.push_back({{w * 0.5f, h + 0.45f, 0}, {0.11f, 0.35f, d * 0.5f}, {0, 0, 0}});
            r.colliders.push_back({{-w * 0.5f, h + 0.45f, 0}, {0.11f, 0.35f, d * 0.5f}, {0, 0, 0}});
        }
        if (Rand(seed, 1, 2, 3) < 0.7f) {   // rooftop units
            Box(metal, {w * (Rand(seed, 4, 5, 6) - 0.5f) * 0.5f, h + 0.55f, d * (Rand(seed, 7, 8, 9) - 0.5f) * 0.4f}, {1.4f, 0.9f, 1.1f});
            Box(metal, {-w * 0.2f, h + 0.9f, d * 0.15f}, {0.6f, 1.6f, 0.6f});
        }
    } else if (roof == 1) {         // pitched (ridge along X)
        float rh = std::min(w, d) * 0.32f;
        float run = d * 0.5f + ov;
        float drop = ov * rh / (d * 0.5f);
        Prism(wall, {{-d * 0.5f, h}, {d * 0.5f, h}, {0.0f, h + rh}}, -w * 0.5f, w * 0.5f);   // gables
        float len = std::sqrt(run * run + (rh + drop) * (rh + drop));
        float ang = glm::degrees(std::atan2(rh + drop, run));
        for (int s = -1; s <= 1; s += 2) {
            glm::vec3 c(0.0f, h + rh - (rh + drop) * 0.5f + 0.08f, s * run * 0.5f);
            roofM.Append(proc::Cube(), TRS(c, {w + ov * 2.0f, 0.16f, len}, {s * ang, 0, 0}));
        }
        Box(trim, {0, h + rh + 0.06f, 0}, {w + ov * 2.0f + 0.05f, 0.14f, 0.3f});          // ridge cap
        std::vector<LocalBox> tmp;
        SlopeColliders(tmp, w, -run, h - drop, 0.0f, h + rh, false, 0.5f);
        SlopeColliders(tmp, w, run, h - drop, 0.0f, h + rh, false, 0.5f);
        r.colliders.insert(r.colliders.end(), tmp.begin(), tmp.end());
    } else {                        // hipped: four sloped faces
        float rh = std::min(w, d) * 0.3f;
        float hx = w * 0.5f + ov, hz = d * 0.5f + ov;
        float ridge = std::max(0.0f, hx - hz);
        glm::vec3 e0(-hx, h - 0.05f, -hz), e1(hx, h - 0.05f, -hz), e2(hx, h - 0.05f, hz), e3(-hx, h - 0.05f, hz);
        glm::vec3 r0(-ridge, h + rh, 0.0f), r1(ridge, h + rh, 0.0f);
        auto nrm = [](glm::vec3 a, glm::vec3 b, glm::vec3 c) {
            glm::vec3 n = glm::normalize(glm::cross(b - a, c - a));
            return n.y < 0.0f ? -n : n;
        };
        Quad(roofM, e0, e1, r1, r0, nrm(e0, e1, r1));
        Quad(roofM, e2, e3, r0, r1, nrm(e2, e3, r0));
        Tri(roofM, e1, e2, r1, nrm(e1, e2, r1));
        Tri(roofM, e3, e0, r0, nrm(e3, e0, r0));
        Box(trim, {0, h - 0.02f, 0}, {w + ov * 2.0f, 0.12f, d + ov * 2.0f});               // eaves / soffit
        std::vector<LocalBox> tmp;
        SlopeColliders(tmp, w, -hz, h, 0.0f, h + rh, false, 0.5f);
        SlopeColliders(tmp, w, hz, h, 0.0f, h + rh, false, 0.5f);
        r.colliders.insert(r.colliders.end(), tmp.begin(), tmp.end());
    }
    int wallMat = a.I("wallMaterial");
    bool flat = roof == 0 || roof == 3;   // flat roofs: grey gravel/concrete with a hint of the roof colour
    Material roofMat = Surface(flat ? 2 : 7, flat ? glm::mix(glm::vec4(0.52f, 0.52f, 0.5f, 1.0f), roofC, 0.15f) : roofC, 0.5f);
    roofMat.doubleSided = true;
    Material aw = Flat(glm::vec3(a.C("awningColor")), 0.8f);
    aw.doubleSided = true;
    r.parts = {{wall, Surface(wallMat, wallC)}, {trim, Surface(2, trimC, 0.6f)}, {glass, Glass(glassC)}, {glow, LitGlass(glassC)},
               {roofM, roofMat}, {doorM, Surface(3, {0.55f, 0.36f, 0.22f, 1.0f})}, {awning, aw},
               {metal, Flat({0.55f, 0.56f, 0.58f}, 0.4f, 0.8f)}};
    r.mapKind = 1;
    return r;
}
EMBER_SHAPE(Building,
    BehaviourInfo("Building", "Buildings", "Houses, shops, apartment blocks and towers. Every part is adjustable.", "building")
        .Int("floors", "Floors", 3, 1, 40)
        .Float("width", "Width", 10.0f, 3.0f, 60.0f, "Metres along the front")
        .Float("depth", "Depth", 8.0f, 3.0f, 60.0f, "Metres front to back")
        .Float("floorHeight", "Floor height", 3.2f, 2.4f, 6.0f)
        .Choice("wallMaterial", "Walls", kSurfaces, 0)
        .Color("wallColor", "Wall colour", {0.88f, 0.8f, 0.68f, 1.0f})
        .Color("trimColor", "Trim colour", {0.62f, 0.58f, 0.52f, 1.0f})
        .Choice("roof", "Roof", "Flat with railing|Pitched|Hipped|Flat", 1)
        .Color("roofColor", "Roof colour", {0.62f, 0.26f, 0.18f, 1.0f})
        .Choice("windows", "Windows", "Grid|Wide strips|Few|None", 0)
        .Float("windowSpacing", "Window spacing", 2.6f, 1.4f, 6.0f)
        .Color("glassColor", "Glass colour", {0.14f, 0.18f, 0.22f, 1.0f})
        .Float("litWindows", "Lit at night", 0.35f, 0.0f, 1.0f, "Share of windows glowing after sunset")
        .Bool("door", "Front door", true)
        .Bool("shopFront", "Shop front", false, "Big glass front and awning on the ground floor")
        .Color("awningColor", "Awning colour", {0.75f, 0.2f, 0.15f, 1.0f})
        .Bool("balconies", "Balconies", false)
        .Int("seed", "Variation", 0, 0, 999, "Changes which windows are lit and the rooftop details"),
    BuildBuilding)

// ================================================================= stairs ===
static ShapeResult BuildStairs(const ShapeArgs& a) {
    int steps = std::max(1, a.I("steps"));
    float w = a.F("width"), H = a.F("height"), L = a.F("length");
    float rise = H / steps, run = L / steps;
    bool solid = a.B("solid");
    MeshData m, rail;
    for (int i = 0; i < steps; ++i) {
        float top = (i + 1) * rise;
        float z0 = L * 0.5f - (i + 1) * run, z1 = L * 0.5f - i * run;   // climbs toward -Z (forward)
        if (solid) Box(m, {0, top * 0.5f, (z0 + z1) * 0.5f}, {w, top, run});
        else Box(m, {0, top - 0.06f, (z0 + z1) * 0.5f}, {w, 0.12f, run + 0.02f});
    }
    if (!solid) {   // stringers
        float len = std::sqrt(L * L + H * H), ang = glm::degrees(std::atan2(H, L));
        for (int s = -1; s <= 1; s += 2) m.Append(proc::Cube(), TRS({s * (w * 0.5f - 0.06f), H * 0.5f - 0.1f, 0}, {0.12f, 0.3f, len}, {ang, 0, 0}));
    }
    if (a.B("railings")) {
        float len = std::sqrt(L * L + H * H), ang = glm::degrees(std::atan2(H, L));
        for (int s = -1; s <= 1; s += 2) {
            rail.Append(proc::Cube(), TRS({s * (w * 0.5f - 0.05f), H * 0.5f + 0.95f, 0}, {0.06f, 0.06f, len}, {ang, 0, 0}));
            int posts = std::max(2, (int)(L / 1.2f) + 1);
            for (int k = 0; k < posts; ++k) {
                float t = (float)k / (posts - 1);
                float z = L * 0.5f - t * L, y = t * H;
                Box(rail, {s * (w * 0.5f - 0.05f), y + 0.5f, z}, {0.05f, 0.95f, 0.05f});
            }
        }
    }
    ShapeResult r;
    SlopeColliders(r.colliders, w, L * 0.5f, 0.0f, -L * 0.5f, H, solid, 0.5f);
    r.colliders.push_back({{0, H - 0.1f, -L * 0.5f + run * 0.5f}, {w * 0.5f, 0.1f, run * 0.5f}, {0, 0, 0}});   // top landing
    r.parts = {{m, Surface(a.I("material"), a.C("color"))}, {rail, Flat({0.2f, 0.2f, 0.22f}, 0.4f, 0.9f)}};
    return r;
}
EMBER_SHAPE(Stairs,
    BehaviourInfo("Stairs", "Architecture", "A flight of steps going up toward the front (-Z). Characters walk up smoothly.", "stairs")
        .Int("steps", "Steps", 10, 1, 80)
        .Float("width", "Width", 2.0f, 0.5f, 30.0f)
        .Float("height", "Height", 2.0f, 0.2f, 30.0f, "Total height climbed")
        .Float("length", "Length", 3.0f, 0.3f, 40.0f)
        .Choice("material", "Material", kSurfaces, 2)
        .Color("color", "Colour", {0.8f, 0.78f, 0.74f, 1.0f})
        .Bool("solid", "Solid underneath", true)
        .Bool("railings", "Railings", false),
    BuildStairs)

// =================================================================== ramp ===
static ShapeResult BuildRamp(const ShapeArgs& a) {
    float w = a.F("width"), L = a.F("length"), H = a.F("height");
    MeshData m;
    Prism(m, {{L * 0.5f, 0.0f}, {-L * 0.5f, 0.0f}, {-L * 0.5f, H}}, -w * 0.5f, w * 0.5f);
    ShapeResult r;
    SlopeColliders(r.colliders, w, L * 0.5f, 0.0f, -L * 0.5f, H, true, 0.5f);
    r.parts = {{m, Surface(a.I("material"), a.C("color"))}};
    return r;
}
EMBER_SHAPE(Ramp,
    BehaviourInfo("Ramp", "Architecture", "A slope rising toward the front (-Z): jumps for cars, paths, skate parks.", "ramp")
        .Float("width", "Width", 4.0f, 0.5f, 40.0f)
        .Float("length", "Length", 6.0f, 0.5f, 80.0f)
        .Float("height", "Height", 1.5f, 0.1f, 30.0f)
        .Choice("material", "Material", kSurfaces, 2)
        .Color("color", "Colour", {0.75f, 0.75f, 0.75f, 1.0f}),
    BuildRamp)

// =================================================================== wall ===
static ShapeResult BuildWall(const ShapeArgs& a) {
    float W = a.F("width"), H = a.F("height"), T = a.F("thickness");
    int open = a.I("opening");
    float ow = a.F("openingWidth"), oh = a.F("openingHeight"), sill = open == 2 ? a.F("sill") : 0.0f, off = a.F("openingOffset");
    MeshData m, trim, glass;
    ShapeResult r;
    auto piece = [&](float x0, float x1, float y0, float y1) {
        if (x1 - x0 < 0.01f || y1 - y0 < 0.01f) return;
        Box(m, {(x0 + x1) * 0.5f, (y0 + y1) * 0.5f, 0}, {x1 - x0, y1 - y0, T});
        r.colliders.push_back({{(x0 + x1) * 0.5f, (y0 + y1) * 0.5f, 0}, {(x1 - x0) * 0.5f, (y1 - y0) * 0.5f, T * 0.5f}, {0, 0, 0}});
    };
    if (open == 0) piece(-W * 0.5f, W * 0.5f, 0.0f, H);
    else {
        ow = std::min(ow, W - 0.2f);
        oh = std::min(oh, H - sill - 0.1f);
        float x0 = glm::clamp(off - ow * 0.5f, -W * 0.5f + 0.05f, W * 0.5f - ow - 0.05f), x1 = x0 + ow;
        piece(-W * 0.5f, x0, 0.0f, H);
        piece(x1, W * 0.5f, 0.0f, H);
        piece(x0, x1, sill + oh, H);
        piece(x0, x1, 0.0f, sill);
        float fz = T * 0.5f + 0.02f;
        for (int s = -1; s <= 1; s += 2) {
            Box(trim, {(x0 + x1) * 0.5f, sill + oh + 0.06f, s * fz}, {ow + 0.24f, 0.12f, 0.05f});
            Box(trim, {x0 - 0.06f, sill + oh * 0.5f, s * fz}, {0.12f, oh, 0.05f});
            Box(trim, {x1 + 0.06f, sill + oh * 0.5f, s * fz}, {0.12f, oh, 0.05f});
            if (open == 2) Box(trim, {(x0 + x1) * 0.5f, sill - 0.05f, s * (fz + 0.04f)}, {ow + 0.24f, 0.1f, 0.12f});
        }
        if (open == 2 && a.B("glass")) Box(glass, {(x0 + x1) * 0.5f, sill + oh * 0.5f, 0}, {ow, oh, 0.03f});
    }
    if (a.B("cap")) Box(trim, {0, H + 0.05f, 0}, {W + 0.08f, 0.1f, T + 0.1f});
    r.parts = {{m, Surface(a.I("material"), a.C("color"))}, {trim, Surface(2, a.C("trimColor"), 0.6f)},
               {glass, Glass({0.2f, 0.25f, 0.28f, 1.0f})}};
    r.mapKind = H > 1.5f ? 1 : 0;
    return r;
}
EMBER_SHAPE(Wall,
    BehaviourInfo("Wall", "Architecture", "A wall piece with an optional door, window or wide opening. Combine them into rooms and houses.", "wall")
        .Float("width", "Width", 4.0f, 0.2f, 60.0f)
        .Float("height", "Height", 3.0f, 0.2f, 30.0f)
        .Float("thickness", "Thickness", 0.25f, 0.05f, 4.0f)
        .Choice("opening", "Opening", "None|Door|Window|Wide opening", 0)
        .Float("openingWidth", "Opening width", 1.2f, 0.3f, 30.0f)
        .Float("openingHeight", "Opening height", 2.2f, 0.3f, 20.0f)
        .Float("sill", "Window sill height", 1.0f, 0.0f, 5.0f)
        .Float("openingOffset", "Opening position", 0.0f, -30.0f, 30.0f, "Left / right from the centre")
        .Bool("glass", "Glass in windows", true)
        .Bool("cap", "Top cap", false)
        .Choice("material", "Material", kSurfaces, 1)
        .Color("color", "Colour", {0.72f, 0.42f, 0.32f, 1.0f})
        .Color("trimColor", "Trim colour", {0.82f, 0.8f, 0.76f, 1.0f}),
    BuildWall)

// =================================================================== road ===
static void Markings(MeshData& white, MeshData& yellow, float length, float roadW, int lanes, float laneW, int style) {
    const float y = 0.012f;
    if (style == 3) return;
    // edge lines
    for (int s = -1; s <= 1; s += 2) Box(white, {s * (roadW * 0.5f - 0.25f), y, 0}, {0.14f, 0.02f, length});
    // lane dividers (dashed white) and the centre line
    for (int i = 1; i < lanes; ++i) {
        float x = -roadW * 0.5f + i * laneW;
        bool centre = (i * 2 == lanes);
        if (centre && style == 1) { Box(white, {x, y, 0}, {0.14f, 0.02f, length}); continue; }
        if (centre && style == 2) {
            for (int s = -1; s <= 1; s += 2) Box(yellow, {x + s * 0.12f, y, 0}, {0.12f, 0.02f, length});
            continue;
        }
        int dashes = std::max(1, (int)(length / 6.0f));
        float stepZ = length / dashes;
        for (int k = 0; k < dashes; ++k) Box(white, {x, y, -length * 0.5f + stepZ * (k + 0.5f)}, {0.14f, 0.02f, std::min(3.0f, stepZ * 0.5f)});
    }
}
static ShapeResult BuildRoad(const ShapeArgs& a) {
    float L = a.F("length");
    int lanes = std::max(1, a.I("lanes"));
    float laneW = a.F("laneWidth"), roadW = lanes * laneW;
    int walks = a.I("sidewalks");
    float sw = a.F("sidewalkWidth"), curb = a.F("curbHeight");
    MeshData asphalt, white, yellow, side, curbM;
    ShapeResult r;
    Box(asphalt, {0, -0.15f, 0}, {roadW, 0.3f, L});
    r.colliders.push_back({{0, -0.15f, 0}, {roadW * 0.5f, 0.15f, L * 0.5f}, {0, 0, 0}});
    Markings(white, yellow, L, roadW, lanes, laneW, a.I("markings"));
    if (a.B("crosswalk"))
        for (int e = -1; e <= 1; e += 2)
            for (float x = -roadW * 0.5f + 0.5f; x < roadW * 0.5f - 0.3f; x += 1.0f) Box(white, {x + 0.25f, 0.012f, e * (L * 0.5f - 1.6f)}, {0.5f, 0.02f, 2.6f});
    for (int s = -1; s <= 1; s += 2) {
        if (walks == 3 || (walks == 1 && s > 0) || (walks == 2 && s < 0)) continue;
        float x = s * (roadW * 0.5f + sw * 0.5f);
        Box(side, {x, (curb - 0.3f) * 0.5f, 0}, {sw, 0.3f + curb, L});
        Box(curbM, {s * (roadW * 0.5f + 0.1f), curb * 0.5f - 0.1f + 0.012f, 0}, {0.2f, curb + 0.2f, L});
        r.colliders.push_back({{x, (curb - 0.3f) * 0.5f, 0}, {sw * 0.5f, (0.3f + curb) * 0.5f, L * 0.5f}, {0, 0, 0}});
    }
    r.parts = {{asphalt, Surface(6, a.C("color"))}, {white, Flat({0.92f, 0.92f, 0.9f}, 0.6f)}, {yellow, Flat({0.95f, 0.72f, 0.1f}, 0.6f)},
               {side, Surface(8, a.C("sidewalkColor"))}, {curbM, Surface(2, {0.75f, 0.75f, 0.74f, 1.0f})}};
    r.mapKind = 2;
    return r;
}
EMBER_SHAPE(Road,
    BehaviourInfo("Road", "Roads", "A straight road with lanes, markings and sidewalks. Snap pieces end to end; cars drive on it.", "road")
        .Float("length", "Length", 24.0f, 2.0f, 600.0f)
        .Int("lanes", "Lanes", 2, 1, 8)
        .Float("laneWidth", "Lane width", 3.5f, 2.0f, 6.0f)
        .Choice("markings", "Centre line", "Dashed|Solid|Double yellow|No markings", 0)
        .Choice("sidewalks", "Sidewalks", "Both sides|Left only|Right only|None", 0)
        .Float("sidewalkWidth", "Sidewalk width", 2.5f, 0.5f, 10.0f)
        .Float("curbHeight", "Curb height", 0.15f, 0.0f, 0.4f)
        .Bool("crosswalk", "Crosswalks at the ends", false)
        .Color("color", "Asphalt colour", {1.0f, 1.0f, 1.0f, 1.0f})
        .Color("sidewalkColor", "Sidewalk colour", {0.9f, 0.88f, 0.84f, 1.0f}),
    BuildRoad)

static ShapeResult BuildCrossing(const ShapeArgs& a) {
    int lanes = std::max(1, a.I("lanes"));
    float roadW = lanes * a.F("laneWidth"), sw = a.F("sidewalkWidth"), curb = a.F("curbHeight");
    MeshData asphalt, white, side;
    ShapeResult r;
    float S = roadW + sw * 2.0f;
    Box(asphalt, {0, -0.15f, 0}, {roadW, 0.3f, S});
    Box(asphalt, {0, -0.15f, 0}, {S, 0.3f, roadW});
    r.colliders.push_back({{0, -0.15f, 0}, {roadW * 0.5f, 0.15f, S * 0.5f}, {0, 0, 0}});
    r.colliders.push_back({{0, -0.15f, 0}, {S * 0.5f, 0.15f, roadW * 0.5f}, {0, 0, 0}});
    for (int sx = -1; sx <= 1; sx += 2)
        for (int sz = -1; sz <= 1; sz += 2) {
            glm::vec3 c(sx * (roadW * 0.5f + sw * 0.5f), (curb - 0.3f) * 0.5f, sz * (roadW * 0.5f + sw * 0.5f));
            Box(side, c, {sw, 0.3f + curb, sw});
            r.colliders.push_back({c, {sw * 0.5f, (0.3f + curb) * 0.5f, sw * 0.5f}, {0, 0, 0}});
        }
    if (a.B("crosswalks"))
        for (int e = -1; e <= 1; e += 2)
            for (float t = -roadW * 0.5f + 0.5f; t < roadW * 0.5f - 0.3f; t += 1.0f) {
                Box(white, {t + 0.25f, 0.012f, e * (roadW * 0.5f + sw * 0.5f)}, {0.5f, 0.02f, sw * 0.9f});
                Box(white, {e * (roadW * 0.5f + sw * 0.5f), 0.012f, t + 0.25f}, {sw * 0.9f, 0.02f, 0.5f});
            }
    r.parts = {{asphalt, Surface(6, a.C("color"))}, {white, Flat({0.92f, 0.92f, 0.9f}, 0.6f)}, {side, Surface(8, a.C("sidewalkColor"))}};
    r.mapKind = 2;
    return r;
}
EMBER_SHAPE(Crossing,
    BehaviourInfo("Crossroads", "Roads", "A four-way intersection that matches roads with the same lanes and sidewalks.", "crossroads")
        .Int("lanes", "Lanes", 2, 1, 8)
        .Float("laneWidth", "Lane width", 3.5f, 2.0f, 6.0f)
        .Float("sidewalkWidth", "Sidewalk width", 2.5f, 0.5f, 10.0f)
        .Float("curbHeight", "Curb height", 0.15f, 0.0f, 0.4f)
        .Bool("crosswalks", "Crosswalks", true)
        .Color("color", "Asphalt colour", {1.0f, 1.0f, 1.0f, 1.0f})
        .Color("sidewalkColor", "Sidewalk colour", {0.9f, 0.88f, 0.84f, 1.0f}),
    BuildCrossing)

// ================================================================== fence ===
static ShapeResult BuildFence(const ShapeArgs& a) {
    float L = a.F("length"), H = a.F("height"), sp = std::max(0.5f, a.F("postSpacing"));
    int style = a.I("style");
    glm::vec4 col = a.C("color");
    MeshData m;
    ShapeResult r;
    int posts = std::max(2, (int)std::round(L / sp) + 1);
    if (style == 3) {
        Box(m, {0, H * 0.5f, 0}, {L, H, 0.45f});
        Box(m, {0, H + 0.06f, 0}, {L + 0.1f, 0.12f, 0.55f});
        r.parts = {{m, Surface(4, col, 0.5f)}};
    } else {
        for (int i = 0; i < posts; ++i) {
            float x = -L * 0.5f + L * i / (posts - 1);
            Box(m, {x, H * 0.5f, 0}, {style == 2 ? 0.06f : 0.12f, H, style == 2 ? 0.06f : 0.12f});
        }
        int rails = style == 1 ? 3 : 2;
        for (int k = 0; k < rails; ++k) {
            float y = style == 2 ? (k == 0 ? 0.1f : H - 0.05f) : H * (0.25f + 0.6f * k / std::max(1, rails - 1));
            Box(m, {0, y, 0}, {L, style == 2 ? 0.05f : 0.09f, 0.05f});
        }
        if (style == 0 || style == 2) {
            float gap = style == 0 ? 0.16f : 0.12f;
            for (float x = -L * 0.5f + gap; x < L * 0.5f - 0.05f; x += gap) {
                if (style == 0) Box(m, {x, H * 0.45f, 0.04f}, {0.09f, H * 0.9f, 0.025f});
                else Box(m, {x, H * 0.5f, 0}, {0.025f, H, 0.025f});
            }
        }
        r.parts = {{m, style == 2 ? Flat(glm::vec3(col), 0.4f, 0.8f) : Surface(3, col, 0.5f)}};
    }
    r.colliders.push_back({{0, H * 0.5f, 0}, {L * 0.5f, H * 0.5f, style == 3 ? 0.25f : 0.12f}, {0, 0, 0}});
    return r;
}
EMBER_SHAPE(Fence,
    BehaviourInfo("Fence", "Architecture", "Picket fences, rails, metal bars or a low stone wall.", "fence")
        .Float("length", "Length", 4.0f, 0.5f, 100.0f)
        .Float("height", "Height", 1.1f, 0.3f, 4.0f)
        .Choice("style", "Style", "Picket|Rails|Metal bars|Stone wall", 0)
        .Float("postSpacing", "Post spacing", 2.0f, 0.5f, 6.0f)
        .Color("color", "Colour", {0.95f, 0.93f, 0.88f, 1.0f}),
    BuildFence)

// ============================================================== lamp post ===
static ShapeResult BuildLamp(const ShapeArgs& a) {
    float H = a.F("height");
    int arms = a.I("arms");
    MeshData pole, bulb;
    Cyl(pole, {0, H * 0.5f, 0}, {0.13f, H, 0.13f}, {0, 0, 0}, 10);
    Cyl(pole, {0, 0.2f, 0}, {0.32f, 0.4f, 0.32f}, {0, 0, 0}, 10);
    glm::vec3 lc = glm::vec3(a.C("lightColor"));
    if (arms == 2) {
        Cyl(pole, {0, H + 0.05f, 0}, {0.36f, 0.1f, 0.36f}, {0, 0, 0}, 12);
        bulb.Append(proc::Sphere(12, 8), TRS({0, H + 0.32f, 0}, glm::vec3(0.42f)));
    } else {
        for (int s = 0; s <= arms; ++s) {
            float dir = s == 0 ? -1.0f : 1.0f;
            Box(pole, {0, H - 0.05f, dir * 0.5f}, {0.09f, 0.09f, 1.0f});
            Box(pole, {0, H - 0.16f, dir * 0.95f}, {0.42f, 0.14f, 0.55f});
            Box(bulb, {0, H - 0.25f, dir * 0.95f}, {0.34f, 0.05f, 0.46f});
        }
    }
    Material b = Flat(lc, 0.3f, 0.0f, lc * 4.0f);
    b.nightGlow = true;
    ShapeResult r;
    r.parts = {{pole, Flat(glm::vec3(a.C("color")), 0.45f, 0.8f)}, {bulb, b}};
    r.colliders.push_back({{0, H * 0.5f, 0}, {0.14f, H * 0.5f, 0.14f}, {0, 0, 0}});
    return r;
}
EMBER_SHAPE(LampPost,
    BehaviourInfo("Street lamp", "Street", "A lamp post that glows at night. Tip: add a point light with 'Only at night'.", "lamp")
        .Float("height", "Height", 4.6f, 1.5f, 14.0f)
        .Choice("arms", "Lamps", "One arm|Two arms|Globe on top", 0)
        .Color("color", "Pole colour", {0.14f, 0.15f, 0.16f, 1.0f})
        .Color("lightColor", "Light colour", {1.0f, 0.86f, 0.62f, 1.0f}),
    BuildLamp)

// ==================================================================== car ===
static ShapeResult BuildCar(const ShapeArgs& a) {
    int type = a.I("body");
    glm::vec3 paint = glm::vec3(a.C("paint"));
    MeshData body, glass, tire, rim, light, rear, chrome, dark, bed;
    // proportions per type: length, width, body height, cabin start/end (z), cabin height, wheel radius
    struct P { float L, W, bh, c0, c1, ch, wr, ride; };
    static const P kP[5] = {{4.3f, 1.8f, 0.55f, -0.75f, 1.25f, 0.5f, 0.36f, 0.35f},     // sedan
                            {3.8f, 1.75f, 0.58f, -0.6f, 1.75f, 0.55f, 0.34f, 0.35f},    // hatchback
                            {4.5f, 1.9f, 0.42f, -0.35f, 1.1f, 0.4f, 0.36f, 0.25f},     // sports
                            {5.2f, 1.95f, 0.65f, -1.4f, 0.4f, 0.62f, 0.42f, 0.5f},     // pickup
                            {4.9f, 1.95f, 0.75f, -2.0f, 2.35f, 0.95f, 0.38f, 0.4f}};   // van
    P p = kP[glm::clamp(type, 0, 4)];
    float yb = p.ride + p.bh * 0.5f;
    Box(body, {0, yb, 0}, {p.W, p.bh, p.L});
    Box(body, {0, yb - p.bh * 0.1f, -p.L * 0.5f + 0.15f}, {p.W - 0.04f, p.bh * 0.7f, 0.35f}, {-8, 0, 0});   // nose
    float ctop = p.ride + p.bh, cz = (p.c0 + p.c1) * 0.5f, cl = p.c1 - p.c0;
    Box(body, {0, ctop + p.ch * 0.5f, cz}, {p.W - 0.25f, p.ch, cl});                                       // cabin
    Box(glass, {0, ctop + p.ch * 0.5f, p.c0 - 0.02f}, {p.W - 0.35f, p.ch * 0.85f, 0.08f}, {type == 4 ? -10.0f : -35.0f, 0, 0});
    if (type != 3) Box(glass, {0, ctop + p.ch * 0.5f, p.c1 + 0.02f}, {p.W - 0.4f, p.ch * 0.8f, 0.08f}, {type == 4 ? 5.0f : 30.0f, 0, 0});
    else Box(glass, {0, ctop + p.ch * 0.55f, p.c1 + 0.01f}, {p.W - 0.5f, p.ch * 0.6f, 0.05f});
    for (int s = -1; s <= 1; s += 2) {
        Box(glass, {s * ((p.W - 0.25f) * 0.5f + 0.01f), ctop + p.ch * 0.55f, cz}, {0.04f, p.ch * 0.7f, cl - 0.3f});
        Box(chrome, {s * (p.W * 0.5f + 0.06f), ctop + 0.05f, p.c0 + 0.2f}, {0.12f, 0.08f, 0.16f});
        Box(light, {s * (p.W * 0.5f - 0.3f), yb + 0.08f, -p.L * 0.5f - 0.02f}, {0.42f, 0.14f, 0.06f});
        Box(rear, {s * (p.W * 0.5f - 0.25f), yb + 0.12f, p.L * 0.5f + 0.01f}, {0.36f, 0.14f, 0.05f});
        for (int f = -1; f <= 1; f += 2) {
            glm::vec3 wc(s * (p.W * 0.5f - 0.05f), p.wr, f * (p.L * 0.5f - 0.85f));
            Cyl(tire, wc, {p.wr * 2.0f, 0.26f, p.wr * 2.0f}, {0, 0, 90}, 18);
            Cyl(rim, wc + glm::vec3(s * 0.12f, 0, 0), {p.wr * 1.15f, 0.05f, p.wr * 1.15f}, {0, 0, 90}, 12);
        }
    }
    if (type == 3) {   // open bed
        float bz0 = p.c1 + 0.1f, bz1 = p.L * 0.5f;
        for (int s = -1; s <= 1; s += 2) Box(bed, {s * (p.W * 0.5f - 0.05f), ctop + 0.25f, (bz0 + bz1) * 0.5f}, {0.1f, 0.5f, bz1 - bz0});
        Box(bed, {0, ctop + 0.25f, bz1 - 0.05f}, {p.W, 0.5f, 0.1f});
    }
    Box(chrome, {0, p.ride + 0.08f, -p.L * 0.5f - 0.03f}, {p.W - 0.1f, 0.14f, 0.1f});
    Box(chrome, {0, p.ride + 0.1f, p.L * 0.5f + 0.03f}, {p.W - 0.1f, 0.14f, 0.1f});
    Box(dark, {0, yb - 0.02f, -p.L * 0.5f - 0.03f}, {0.7f, 0.16f, 0.04f});
    Material head = Flat({1, 1, 0.9f}, 0.2f, 0.0f, {2.5f, 2.4f, 2.0f});
    head.nightGlow = a.B("lightsAtNight");
    ShapeResult r;
    r.parts = {{body, Flat(paint, 0.22f, 0.65f)}, {glass, Flat({0.05f, 0.07f, 0.09f}, 0.05f, 0.4f)}, {tire, Flat({0.05f, 0.05f, 0.05f}, 0.9f)},
               {rim, Flat(glm::vec3(a.C("rims")), 0.25f, 1.0f)}, {light, head},
               {rear, Flat({0.8f, 0.05f, 0.03f}, 0.3f, 0.0f, {1.5f, 0.05f, 0.02f})}, {chrome, Flat({0.8f, 0.8f, 0.82f}, 0.15f, 1.0f)},
               {dark, Flat({0.06f, 0.06f, 0.07f}, 0.7f)}, {bed, Flat(paint * 0.8f, 0.4f, 0.4f)}};
    float cb = p.ride * 0.5f, ct = ctop + p.ch;
    r.colliders.push_back({{0, (cb + ct) * 0.5f, 0}, {p.W * 0.5f, (ct - cb) * 0.5f, p.L * 0.5f}, {0, 0, 0}});
    return r;
}
EMBER_SHAPE(Car,
    BehaviourInfo("Car", "Vehicles", "A car body: pick the type and paint. Add the 'Vehicle' behaviour to make it drivable.", "car")
        .Choice("body", "Type", "Sedan|Hatchback|Sports|Pickup|Van", 0)
        .Color("paint", "Paint", {0.75f, 0.08f, 0.06f, 1.0f})
        .Color("rims", "Rims", {0.75f, 0.75f, 0.78f, 1.0f})
        .Bool("lightsAtNight", "Headlights only at night", true),
    BuildCar)

// ================================================================== props ===
static ShapeResult BuildCrate(const ShapeArgs& a) {
    float S = a.F("size");
    MeshData wood, edge;
    Box(wood, {0, S * 0.5f, 0}, glm::vec3(S * 0.96f));
    for (int ax = 0; ax < 3; ++ax)
        for (int s = -1; s <= 1; s += 2)
            for (int t = -1; t <= 1; t += 2) {
                glm::vec3 c(0.0f, S * 0.5f, 0.0f), size(S);
                int b = (ax + 1) % 3, e = (ax + 2) % 3;
                c[b] += s * S * 0.47f; c[e] += t * S * 0.47f;
                size[b] = S * 0.08f; size[e] = S * 0.08f;
                Box(edge, c, size);
            }
    glm::vec4 c = a.C("color");
    ShapeResult r;
    r.parts = {{wood, Surface(3, c, 0.6f)}, {edge, Surface(3, c * glm::vec4(0.7f, 0.7f, 0.7f, 1.0f), 0.6f)}};
    r.colliders.push_back({{0, S * 0.5f, 0}, glm::vec3(S * 0.5f), {0, 0, 0}});
    return r;
}
EMBER_SHAPE(Crate,
    BehaviourInfo("Crate", "Props", "A wooden crate. Add 'Breakable' to smash it or a rigid body to push it.", "box")
        .Float("size", "Size", 1.0f, 0.2f, 5.0f)
        .Color("color", "Colour", {0.85f, 0.7f, 0.5f, 1.0f}),
    BuildCrate)

static ShapeResult BuildBarrel(const ShapeArgs& a) {
    float H = a.F("height");
    MeshData wood, bands, mark;
    Cyl(wood, {0, H * 0.5f, 0}, {H * 0.69f, H, H * 0.69f}, {0, 0, 0}, 18);
    for (float t : {0.17f, 0.5f, 0.83f}) Cyl(bands, {0, H * t, 0}, {H * 0.72f, H * 0.055f, H * 0.72f}, {0, 0, 0}, 18);
    if (a.B("hazard")) Box(mark, {0, H * 0.66f, -H * 0.35f}, {H * 0.3f, H * 0.18f, 0.02f});
    ShapeResult r;
    r.parts = {{wood, Flat(glm::vec3(a.C("color")), 0.45f, 0.3f)}, {bands, Flat(glm::vec3(a.C("bandColor")), 0.4f, 0.8f)},
               {mark, Flat({0.95f, 0.8f, 0.1f}, 0.5f)}};
    r.colliders.push_back({{0, H * 0.5f, 0}, {H * 0.33f, H * 0.5f, H * 0.33f}, {0, 0, 0}});
    return r;
}
EMBER_SHAPE(Barrel,
    BehaviourInfo("Barrel", "Props", "Oil drums and barrels. Add 'Explosive' to make them blow up.", "barrel")
        .Float("height", "Height", 0.9f, 0.3f, 3.0f)
        .Color("color", "Colour", {0.75f, 0.12f, 0.06f, 1.0f})
        .Color("bandColor", "Bands", {0.85f, 0.75f, 0.12f, 1.0f})
        .Bool("hazard", "Hazard sign", true),
    BuildBarrel)

static ShapeResult BuildBench(const ShapeArgs& a) {
    float L = a.F("length");
    MeshData wood, metal;
    for (int k = 0; k < 3; ++k) Box(wood, {0, 0.45f, -0.18f + k * 0.17f}, {L, 0.05f, 0.14f});
    for (int k = 0; k < 2; ++k) Box(wood, {0, 0.68f + k * 0.17f, 0.3f}, {L, 0.13f, 0.04f}, {-12, 0, 0});
    for (int s = -1; s <= 1; s += 2) {
        Box(metal, {s * (L * 0.5f - 0.15f), 0.22f, 0.0f}, {0.06f, 0.44f, 0.55f});
        Box(metal, {s * (L * 0.5f - 0.15f), 0.65f, 0.3f}, {0.06f, 0.5f, 0.06f}, {-12, 0, 0});
    }
    ShapeResult r;
    r.parts = {{wood, Surface(3, a.C("color"), 0.6f)}, {metal, Flat({0.15f, 0.15f, 0.16f}, 0.4f, 0.9f)}};
    r.colliders.push_back({{0, 0.25f, 0}, {L * 0.5f, 0.25f, 0.3f}, {0, 0, 0}});
    return r;
}
EMBER_SHAPE(Bench,
    BehaviourInfo("Bench", "Street", "A park bench.", "bench")
        .Float("length", "Length", 1.8f, 0.6f, 6.0f)
        .Color("color", "Wood colour", {0.8f, 0.6f, 0.4f, 1.0f}),
    BuildBench)

static ShapeResult BuildStall(const ShapeArgs& a) {
    float W = a.F("width");
    MeshData wood, cloth, goods;
    Box(wood, {0, 0.5f, 0}, {W, 1.0f, 1.0f});
    Box(wood, {0, 1.02f, 0}, {W + 0.1f, 0.06f, 1.1f});
    for (int s = -1; s <= 1; s += 2)
        for (int f = -1; f <= 1; f += 2) Box(wood, {s * (W * 0.5f - 0.05f), 1.25f, f * 0.55f}, {0.08f, 2.5f, 0.08f});
    int stripes = std::max(2, (int)(W / 0.5f));
    for (int i = 0; i < stripes; ++i) {
        float x = -W * 0.5f + (i + 0.5f) * W / stripes;
        cloth.Append(proc::Cube(), TRS({x, 2.45f, 0.0f}, {W / stripes, 0.05f, 1.6f}, {12, 0, 0}));
    }
    uint32_t seed = (uint32_t)a.I("seed");
    for (int i = 0; i < (int)(W * 3); ++i) {
        float x = -W * 0.5f + 0.2f + Rand(seed, i, 1) * (W - 0.4f), z = -0.35f + Rand(seed, i, 2) * 0.7f;
        goods.Append(proc::Sphere(8, 6), TRS({x, 1.12f, z}, glm::vec3(0.12f + Rand(seed, i, 3) * 0.06f)));
    }
    Material c = Flat(glm::vec3(a.C("awning")), 0.8f);
    c.doubleSided = true;
    ShapeResult r;
    r.parts = {{wood, Surface(3, {0.8f, 0.62f, 0.45f, 1.0f}, 0.6f)}, {cloth, c}, {goods, Flat(glm::vec3(a.C("goods")), 0.5f)}};
    r.colliders.push_back({{0, 0.55f, 0}, {W * 0.5f, 0.55f, 0.55f}, {0, 0, 0}});
    return r;
}
EMBER_SHAPE(MarketStall,
    BehaviourInfo("Market stall", "Street", "A market stand with an awning and goods on the counter.", "shop")
        .Float("width", "Width", 2.4f, 1.0f, 6.0f)
        .Color("awning", "Awning colour", {0.85f, 0.25f, 0.18f, 1.0f})
        .Color("goods", "Goods colour", {0.95f, 0.55f, 0.1f, 1.0f})
        .Int("seed", "Variation", 0, 0, 999),
    BuildStall)

static ShapeResult BuildTent(const ShapeArgs& a) {
    float W = a.F("size");
    MeshData cloth, pole;
    float half = W * 0.5f;
    Prism(cloth, {{-half, 0.0f}, {half, 0.0f}, {0.0f, W * 0.62f}}, -W * 0.6f, W * 0.6f);
    for (int s = -1; s <= 1; s += 2) Cyl(pole, {s * W * 0.6f, W * 0.31f, 0}, {0.06f, W * 0.62f, 0.06f}, {0, 0, 0}, 6);
    ShapeResult r;
    r.parts = {{cloth, Flat(glm::vec3(a.C("color")), 0.9f)}, {pole, Flat({0.35f, 0.24f, 0.12f}, 0.8f)}};
    r.colliders.push_back({{0, W * 0.25f, 0}, {W * 0.6f, W * 0.25f, half * 0.8f}, {0, 0, 0}});
    return r;
}
EMBER_SHAPE(Tent,
    BehaviourInfo("Tent", "Props", "A camping tent.", "tent")
        .Float("size", "Size", 2.2f, 1.0f, 8.0f)
        .Color("color", "Colour", {0.72f, 0.6f, 0.38f, 1.0f}),
    BuildTent)

} // namespace ember
