// Texture creator: tileable patterns (bricks, tiles, wood, cobblestone, hexagons, metal, rock, fabric...) with relief.
// The relief (a height map) becomes a normal map, so flat surfaces look carved. Paint colour or relief on top, look at it
// lit from any side, save the PNGs into the game and put them on the selected object. 2D objects (sprites) get the colour
// with the light baked in, so they look 3D too.
#include "Editor.h"
#include "Icons.h"
#include "Lang.h"

#include <imgui.h>
#include <stb_image.h>
#include <stb_image_write.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <filesystem>

namespace fs = std::filesystem;

namespace editor {
namespace {

// ------------------------------------------------------------------ noise (tileable) ---
inline float Hash(int x, int y, int s) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)s * 1442695041u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float)((h ^ (h >> 16)) & 0xffffff) / 16777216.0f;
}
inline int Wrap(int a, int p) { return ((a % p) + p) % p; }
inline float Smooth(float t) { return t * t * (3.0f - 2.0f * t); }
inline float Sat(float v) { return std::clamp(v, 0.0f, 1.0f); }
inline float Frac(float v) { return v - std::floor(v); }
// value noise on a lattice that repeats every `period` cells
float VNoise(float x, float y, int period, int seed) {
    int xi = (int)std::floor(x), yi = (int)std::floor(y);
    float fx = Smooth(x - xi), fy = Smooth(y - yi);
    int x0 = Wrap(xi, period), x1 = Wrap(xi + 1, period), y0 = Wrap(yi, period), y1 = Wrap(yi + 1, period);
    float a = Hash(x0, y0, seed), b = Hash(x1, y0, seed), c = Hash(x0, y1, seed), d = Hash(x1, y1, seed);
    return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}
// u, v in 0..1, tileable: `freq` cells across, `oct` octaves
float Fbm(float u, float v, int freq, int oct, int seed) {
    float s = 0.0f, amp = 0.5f, norm = 0.0f;
    for (int i = 0; i < oct; ++i) {
        s += VNoise(u * freq, v * freq, freq, seed + i * 31) * amp;
        norm += amp;
        amp *= 0.5f;
        freq *= 2;
    }
    return s / norm;
}
// tileable Voronoi: distance to the nearest and second nearest point, id of the nearest
void Voronoi(float u, float v, int cells, int seed, float jitter, float& f1, float& f2, int& id) {
    float x = u * cells, y = v * cells;
    int xi = (int)std::floor(x), yi = (int)std::floor(y);
    f1 = f2 = 9.0f;
    id = 0;
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx) {
            int cx = xi + dx, cy = yi + dy;
            int wx = Wrap(cx, cells), wy = Wrap(cy, cells);
            float px = cx + 0.5f + (Hash(wx, wy, seed) - 0.5f) * jitter, py = cy + 0.5f + (Hash(wx, wy, seed + 7) - 0.5f) * jitter;
            float d = std::sqrt((px - x) * (px - x) + (py - y) * (py - y));
            if (d < f1) { f2 = f1; f1 = d; id = wy * cells + wx; }
            else if (d < f2) f2 = d;
        }
}

// ------------------------------------------------------------------ patterns ---
struct Pattern {
    const char* name;
    int cells, rows;
    float gap, bevel;
    glm::vec3 a, b, gapColor;
    float roughness, metallic;
    const char* cellsLabel;
    const char* rowsLabel;   // nullptr = not used
};
const Pattern kPatterns[] = {
    {"Bricks", 4, 8, 0.12f, 0.25f, {0.62f, 0.27f, 0.18f}, {0.45f, 0.2f, 0.14f}, {0.72f, 0.7f, 0.66f}, 0.85f, 0.0f, "Bricks across", "Rows"},
    {"Stone tiles", 4, 4, 0.06f, 0.2f, {0.62f, 0.6f, 0.56f}, {0.48f, 0.46f, 0.43f}, {0.3f, 0.29f, 0.27f}, 0.8f, 0.0f, "Tiles across", "Tiles down"},
    {"Wood planks", 5, 3, 0.04f, 0.15f, {0.58f, 0.38f, 0.22f}, {0.38f, 0.23f, 0.12f}, {0.15f, 0.1f, 0.06f}, 0.6f, 0.0f, "Planks", "Boards long"},
    {"Cobblestone", 6, 0, 0.1f, 0.35f, {0.55f, 0.53f, 0.5f}, {0.4f, 0.38f, 0.36f}, {0.25f, 0.22f, 0.18f}, 0.85f, 0.0f, "Stones across", nullptr},
    {"Hexagon tiles", 6, 0, 0.06f, 0.2f, {0.25f, 0.5f, 0.6f}, {0.85f, 0.85f, 0.8f}, {0.2f, 0.2f, 0.2f}, 0.4f, 0.0f, "Hexagons across", nullptr},
    {"Metal plates", 2, 2, 0.02f, 0.06f, {0.6f, 0.62f, 0.65f}, {0.45f, 0.47f, 0.5f}, {0.12f, 0.12f, 0.13f}, 0.35f, 0.9f, "Plates across", "Plates down"},
    {"Rock", 4, 0, 0.0f, 0.0f, {0.5f, 0.47f, 0.43f}, {0.32f, 0.3f, 0.28f}, {0.2f, 0.18f, 0.16f}, 0.9f, 0.0f, "Size", nullptr},
    {"Fabric", 8, 0, 0.0f, 0.0f, {0.7f, 0.2f, 0.2f}, {0.55f, 0.15f, 0.15f}, {0.3f, 0.1f, 0.1f}, 0.95f, 0.0f, "Threads", nullptr},
    {"Roof tiles", 6, 8, 0.03f, 0.2f, {0.65f, 0.3f, 0.2f}, {0.5f, 0.22f, 0.15f}, {0.25f, 0.1f, 0.08f}, 0.7f, 0.0f, "Tiles across", "Rows"},
    {"Marble", 3, 0, 0.0f, 0.0f, {0.92f, 0.91f, 0.88f}, {0.45f, 0.45f, 0.48f}, {0.2f, 0.2f, 0.2f}, 0.15f, 0.0f, "Veins", nullptr},
    {"Checker floor", 4, 4, 0.02f, 0.1f, {0.9f, 0.9f, 0.88f}, {0.15f, 0.15f, 0.17f}, {0.5f, 0.5f, 0.5f}, 0.3f, 0.0f, "Squares across", "Squares down"},
    {"Sand ripples", 6, 0, 0.0f, 0.0f, {0.86f, 0.75f, 0.55f}, {0.7f, 0.6f, 0.42f}, {0.5f, 0.4f, 0.3f}, 0.95f, 0.0f, "Ripples", nullptr},
    {"Clouds / noise", 4, 0, 0.0f, 0.0f, {0.35f, 0.5f, 0.25f}, {0.2f, 0.3f, 0.12f}, {0.1f, 0.1f, 0.1f}, 0.9f, 0.0f, "Size", nullptr},
    {"From an image", 1, 0, 0.0f, 0.0f, {1, 1, 1}, {1, 1, 1}, {0, 0, 0}, 0.7f, 0.0f, nullptr, nullptr},
};
const int kPatternCount = (int)(sizeof(kPatterns) / sizeof(kPatterns[0]));
// the texts above, listed again so tools/make_lang.py finds them for the Spanish table
[[maybe_unused]] const char* kPatternTexts[] = {"Bricks", "Stone tiles", "Wood planks", "Cobblestone", "Hexagon tiles", "Metal plates", "Rock",
                                                "Fabric", "Roof tiles", "Marble", "Checker floor", "Sand ripples", "Clouds / noise",
                                                "From an image", "Bricks across", "Rows", "Tiles across", "Tiles down", "Planks", "Boards long",
                                                "Stones across", "Hexagons across", "Plates across", "Plates down", "Size", "Threads", "Veins",
                                                "Squares across", "Squares down", "Ripples"};

struct TexState {
    int pattern = 0, sizeIdx = 1, seed = 7;
    int cells = 4, rows = 8;
    float gap = 0.12f, bevel = 0.25f, vary = 0.5f, detail = 0.4f, wear = 0.2f, relief = 3.0f;
    glm::vec3 a{0.62f, 0.27f, 0.18f}, b{0.45f, 0.2f, 0.14f}, gapColor{0.72f, 0.7f, 0.66f};
    float roughness = 0.85f, metallic = 0.0f;
    bool invertImage = false;
    std::string image = "textures/brick.png";
    // view
    int view = 0;                 // 0 lit, 1 colour, 2 normal map, 3 height
    float lightAngle = 135.0f, lightHeight = 40.0f;
    bool tiled = false, bake2D = false;
    // brush
    int brush = 0;                // 0 look, 1 paint, 2 raise, 3 lower, 4 erase
    float brushSize = 18.0f, brushHard = 0.5f, brushStrength = 0.5f;
    glm::vec3 brushColor{0.2f, 0.45f, 0.15f};
    char name[64] = "my_bricks";
    // buffers
    int n = 0;
    std::vector<glm::vec3> baseColor, color;
    std::vector<float> baseHeight, height;
    std::vector<glm::vec4> paint;          // painted colour on top (a = how much)
    std::vector<float> heightEdit;
    std::vector<uint8_t> preview, normalPx;
    Texture* tex = nullptr;        // never freed at exit: the GL context is gone by then
    bool dirty = true, composite = true;
    std::string status;
    std::vector<std::string> images;
} g;

void ApplyPatternDefaults(int p) {
    const Pattern& d = kPatterns[p];
    g.cells = d.cells;
    g.rows = d.rows > 0 ? d.rows : d.cells;
    g.gap = d.gap;
    g.bevel = d.bevel;
    g.a = d.a;
    g.b = d.b;
    g.gapColor = d.gapColor;
    g.roughness = d.roughness;
    g.metallic = d.metallic;
    std::string n = "my_";   // "my_stone_tiles"
    for (const char* c = d.name; *c; ++c) n += std::isalnum((unsigned char)*c) ? (char)std::tolower((unsigned char)*c) : '_';
    std::snprintf(g.name, sizeof(g.name), "%s", n.c_str());
}

// one pixel of the pattern: colour and height (0 = deep, 1 = high)
void Sample(float u, float v, glm::vec3& col, float& h, const std::vector<uint8_t>& img, int iw, int ih) {
    const Pattern& P = kPatterns[g.pattern];
    int N = g.n;
    auto tint = [&](int id) {
        float r = Hash(id, 3, g.seed), r2 = Hash(id, 9, g.seed);
        return glm::mix(g.a, g.b, r * g.vary + (1.0f - g.vary) * 0.25f) * (1.0f + (r2 - 0.5f) * 0.3f * g.vary);
    };
    // pieces on a grid (bricks, tiles, planks, plates...): edge distance in pixels -> mortar / bevel
    auto piece = [&](float du, float dv, float pw, float ph, int id) {
        float dx = std::min(du, 1.0f - du) * pw, dy = std::min(dv, 1.0f - dv) * ph;
        float d = std::min(dx, dy);
        float unit = std::min(pw, ph);
        float g2 = g.gap * unit * 0.5f;
        if (d < g2) { col = g.gapColor * (0.85f + 0.3f * Fbm(u, v, 16, 3, g.seed + 5)); h = 0.05f * Fbm(u, v, 32, 2, g.seed); return false; }
        float e = (d - g2) / std::max(1.0f, g.bevel * unit);
        h = 0.25f + 0.75f * Smooth(Sat(e));
        col = tint(id);
        return true;
    };
    switch (g.pattern) {
    case 0: {   // bricks
        int rows = std::max(1, g.rows), cols = std::max(1, g.cells);
        float y = v * rows;
        int row = (int)std::floor(y);
        float x = u * cols + (row % 2) * 0.5f;
        int c = Wrap((int)std::floor(x), cols);
        piece(Frac(x), Frac(y), (float)N / cols, (float)N / rows, row * 97 + c);
        break;
    }
    case 1: case 10: {   // tiles / checker
        int rows = std::max(1, g.rows), cols = std::max(1, g.cells);
        float x = u * cols, y = v * rows;
        int c = (int)std::floor(x), r = (int)std::floor(y);
        bool inside = piece(Frac(x), Frac(y), (float)N / cols, (float)N / rows, r * 97 + c);
        if (inside && g.pattern == 10) col = ((c + r) % 2 ? g.b : g.a) * (0.95f + 0.1f * Hash(r * 97 + c, 1, g.seed) * g.vary);
        break;
    }
    case 2: {   // wood planks: grain along the plank
        int cols = std::max(1, g.cells), boards = std::max(1, g.rows);
        float x = u * cols;
        int c = (int)std::floor(x);
        float off = Hash(c, 5, g.seed);
        float y = v * boards + off;
        int r = (int)std::floor(y);
        bool inside = piece(Frac(x), Frac(y), (float)N / cols, (float)N / boards, c * 31 + Wrap(r, boards));
        if (inside) {
            float warp = Fbm(u, v, 4, 3, g.seed + c) * 6.0f;
            float grain = 0.5f + 0.5f * std::sin((Frac(x) * 9.0f + warp + Hash(c, 2, g.seed) * 7.0f) * 6.2831f * 0.5f + Fbm(u, v, 8, 2, g.seed) * 3.0f);
            float fine = Fbm(u * 1.0f, v, 64, 2, g.seed + 3);
            col = glm::mix(g.b, g.a, 0.35f + 0.65f * grain * grain) * (0.85f + 0.3f * fine) * (0.9f + 0.2f * Hash(c * 31 + r, 4, g.seed) * g.vary);
            h -= (1.0f - grain) * 0.06f;
        }
        break;
    }
    case 3: {   // cobblestone (Voronoi)
        float f1, f2;
        int id;
        Voronoi(u, v, std::max(2, g.cells), g.seed, 0.85f, f1, f2, id);
        float edge = f2 - f1;
        if (edge < g.gap) { col = g.gapColor * (0.8f + 0.4f * Fbm(u, v, 16, 3, g.seed)); h = 0.05f; }
        else {
            float e = Sat((edge - g.gap) / std::max(0.02f, g.bevel));
            h = 0.25f + 0.75f * std::sqrt(Smooth(e)) * (1.0f - 0.25f * f1);
            col = tint(id);
        }
        break;
    }
    case 4: {   // hexagons (pointy top), as many across as asked, rows fitted to stay tileable
        int cols = std::max(1, g.cells), rows = std::max(1, (int)std::round(cols / 1.7320508f));
        float x = u * cols, y = v * rows * 1.7320508f;
        float best = 9.0f, bx = 0, by = 0;
        int bi = 0, bj = 0;
        for (int k = 0; k < 2; ++k) {   // two interleaved rectangular lattices
            float ox = k ? 0.5f : 0.0f, oy = k ? 0.8660254f : 0.0f;
            int i0 = (int)std::floor(x - ox), j0 = (int)std::floor((y - oy) / 1.7320508f);
            for (int dj = 0; dj <= 1; ++dj)
                for (int di = 0; di <= 1; ++di) {
                    float cx = i0 + di + ox, cy = (j0 + dj) * 1.7320508f + oy;
                    float d = (cx - x) * (cx - x) + (cy - y) * (cy - y);
                    if (d < best) { best = d; bx = x - cx; by = y - cy; bi = Wrap(i0 + di, cols) * 2 + k; bj = Wrap(j0 + dj, rows); }
                }
        }
        float ax = std::abs(bx), ay = std::abs(by);
        float d = 0.5f - std::max(ax, ax * 0.5f + ay * 0.8660254f);   // distance to the edge (cell units)
        float px = (float)N / cols;
        float dpx = d * px, g2 = g.gap * px * 0.5f;
        if (dpx < g2) { col = g.gapColor; h = 0.05f; }
        else {
            h = 0.25f + 0.75f * Smooth(Sat((dpx - g2) / std::max(1.0f, g.bevel * px)));
            col = tint(bj * 131 + bi);
        }
        break;
    }
    case 5: {   // metal plates with rivets, brushed
        int rows = std::max(1, g.rows), cols = std::max(1, g.cells);
        float x = u * cols, y = v * rows;
        int c = (int)std::floor(x), r = (int)std::floor(y);
        float fx = Frac(x), fy = Frac(y);
        if (piece(fx, fy, (float)N / cols, (float)N / rows, r * 97 + c)) {
            float brushed = Fbm(u, v * 0.02f + Hash(c, r, g.seed), 2, 1, g.seed) * 0.3f + VNoise(u * 2, v * 256, 256, g.seed) * 0.25f;
            col *= 0.85f + brushed;
            h = 0.6f + 0.05f * brushed;
            float in = 0.08f;
            for (float rx : {in, 1.0f - in})
                for (float ry : {in, 1.0f - in}) {
                    float dx = (fx - rx) * N / cols, dy = (fy - ry) * N / rows;
                    float rr = std::sqrt(dx * dx + dy * dy) / std::max(2.0f, 0.03f * N / cols);
                    if (rr < 1.0f) { h = 0.6f + 0.35f * std::sqrt(1.0f - rr * rr); col = g.b * 0.9f; }
                }
        }
        break;
    }
    case 6: {   // rock
        int f = std::max(1, g.cells);
        float n1 = Fbm(u, v, f, 6, g.seed);
        float ridge = 1.0f - std::abs(Fbm(u, v, f * 2, 5, g.seed + 9) * 2.0f - 1.0f);
        h = Sat(n1 * 0.7f + ridge * ridge * 0.45f - 0.1f);
        float crack = Sat(1.0f - std::abs(Fbm(u, v, f, 4, g.seed + 21) - 0.5f) * 40.0f);
        h -= crack * 0.35f;
        col = glm::mix(g.b, g.a, Sat(h * 1.2f)) * (0.85f + 0.3f * Fbm(u, v, f * 8, 2, g.seed + 4));
        col = glm::mix(col, g.gapColor, crack * 0.8f);
        break;
    }
    case 7: {   // fabric weave
        int t = std::max(2, g.cells) * 4;
        float x = u * t, y = v * t;
        int xi = (int)std::floor(x), yi = (int)std::floor(y);
        float warp = std::sin(Frac(x) * 3.14159f), weft = std::sin(Frac(y) * 3.14159f);
        bool over = (xi + yi) % 2 == 0;
        h = over ? 0.35f + 0.6f * warp * (0.6f + 0.4f * weft) : 0.35f + 0.6f * weft * (0.6f + 0.4f * warp);
        col = (over ? g.a : glm::mix(g.a, g.b, 0.5f + 0.5f * g.vary)) * (0.75f + 0.35f * h);
        col *= 0.9f + 0.2f * Fbm(u, v, 32, 2, g.seed);
        break;
    }
    case 8: {   // roof tiles (rounded, overlapping)
        int rows = std::max(1, g.rows), cols = std::max(1, g.cells);
        float y = v * rows;
        int r = (int)std::floor(y);
        float x = u * cols + (r % 2) * 0.5f;
        int c = Wrap((int)std::floor(x), cols);
        float fx = Frac(x), fy = Frac(y);
        float arch = std::sqrt(Sat(1.0f - (fx * 2 - 1) * (fx * 2 - 1)));
        float edge = std::min(fx, 1.0f - fx) * N / cols;
        h = 0.15f + 0.85f * arch * (0.35f + 0.65f * fy);
        col = tint(r * 97 + c) * (0.6f + 0.4f * arch) * (0.75f + 0.25f * fy);
        if (edge < g.gap * N / cols || fy > 0.97f) { col = g.gapColor; h = 0.05f; }
        break;
    }
    case 9: {   // marble veins
        float tur = Fbm(u, v, 4, 5, g.seed) * 5.0f;
        float s = std::sin((u + v * 0.6f) * 6.2831f * std::max(1, g.cells) * 0.5f + tur);
        float vein = std::pow(1.0f - std::abs(s), 10.0f);
        float soft = Fbm(u, v, 8, 4, g.seed + 3);
        col = glm::mix(g.a * (0.92f + 0.08f * soft), g.b, vein * 0.85f);
        h = 0.8f - vein * 0.08f;
        break;
    }
    case 11: {   // sand ripples
        float n1 = Fbm(u, v, 3, 4, g.seed);
        float s = 0.5f + 0.5f * std::sin((v * std::max(1, g.cells) * 2.0f + n1 * 3.0f) * 6.2831f);
        h = s * 0.6f + Fbm(u, v, 32, 3, g.seed + 1) * 0.4f;
        col = glm::mix(g.b, g.a, h) * (0.92f + 0.16f * Fbm(u, v, 64, 2, g.seed + 2));
        break;
    }
    case 12: {   // clouds / noise
        h = Fbm(u, v, std::max(1, g.cells), 6, g.seed);
        col = glm::mix(g.b, g.a, Smooth(Sat((h - 0.3f) * 2.5f)));
        break;
    }
    case 13: default: {   // from an image: its colours, relief from brightness
        if (img.empty()) { col = glm::vec3(0.5f); h = 0.5f; break; }
        int x = std::clamp((int)(u * iw), 0, iw - 1), y = std::clamp((int)(v * ih), 0, ih - 1);
        const uint8_t* p = &img[((size_t)y * iw + x) * 4];
        col = glm::vec3(p[0], p[1], p[2]) / 255.0f;
        float lum = col.r * 0.3f + col.g * 0.59f + col.b * 0.11f;
        h = g.invertImage ? 1.0f - lum : lum;
        break;
    }
    }
    (void)P;
    // surface detail and wear
    if (g.detail > 0.0f && g.pattern != 13) {
        float d = Fbm(u, v, 32, 3, g.seed + 40) - 0.5f;
        h += d * 0.2f * g.detail;
        col *= 1.0f + d * 0.35f * g.detail;
    }
    if (g.wear > 0.0f && g.pattern != 13) {
        float dirt = Smooth(Sat((Fbm(u, v, 4, 4, g.seed + 50) - (1.0f - g.wear * 0.7f)) * 4.0f));
        col *= 1.0f - dirt * 0.45f;
        float chip = Smooth(Sat((Fbm(u, v, 16, 3, g.seed + 60) - (1.0f - g.wear * 0.35f)) * 6.0f));
        h -= chip * 0.3f;
    }
    h = Sat(h);
    col = glm::clamp(col, glm::vec3(0.0f), glm::vec3(1.0f));
}

int SizeOf(int idx) { return idx == 0 ? 256 : idx == 1 ? 512 : 1024; }

void Generate() {
    int N = SizeOf(g.sizeIdx);
    if (N != g.n) {
        g.n = N;
        g.paint.assign((size_t)N * N, glm::vec4(0.0f));
        g.heightEdit.assign((size_t)N * N, 0.0f);
        delete g.tex;
        g.tex = nullptr;
    }
    g.baseColor.resize((size_t)N * N);
    g.baseHeight.resize((size_t)N * N);
    std::vector<uint8_t> img;
    int iw = 0, ih = 0;
    if (g.pattern == 13) {
        int c = 0;
        if (uint8_t* data = stbi_load(AssetPath(g.image).c_str(), &iw, &ih, &c, 4)) {
            img.assign(data, data + (size_t)iw * ih * 4);
            stbi_image_free(data);
        }
    }
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            glm::vec3 c;
            float h;
            Sample((x + 0.5f) / N, (y + 0.5f) / N, c, h, img, iw, ih);
            g.baseColor[(size_t)y * N + x] = c;
            g.baseHeight[(size_t)y * N + x] = h;
        }
    if (g.pattern == 13) {   // brightness is noisy: soften it a little for the relief
        std::vector<float> s = g.baseHeight;
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x) {
                float t = 0.0f;
                for (int k = -1; k <= 1; ++k) t += s[(size_t)Wrap(y + k, N) * N + x] + s[(size_t)y * N + Wrap(x + k, N)];
                g.baseHeight[(size_t)y * N + x] = t / 6.0f;
            }
    }
    g.composite = true;
}

glm::vec3 NormalAt(int x, int y) {
    int N = g.n;
    auto H = [&](int xx, int yy) { return g.height[(size_t)Wrap(yy, N) * N + Wrap(xx, N)]; };
    float s = g.relief * N / 256.0f;
    float dx = (H(x + 1, y) - H(x - 1, y)) * 0.5f * s, dy = (H(x, y - 1) - H(x, y + 1)) * 0.5f * s;   // image rows go down, "up" is -row
    return glm::normalize(glm::vec3(-dx, -dy, 1.0f));
}

glm::vec3 LightDir() {
    float az = glm::radians(g.lightAngle), el = glm::radians(g.lightHeight);
    return glm::normalize(glm::vec3(std::cos(az) * std::cos(el), std::sin(az) * std::cos(el), std::sin(el)));
}

// colour lit by the light (preview, and "baked" for 2D sprites)
glm::vec3 Lit(const glm::vec3& c, const glm::vec3& n, const glm::vec3& L) {
    float diff = std::max(0.0f, glm::dot(n, L));
    glm::vec3 hv = glm::normalize(L + glm::vec3(0, 0, 1));
    float spec = std::pow(std::max(0.0f, glm::dot(n, hv)), 8.0f + (1.0f - g.roughness) * 60.0f) * (1.0f - g.roughness) * 0.6f;
    glm::vec3 base = c * (0.32f + 0.8f * diff);
    glm::vec3 specCol = glm::mix(glm::vec3(1.0f), c, g.metallic);
    return glm::clamp(base + specCol * spec, glm::vec3(0.0f), glm::vec3(1.0f));
}

void Composite() {
    int N = g.n;
    size_t count = (size_t)N * N;
    g.color.resize(count);
    g.height.resize(count);
    for (size_t i = 0; i < count; ++i) {
        g.color[i] = glm::mix(g.baseColor[i], glm::vec3(g.paint[i]), g.paint[i].a);
        g.height[i] = Sat(g.baseHeight[i] + g.heightEdit[i]);
    }
    g.preview.resize(count * 4);
    g.normalPx.resize(count * 4);
    glm::vec3 L = LightDir();
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            size_t i = (size_t)y * N + x;
            glm::vec3 n = NormalAt(x, y);
            g.normalPx[i * 4 + 0] = (uint8_t)std::lround((n.x * 0.5f + 0.5f) * 255.0f);
            g.normalPx[i * 4 + 1] = (uint8_t)std::lround((n.y * 0.5f + 0.5f) * 255.0f);
            g.normalPx[i * 4 + 2] = (uint8_t)std::lround((n.z * 0.5f + 0.5f) * 255.0f);
            g.normalPx[i * 4 + 3] = 255;
            glm::vec3 c;
            if (g.view == 1) c = g.color[i];
            else if (g.view == 2) c = n * 0.5f + 0.5f;
            else if (g.view == 3) c = glm::vec3(g.height[i]);
            else c = Lit(g.color[i], n, L);
            g.preview[i * 4 + 0] = (uint8_t)(Sat(c.r) * 255.0f);
            g.preview[i * 4 + 1] = (uint8_t)(Sat(c.g) * 255.0f);
            g.preview[i * 4 + 2] = (uint8_t)(Sat(c.b) * 255.0f);
            g.preview[i * 4 + 3] = 255;
        }
    if (!g.tex || g.tex->Width() != N) { delete g.tex; g.tex = new Texture(N, N, g.preview.data()); }
    else g.tex->Update(g.preview.data());
    g.composite = false;
}

// brush stroke at texel (cx, cy) - wraps around the edges, so painting stays tileable
void Stroke(float cx, float cy, float dt) {
    int N = g.n;
    float r = g.brushSize * N / 512.0f;
    int ri = (int)std::ceil(r);
    for (int dy = -ri; dy <= ri; ++dy)
        for (int dx = -ri; dx <= ri; ++dx) {
            float d = std::sqrt((float)(dx * dx + dy * dy)) / std::max(r, 1.0f);
            if (d > 1.0f) continue;
            float w = d < g.brushHard ? 1.0f : Smooth(Sat((1.0f - d) / std::max(0.01f, 1.0f - g.brushHard)));
            w *= std::min(1.0f, g.brushStrength * dt * 12.0f);
            size_t i = (size_t)Wrap((int)cy + dy, N) * N + Wrap((int)cx + dx, N);
            switch (g.brush) {
            case 1: {
                glm::vec4& p = g.paint[i];
                glm::vec3 c = glm::mix(glm::vec3(p), g.brushColor, p.a > 0.0f ? w : 1.0f);
                p = glm::vec4(c, std::min(1.0f, p.a + w));
                break;
            }
            case 2: g.heightEdit[i] = std::min(1.0f, g.heightEdit[i] + w * 0.15f); break;
            case 3: g.heightEdit[i] = std::max(-1.0f, g.heightEdit[i] - w * 0.15f); break;
            case 4: g.paint[i].a = std::max(0.0f, g.paint[i].a - w); g.heightEdit[i] *= 1.0f - w; break;
            default: break;
            }
        }
    g.composite = true;
}

bool SavePng(const std::string& path, int w, int h, const uint8_t* rgba) {
    std::error_code ec;
    fs::create_directories(fs::path(path).parent_path(), ec);
    return stbi_write_png(path.c_str(), w, h, 4, rgba, w * 4) != 0;
}

}   // namespace

// Every pattern, lit, side by side (documentation pictures and a quick check): ember_editor --texture-gallery out.png
bool MakeTextureGallery(const std::string& path) {
    const int cell = 256, cols = 7, rows = (kPatternCount + cols - 1) / cols;
    std::vector<uint8_t> out((size_t)cols * cell * rows * cell * 4, 30);
    g.sizeIdx = 0;
    for (int p = 0; p < kPatternCount; ++p) {
        g.pattern = p;
        ApplyPatternDefaults(p);
        Generate();
        int N = g.n;
        g.color.resize((size_t)N * N);
        g.height.resize((size_t)N * N);
        for (size_t i = 0; i < (size_t)N * N; ++i) { g.color[i] = g.baseColor[i]; g.height[i] = g.baseHeight[i]; }
        glm::vec3 L = LightDir();
        int ox = (p % cols) * cell, oy = (p / cols) * cell;
        for (int y = 0; y < cell; ++y)
            for (int x = 0; x < cell; ++x) {
                size_t i = (size_t)y * N + x;
                glm::vec3 c = Lit(g.color[i], NormalAt(x, y), L);
                uint8_t* o = &out[(((size_t)(oy + y) * cols * cell) + ox + x) * 4];
                for (int k = 0; k < 3; ++k) o[k] = (uint8_t)(Sat(c[k]) * 255.0f);
                o[3] = 255;
            }
    }
    g.pattern = 0;
    ApplyPatternDefaults(0);
    g.sizeIdx = 1;
    g.n = 0;
    return SavePng(path, cols * cell, rows * cell, out.data());
}

// One pattern with its defaults, saved as textures/made/<name>.png + _normal.png (ready-made textures for the templates).
bool MakeTexture(int pattern, const std::string& name, const glm::vec3* tint) {
    if (pattern < 0 || pattern >= kPatternCount) return false;
    g.pattern = pattern;
    ApplyPatternDefaults(pattern);
    if (tint) { g.a = tint[0]; g.b = tint[1]; g.gapColor = tint[2]; }
    g.sizeIdx = 1;
    g.n = 0;
    Generate();
    int N = g.n;
    g.color = g.baseColor;
    g.height = g.baseHeight;
    std::vector<uint8_t> col((size_t)N * N * 4), nrm((size_t)N * N * 4);
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            size_t i = (size_t)y * N + x;
            glm::vec3 n = NormalAt(x, y);
            for (int k = 0; k < 3; ++k) { col[i * 4 + k] = (uint8_t)(Sat(g.color[i][k]) * 255.0f); nrm[i * 4 + k] = (uint8_t)std::lround((n[k] * 0.5f + 0.5f) * 255.0f); }
            col[i * 4 + 3] = nrm[i * 4 + 3] = 255;
        }
    fs::path base = fs::path(AssetRoot()) / "textures" / "made" / name;
    bool ok = SavePng(base.string() + ".png", N, N, col.data()) && SavePng(base.string() + "_normal.png", N, N, nrm.data());
    g.n = 0;
    return ok;
}

void Editor::DrawTextureCreator() {
    if (!ImGui::Begin(WinName("Textures").c_str(), nullptr, ImGuiWindowFlags_NoFocusOnAppearing)) { ImGui::End(); return; }
    if (g.images.empty()) g.images = ListAssets("textures", {".png", ".jpg"});
    bool changed = false;
    if (g.n == 0) { ApplyPatternDefaults(g.pattern); changed = true; }
    ImGui::TextDisabled("%s", T("Make tileable textures with relief: pick a pattern, change it, paint on it, then save it or put it on the selected object."));
    float leftW = std::min(340.0f, ImGui::GetContentRegionAvail().x * 0.42f);
    ImGui::BeginChild("##texleft", {leftW, 0}, ImGuiChildFlags_Borders);
    // pattern gallery
    ImGui::SeparatorText(T("Pattern"));
    for (int i = 0; i < kPatternCount; ++i) {
        if (i % 2) ImGui::SameLine();
        bool sel = g.pattern == i;
        if (sel) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
        if (ImGui::Button(T(kPatterns[i].name), {(leftW - 28) * 0.5f, 0})) { g.pattern = i; ApplyPatternDefaults(i); changed = true; }
        if (sel) ImGui::PopStyleColor();
    }
    const Pattern& P = kPatterns[g.pattern];
    ImGui::SeparatorText(T("Shape"));
    ImGui::PushItemWidth(-110);
    if (g.pattern == 13) {
        if (AssetCombo(T("Image"), g.image, g.images)) changed = true;
        changed |= ImGui::Checkbox(T("Dark parts stick out"), &g.invertImage);
    }
    if (P.cellsLabel) changed |= ImGui::SliderInt(T(P.cellsLabel), &g.cells, 1, 32);
    if (P.rowsLabel) changed |= ImGui::SliderInt(T(P.rowsLabel), &g.rows, 1, 32);
    if (P.gap > 0.0f) {
        changed |= ImGui::SliderFloat(T("Gap"), &g.gap, 0.0f, 0.4f, "%.2f");
        changed |= ImGui::SliderFloat(T("Rounded edges"), &g.bevel, 0.0f, 1.0f, "%.2f");
    }
    if (g.pattern != 13) {
        changed |= ImGui::SliderFloat(T("Variation"), &g.vary, 0.0f, 1.0f, "%.2f");
        changed |= ImGui::SliderFloat(T("Surface detail"), &g.detail, 0.0f, 1.0f, "%.2f");
        changed |= ImGui::SliderFloat(T("Wear and dirt"), &g.wear, 0.0f, 1.0f, "%.2f");
        changed |= ImGui::SliderInt(T("Random seed"), &g.seed, 1, 999);
        ImGui::SeparatorText(T("Colours"));
        changed |= ImGui::ColorEdit3(T("Main colour"), &g.a.x);
        changed |= ImGui::ColorEdit3(T("Second colour"), &g.b.x);
        changed |= ImGui::ColorEdit3(T("Gap colour"), &g.gapColor.x);
    }
    ImGui::SeparatorText(T("Relief and material"));
    bool relit = ImGui::SliderFloat(T("Relief"), &g.relief, 0.0f, 12.0f, "%.1f");
    relit |= ImGui::SliderFloat(T("Roughness"), &g.roughness, 0.0f, 1.0f, "%.2f");
    relit |= ImGui::SliderFloat(T("Metallic"), &g.metallic, 0.0f, 1.0f, "%.2f");
    char sizeText[32];
    std::snprintf(sizeText, sizeof(sizeText), "%d x %d", SizeOf(g.sizeIdx), SizeOf(g.sizeIdx));
    if (ImGui::BeginCombo(T("Size"), sizeText)) {
        for (int i = 0; i < 3; ++i) {
            std::snprintf(sizeText, sizeof(sizeText), "%d x %d", SizeOf(i), SizeOf(i));
            if (ImGui::Selectable(sizeText, g.sizeIdx == i)) { g.sizeIdx = i; changed = true; }
        }
        ImGui::EndCombo();
    }
    ImGui::PopItemWidth();
    if (relit) g.composite = true;
    // save / apply
    ImGui::SeparatorText(T("Use it"));
    ImGui::SetNextItemWidth(-1);
    ImGui::InputText("##texname", g.name, sizeof(g.name));
    for (char* c = g.name; *c; ++c) if (!std::isalnum((unsigned char)*c) && *c != '_' && *c != '-') *c = '_';
    ImGui::Checkbox(T("Bake the light into the colour (2D sprites)"), &g.bake2D);
    std::string rel = std::string("textures/made/") + g.name;
    auto save = [&]() -> bool {
        if (g.n == 0) return false;
        if (g.dirty) { Generate(); g.dirty = false; }
        if (g.composite) Composite();
        fs::path root = ProjectRoot().empty() ? fs::path(AssetRoot()) : fs::path(ProjectRoot());
        int N = g.n;
        std::vector<uint8_t> col((size_t)N * N * 4), lit((size_t)N * N * 4);
        glm::vec3 L = LightDir();
        for (size_t i = 0; i < (size_t)N * N; ++i) {
            glm::vec3 c = g.color[i];
            glm::vec3 l = Lit(c, NormalAt((int)(i % N), (int)(i / N)), L);
            for (int k = 0; k < 3; ++k) { col[i * 4 + k] = (uint8_t)(Sat(c[k]) * 255.0f); lit[i * 4 + k] = (uint8_t)(Sat(l[k]) * 255.0f); }
            col[i * 4 + 3] = lit[i * 4 + 3] = 255;
        }
        bool ok = SavePng((root / (rel + ".png")).string(), N, N, col.data()) && SavePng((root / (rel + "_normal.png")).string(), N, N, g.normalPx.data());
        if (g.bake2D) ok = ok && SavePng((root / (rel + "_lit.png")).string(), N, N, lit.data());
        for (const char* suffix : {".png", "_normal.png", "_lit.png"}) Assets::ReloadTexture(rel + suffix);
        g.images.clear();
        g.status = ok ? std::string(T("Saved")) + ": " + rel + ".png" : T("Could not save the pictures");
        return ok;
    };
    if (ImGui::Button((std::string(ICON_FLOPPY_DISK "  ") + T("Save PNGs")).c_str(), {-1, 0})) save();
    Entity sel = Selected();
    bool canApply = sel && (sel.TryGet<MeshRendererComponent>() || sel.TryGet<SpriteRendererComponent>());
    ImGui::BeginDisabled(!canApply);
    if (ImGui::Button((std::string(ICON_PAINT_ROLLER "  ") + T("Save and put on the selected object")).c_str(), {-1, 0})) {
        bool sprite = !sel.TryGet<MeshRendererComponent>();
        if (sprite) g.bake2D = true;
        if (save()) {
            if (auto* mr = sel.TryGet<MeshRendererComponent>()) {
                mr->texture = rel + ".png";
                mr->normalMap = rel + "_normal.png";
                mr->roughness = g.roughness;
                mr->metallic = g.metallic;
                mr->normalStrength = 1.0f;
                mr->color = glm::vec4(1.0f);
                const std::string& m = mr->mesh;   // blocks and walls: world-space mapping, no stretching
                if (m == "Cube" || m == "Plane" || m == "Cylinder" || m == "Arch" || m == "Stairs") { mr->triplanar = true; mr->triplanarScale = 0.5f; }
            } else if (auto* sr = sel.TryGet<SpriteRendererComponent>()) {
                sr->texture = rel + "_lit.png";
                sr->pixelArt = false;
            }
            Snapshot();
            g.status = std::string(T("Put on")) + " " + sel.Get<TagComponent>().name;
        }
    }
    ImGui::EndDisabled();
    if (!canApply) ImGui::TextDisabled("%s", T("Select an object with a model or a sprite to put the texture on it."));
    if (!g.status.empty()) ImGui::TextWrapped("%s", g.status.c_str());
    ImGui::EndChild();
    ImGui::SameLine();
    // --------------------------------------------------------------- preview and brushes
    ImGui::BeginChild("##texright", {0, 0}, ImGuiChildFlags_Borders);
    const char* views[] = {"Lit", "Colour", "Normal map", "Height"};
    for (int i = 0; i < 4; ++i) {
        if (i) ImGui::SameLine();
        if (ImGui::RadioButton(T(views[i]), &g.view, i)) g.composite = true;
    }
    ImGui::SameLine();
    ImGui::Checkbox(T("Show 2 x 2"), &g.tiled);
    if (g.view == 0) {
        ImGui::SetNextItemWidth(140);
        if (ImGui::SliderFloat(T("Light direction"), &g.lightAngle, 0.0f, 360.0f, "%.0f")) g.composite = true;
        ImGui::SameLine();
        ImGui::SetNextItemWidth(110);
        if (ImGui::SliderFloat(T("Light height"), &g.lightHeight, 5.0f, 90.0f, "%.0f")) g.composite = true;
    }
    // brushes
    struct B { const char* icon; const char* name; };
    const B brushes[] = {{ICON_EYE, "Look"}, {ICON_PAINTBRUSH, "Paint"}, {ICON_ARROW_UP, "Raise"}, {ICON_ARROW_DOWN, "Dig"}, {ICON_ERASER, "Erase"}};
    for (int i = 0; i < 5; ++i) {
        if (i) ImGui::SameLine();
        bool on = g.brush == i;
        if (on) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
        if (ImGui::Button((std::string(brushes[i].icon) + "  " + T(brushes[i].name)).c_str())) g.brush = i;
        if (on) ImGui::PopStyleColor();
    }
    if (g.brush > 0) {
        if (g.brush == 1) { ImGui::SameLine(); ImGui::ColorEdit3("##bc", &g.brushColor.x, ImGuiColorEditFlags_NoInputs); }
        ImGui::SetNextItemWidth(120);
        ImGui::SliderFloat(T("Brush size"), &g.brushSize, 2.0f, 120.0f, "%.0f");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(100);
        ImGui::SliderFloat(T("Hardness"), &g.brushHard, 0.0f, 1.0f, "%.2f");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(100);
        ImGui::SliderFloat(T("Strength"), &g.brushStrength, 0.05f, 1.0f, "%.2f");
        ImGui::SameLine();
        if (ImGui::Button(T("Clear painting"))) {
            std::fill(g.paint.begin(), g.paint.end(), glm::vec4(0.0f));
            std::fill(g.heightEdit.begin(), g.heightEdit.end(), 0.0f);
            g.composite = true;
        }
    }
    if (changed) g.dirty = true;
    if (g.dirty) { Generate(); g.dirty = false; }
    if (g.composite) Composite();
    ImVec2 avail = ImGui::GetContentRegionAvail();
    float side = std::max(64.0f, std::min(avail.x, avail.y) - 4.0f);
    if (g.tex) {
        ImVec2 p0 = ImGui::GetCursorScreenPos();
        ImTextureID id = (ImTextureID)(intptr_t)g.tex->Id();
        if (g.tiled) {
            float h = side * 0.5f;
            for (int k = 0; k < 4; ++k) {
                ImVec2 a(p0.x + (k % 2) * h, p0.y + (k / 2) * h);
                ImGui::GetWindowDrawList()->AddImage(id, a, {a.x + h, a.y + h});
            }
            ImGui::Dummy({side, side});
        } else ImGui::Image(id, {side, side});
        // painting on the picture
        if (g.brush > 0 && ImGui::IsItemHovered()) {
            ImVec2 m = ImGui::GetIO().MousePos;
            float tile = g.tiled ? side * 0.5f : side;
            float tx = std::fmod((m.x - p0.x) / tile, 1.0f) * g.n, ty = std::fmod((m.y - p0.y) / tile, 1.0f) * g.n;
            float r = g.brushSize * g.n / 512.0f * tile / g.n;
            ImGui::GetWindowDrawList()->AddCircle(m, r, IM_COL32(255, 255, 255, 200), 32, 1.5f);
            if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) Stroke(tx, ty, ImGui::GetIO().DeltaTime);
        }
    }
    ImGui::EndChild();
    ImGui::End();
}

}   // namespace editor
