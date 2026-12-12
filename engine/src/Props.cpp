// Procedural props for open worlds: vehicles, gear, street furniture and simple buildings.
// Each returns parts with their own material so they look right without any texture files.
#include "ember/Props.h"
#include "ember/Procedural.h"

#include <glm/gtc/matrix_transform.hpp>
#include <cmath>

namespace ember::proc {

namespace {
glm::mat4 TRS(glm::vec3 t, glm::vec3 s, glm::vec3 rDeg = glm::vec3(0.0f)) {
    glm::mat4 m = glm::translate(glm::mat4(1.0f), t);
    if (rDeg.y != 0.0f) m = glm::rotate(m, glm::radians(rDeg.y), {0, 1, 0});
    if (rDeg.x != 0.0f) m = glm::rotate(m, glm::radians(rDeg.x), {1, 0, 0});
    if (rDeg.z != 0.0f) m = glm::rotate(m, glm::radians(rDeg.z), {0, 0, 1});
    return glm::scale(m, s);
}
Material Mat(glm::vec3 c, float rough, float metal = 0.0f, glm::vec3 emissive = glm::vec3(0.0f)) {
    Material m;
    m.color = glm::vec4(c, 1.0f);
    m.roughness = rough;
    m.metallic = metal;
    m.emissive = emissive;
    return m;
}
// Rounded-ish box: a cube with bevel faked by a slightly smaller, longer core.
void Box(MeshData& d, glm::vec3 c, glm::vec3 s, glm::vec3 r = glm::vec3(0.0f)) { d.Append(Cube(), TRS(c, s, r)); }
void Cyl(MeshData& d, glm::vec3 c, glm::vec3 s, glm::vec3 r = glm::vec3(0.0f), int seg = 20) { d.Append(Cylinder(seg), TRS(c, s, r)); }
} // namespace

std::vector<PropPart> Car(int variant) {
    static const glm::vec3 paints[6] = {{0.75f, 0.08f, 0.06f}, {0.08f, 0.25f, 0.7f}, {0.9f, 0.9f, 0.88f}, {0.12f, 0.12f, 0.13f},
                                        {0.95f, 0.65f, 0.08f}, {0.15f, 0.45f, 0.25f}};
    glm::vec3 paint = paints[((variant % 6) + 6) % 6];
    MeshData body, glass, tire, rim, light, rear, chrome, dark;
    // body (faces -Z = forward), ~4.3 m long, 1.8 m wide
    Box(body, {0, 0.62f, 0.0f}, {1.8f, 0.55f, 4.2f});
    Box(body, {0, 0.95f, 0.25f}, {1.62f, 0.12f, 2.2f});                       // shoulder
    Box(body, {0, 0.66f, -1.98f}, {1.76f, 0.36f, 0.35f}, {-8, 0, 0});         // front nose
    Box(body, {0, 1.25f, 0.35f}, {1.5f, 0.5f, 1.9f});                         // cabin
    Box(glass, {0, 1.28f, -0.66f}, {1.42f, 0.44f, 0.08f}, {-35, 0, 0});       // windscreen
    Box(glass, {0, 1.3f, 1.33f}, {1.36f, 0.4f, 0.08f}, {30, 0, 0});          // rear window
    for (int s = -1; s <= 1; s += 2) {
        Box(glass, {s * 0.755f, 1.3f, 0.35f}, {0.04f, 0.36f, 1.65f});        // side windows
        Box(dark, {s * 0.76f, 1.3f, 0.35f}, {0.05f, 0.4f, 0.06f});           // B pillar
        Box(chrome, {s * 0.93f, 1.05f, -0.45f}, {0.12f, 0.08f, 0.16f});      // mirrors
        Box(light, {s * 0.62f, 0.75f, -2.13f}, {0.42f, 0.14f, 0.06f});       // headlights
        Box(rear, {s * 0.66f, 0.8f, 2.11f}, {0.38f, 0.12f, 0.05f});          // tail lights
        for (int f = -1; f <= 1; f += 2) {
            glm::vec3 wc(s * 0.86f, 0.36f, f * 1.38f);
            Cyl(tire, wc, {0.72f, 0.26f, 0.72f}, {0, 0, 90});
            Cyl(rim, wc + glm::vec3(s * 0.12f, 0, 0), {0.42f, 0.05f, 0.42f}, {0, 0, 90}, 12);
            Box(dark, wc + glm::vec3(s * 0.02f, 0.32f, 0), {0.3f, 0.12f, 0.9f});   // wheel arch
        }
    }
    Box(chrome, {0, 0.42f, -2.1f}, {1.7f, 0.12f, 0.1f});                     // bumpers
    Box(chrome, {0, 0.45f, 2.1f}, {1.7f, 0.12f, 0.1f});
    Box(dark, {0, 0.6f, -2.14f}, {0.7f, 0.16f, 0.04f});                      // grille
    return {{body, Mat(paint, 0.25f, 0.6f)}, {glass, Mat({0.05f, 0.07f, 0.09f}, 0.05f, 0.3f)},
            {tire, Mat({0.05f, 0.05f, 0.05f}, 0.9f)}, {rim, Mat({0.75f, 0.75f, 0.78f}, 0.25f, 1.0f)},
            {light, Mat({1, 1, 0.9f}, 0.2f, 0.0f, {2.5f, 2.4f, 2.0f})}, {rear, Mat({0.8f, 0.05f, 0.03f}, 0.3f, 0.0f, {1.5f, 0.05f, 0.02f})},
            {chrome, Mat({0.8f, 0.8f, 0.82f}, 0.15f, 1.0f)}, {dark, Mat({0.06f, 0.06f, 0.07f}, 0.7f)}};
}

std::vector<PropPart> Glider() {
    MeshData cloth, frame;
    // curved canopy made of slats, 3.2 m wide, held above the head
    for (int i = -4; i <= 4; ++i) {
        float x = i * 0.36f, y = 1.0f - (i * i) * 0.018f;
        Box(cloth, {x, y, 0.0f}, {0.37f, 0.04f, 1.1f}, {0, 0, -i * 3.0f});
    }
    for (int s = -1; s <= 1; s += 2) Cyl(frame, {s * 0.5f, 0.5f, 0.0f}, {0.025f, 1.0f, 0.025f}, {0, 0, s * 20.0f}, 6);
    Cyl(frame, {0, 0.05f, 0}, {0.03f, 0.9f, 0.03f}, {0, 0, 90}, 6);
    Material c = Mat({0.85f, 0.32f, 0.18f}, 0.8f);
    c.doubleSided = true;
    c.translucency = 0.4f;
    return {{cloth, c}, {frame, Mat({0.25f, 0.18f, 0.1f}, 0.6f)}};
}

std::vector<PropPart> Sword() {
    MeshData blade, hilt, gold;
    Box(blade, {0, 0.55f, 0}, {0.06f, 0.9f, 0.012f});
    Box(blade, {0, 1.02f, 0}, {0.035f, 0.08f, 0.01f}, {0, 0, 45});
    Box(gold, {0, 0.08f, 0}, {0.26f, 0.04f, 0.05f});
    Cyl(hilt, {0, -0.05f, 0}, {0.035f, 0.2f, 0.035f}, {0, 0, 0}, 8);

    gold.Append(Sphere(8, 6), TRS({0, -0.17f, 0}, glm::vec3(0.06f)));
    return {{blade, Mat({0.85f, 0.87f, 0.9f}, 0.18f, 1.0f)}, {hilt, Mat({0.25f, 0.14f, 0.07f}, 0.7f)}, {gold, Mat({0.95f, 0.72f, 0.3f}, 0.3f, 1.0f)}};
}

std::vector<PropPart> Shield() {
    MeshData face, rim;
    face.Append(Cylinder(24), TRS({0, 0, 0}, {0.62f, 0.05f, 0.62f}, {90, 0, 0}));
    rim.Append(Cylinder(24), TRS({0, 0, 0.005f}, {0.66f, 0.04f, 0.66f}, {90, 0, 0}));
    rim.Append(Sphere(10, 8), TRS({0, 0, -0.04f}, glm::vec3(0.12f)));
    return {{face, Mat({0.55f, 0.12f, 0.08f}, 0.6f)}, {rim, Mat({0.7f, 0.68f, 0.62f}, 0.3f, 1.0f)}};
}

std::vector<PropPart> Bow() {
    MeshData wood, str;
    for (int i = -5; i <= 5; ++i) {
        float t = i / 5.0f;
        float z = (1.0f - t * t) * 0.16f;
        Box(wood, {0, t * 0.62f, -z}, {0.035f, 0.14f, 0.04f}, {-t * 30.0f, 0, 0});
    }
    Box(str, {0, 0, 0.0f}, {0.006f, 1.24f, 0.006f});
    return {{wood, Mat({0.4f, 0.24f, 0.11f}, 0.6f)}, {str, Mat({0.9f, 0.88f, 0.8f}, 0.8f)}};
}

std::vector<PropPart> Staff() {
    MeshData wood, gem;
    Cyl(wood, {0, 0.7f, 0}, {0.045f, 1.6f, 0.045f}, {0, 0, 0}, 8);
    gem.Append(Sphere(12, 10), TRS({0, 1.58f, 0}, glm::vec3(0.14f)));
    return {{wood, Mat({0.32f, 0.2f, 0.1f}, 0.7f)}, {gem, Mat({0.3f, 0.6f, 1.0f}, 0.1f, 0.0f, {0.6f, 1.6f, 3.5f})}};
}

std::vector<PropPart> Barrel(bool explosive) {
    MeshData wood, bands;
    Cyl(wood, {0, 0.45f, 0}, {0.62f, 0.9f, 0.62f}, {0, 0, 0}, 18);
    for (float y : {0.15f, 0.45f, 0.75f}) Cyl(bands, {0, y, 0}, {0.65f, 0.05f, 0.65f}, {0, 0, 0}, 18);
    if (explosive) return {{wood, Mat({0.75f, 0.12f, 0.06f}, 0.45f, 0.3f)}, {bands, Mat({0.9f, 0.8f, 0.1f}, 0.4f, 0.6f)}};
    return {{wood, Mat({0.45f, 0.29f, 0.15f}, 0.75f)}, {bands, Mat({0.3f, 0.3f, 0.32f}, 0.4f, 1.0f)}};
}

std::vector<PropPart> LampPost() {
    MeshData pole, lamp;
    Cyl(pole, {0, 2.2f, 0}, {0.12f, 4.4f, 0.12f}, {0, 0, 0}, 10);
    Cyl(pole, {0, 0.15f, 0}, {0.3f, 0.3f, 0.3f}, {0, 0, 0}, 10);
    Box(pole, {0, 4.35f, -0.4f}, {0.08f, 0.08f, 0.9f});
    Box(lamp, {0, 4.25f, -0.82f}, {0.35f, 0.12f, 0.5f});
    return {{pole, Mat({0.12f, 0.13f, 0.14f}, 0.5f, 0.8f)}, {lamp, Mat({1, 0.95f, 0.8f}, 0.3f, 0.0f, {4.0f, 3.6f, 2.6f})}};
}

std::vector<PropPart> FlagPole() {
    MeshData pole, top;
    Cyl(pole, {0, 3.5f, 0}, {0.1f, 7.0f, 0.1f}, {0, 0, 0}, 10);
    top.Append(Sphere(10, 8), TRS({0, 7.05f, 0}, glm::vec3(0.18f)));
    return {{pole, Mat({0.75f, 0.75f, 0.78f}, 0.3f, 1.0f)}, {top, Mat({0.95f, 0.75f, 0.3f}, 0.3f, 1.0f)}};
}

// Buildings: walls with window grids made of geometry (no textures needed), a door and a roof.
std::vector<PropPart> Building(int variant) {
    int floors = 1 + (variant % 4);
    float w = 8.0f + (variant % 3) * 2.0f, dpt = 7.0f + ((variant / 3) % 2) * 2.0f, fh = 3.2f;
    float h = floors * fh;
    static const glm::vec3 walls[5] = {{0.82f, 0.74f, 0.62f}, {0.68f, 0.38f, 0.3f}, {0.9f, 0.88f, 0.82f}, {0.55f, 0.6f, 0.62f}, {0.78f, 0.62f, 0.45f}};
    glm::vec3 wallCol = walls[((variant % 5) + 5) % 5];
    MeshData wall, glass, frame, roof, door;
    Box(wall, {0, h * 0.5f, 0}, {w, h, dpt});
    Box(frame, {0, 0.15f, 0}, {w + 0.2f, 0.3f, dpt + 0.2f});                 // plinth
    for (int f = 0; f < floors; ++f) {
        float y = f * fh + fh * 0.55f;
        if (f > 0) Box(frame, {0, f * fh, 0}, {w + 0.12f, 0.14f, dpt + 0.12f});   // floor cornice
        int nx = std::max(2, (int)(w / 2.4f)), nz = std::max(2, (int)(dpt / 2.4f));
        for (int i = 0; i < nx; ++i) {
            float x = (i + 0.5f) / nx * w - w * 0.5f;
            for (int s = -1; s <= 1; s += 2) {
                if (f == 0 && s == -1 && i == nx / 2) continue;               // door goes here
                Box(glass, {x, y, s * (dpt * 0.5f + 0.01f)}, {1.1f, 1.4f, 0.05f});
                Box(frame, {x, y - 0.75f, s * (dpt * 0.5f + 0.06f)}, {1.3f, 0.1f, 0.14f});
            }
        }
        for (int i = 0; i < nz; ++i) {
            float z = (i + 0.5f) / nz * dpt - dpt * 0.5f;
            for (int s = -1; s <= 1; s += 2) {
                Box(glass, {s * (w * 0.5f + 0.01f), y, z}, {0.05f, 1.4f, 1.1f});
                Box(frame, {s * (w * 0.5f + 0.06f), y - 0.75f, z}, {0.14f, 0.1f, 1.3f});
            }
        }
    }
    Box(door, {0, 1.1f, -(dpt * 0.5f + 0.02f)}, {1.3f, 2.2f, 0.06f});
    Box(frame, {0, 2.3f, -(dpt * 0.5f + 0.25f)}, {2.0f, 0.12f, 0.6f});       // canopy
    if (variant % 2 == 0) {   // pitched roof
        roof.Append(Cube(), TRS({0, h + 0.9f, -dpt * 0.25f}, {w + 0.6f, 0.15f, dpt * 0.62f}, {-28, 0, 0}));
        roof.Append(Cube(), TRS({0, h + 0.9f, dpt * 0.25f}, {w + 0.6f, 0.15f, dpt * 0.62f}, {28, 0, 0}));
        Box(wall, {0, h + 0.45f, 0}, {w, 0.9f, dpt * 0.7f});
    } else {                  // flat roof with parapet + AC unit
        Box(roof, {0, h + 0.05f, 0}, {w + 0.1f, 0.1f, dpt + 0.1f});
        Box(frame, {0, h + 0.35f, dpt * 0.5f}, {w, 0.5f, 0.2f});
        Box(frame, {0, h + 0.35f, -dpt * 0.5f}, {w, 0.5f, 0.2f});
        Box(frame, {w * 0.5f, h + 0.35f, 0}, {0.2f, 0.5f, dpt});
        Box(frame, {-w * 0.5f, h + 0.35f, 0}, {0.2f, 0.5f, dpt});
        Box(frame, {w * 0.2f, h + 0.55f, dpt * 0.1f}, {1.2f, 0.9f, 1.0f});
    }
    return {{wall, Mat(wallCol, 0.85f)}, {glass, Mat({0.12f, 0.16f, 0.2f}, 0.08f, 0.5f)}, {frame, Mat(wallCol * 0.6f, 0.7f)},
            {roof, Mat({0.42f, 0.18f, 0.12f}, 0.8f)}, {door, Mat({0.3f, 0.18f, 0.1f}, 0.6f)}};
}

std::vector<PropPart> Fence() {
    MeshData wood;
    for (int i = 0; i < 3; ++i) Box(wood, {-1.0f + i * 1.0f, 0.5f, 0}, {0.1f, 1.0f, 0.1f});
    Box(wood, {0, 0.75f, 0}, {2.1f, 0.08f, 0.05f});
    Box(wood, {0, 0.35f, 0}, {2.1f, 0.08f, 0.05f});
    return {{wood, Mat({0.45f, 0.32f, 0.2f}, 0.85f)}};
}

std::vector<PropPart> Crate() {
    MeshData wood, edge;
    Box(wood, {0, 0.5f, 0}, {0.96f, 0.96f, 0.96f});
    for (int a = 0; a < 3; ++a)
        for (int s = -1; s <= 1; s += 2)
            for (int t = -1; t <= 1; t += 2) {
                glm::vec3 c(0.0f, 0.5f, 0.0f), size(1.0f, 1.0f, 1.0f);
                int b = (a + 1) % 3, e = (a + 2) % 3;
                c[b] += s * 0.47f; c[e] += t * 0.47f;
                size[b] = 0.08f; size[e] = 0.08f;
                Box(edge, c, size);
            }
    return {{wood, Mat({0.62f, 0.45f, 0.26f}, 0.85f)}, {edge, Mat({0.42f, 0.29f, 0.15f}, 0.85f)}};
}

std::vector<PropPart> Tent() {
    MeshData cloth, pole;
    cloth.Append(Cube(), TRS({0, 1.0f, -0.9f}, {2.4f, 0.06f, 2.2f}, {-45, 0, 0}));
    cloth.Append(Cube(), TRS({0, 1.0f, 0.9f}, {2.4f, 0.06f, 2.2f}, {45, 0, 0}));
    for (int s = -1; s <= 1; s += 2) Cyl(pole, {s * 1.2f, 1.0f, 0}, {0.06f, 2.0f, 0.06f}, {0, 0, 0}, 6);
    Material c = Mat({0.72f, 0.6f, 0.38f}, 0.9f);
    c.doubleSided = true;
    return {{cloth, c}, {pole, Mat({0.35f, 0.24f, 0.12f}, 0.8f)}};
}

std::vector<PropPart> Campfire() {
    MeshData logs, stones;
    for (int i = 0; i < 5; ++i) Cyl(logs, {0, 0.12f, 0}, {0.12f, 0.9f, 0.12f}, {0, i * 72.0f, 70}, 8);
    for (int i = 0; i < 9; ++i) {
        float a = i / 9.0f * 6.2831f;
        stones.Append(Sphere(8, 6), TRS({std::cos(a) * 0.55f, 0.06f, std::sin(a) * 0.55f}, {0.22f, 0.16f, 0.22f}));
    }
    return {{logs, Mat({0.22f, 0.13f, 0.07f}, 0.9f)}, {stones, Mat({0.45f, 0.44f, 0.42f}, 0.9f)}};
}


// A standing stone ring with glowing runes and a shimmering surface, ~3.2 m tall, faces -Z / +Z.
std::vector<PropPart> PortalRing() {
    MeshData stone, runes, surface, base;
    const int N = 22;
    const float R = 1.35f, cy = 1.6f;
    for (int i = 0; i < N; ++i) {
        float a = i / (float)N * 6.2831f;
        glm::vec3 c(std::sin(a) * R, cy + std::cos(a) * R, 0.0f);
        Box(stone, c, {0.42f, 0.36f, 0.42f}, {0, 0, -glm::degrees(a)});
        if (i % 2 == 0) Box(runes, c + glm::vec3(0, 0, -0.215f), {0.14f, 0.16f, 0.02f}, {0, 0, -glm::degrees(a)});
        if (i % 2 == 0) Box(runes, c + glm::vec3(0, 0, 0.215f), {0.14f, 0.16f, 0.02f}, {0, 0, -glm::degrees(a)});
    }
    surface.Append(Sphere(32, 16), TRS({0, cy, 0}, {R - 0.12f, R - 0.12f, 0.03f}));
    Box(base, {0, 0.12f, 0}, {2.6f, 0.24f, 1.2f});
    Box(base, {0, 0.3f, 0}, {1.6f, 0.14f, 0.9f});
    Material sm = Mat({0.42f, 0.4f, 0.45f}, 0.85f);
    Material rm = Mat({0.3f, 0.5f, 1.0f}, 0.4f, 0.0f, glm::vec3(1.2f, 2.0f, 4.5f));
    Material pm = Mat({0.25f, 0.35f, 0.9f}, 0.05f, 0.0f, glm::vec3(0.9f, 1.4f, 3.6f));
    pm.doubleSided = true;
    pm.translucency = 0.8f;
    return {{stone, sm}, {base, sm}, {runes, rm}, {surface, pm}};
}

// Furniture (life sims, houses) - all face -Z, sizes in metres --------------------
std::vector<PropPart> Furniture(const std::string& kind) {
    MeshData a, b, c, d;   // main, second colour, metal / dark, glow
    glm::vec3 ca(0.6f, 0.45f, 0.3f), cb(0.9f, 0.9f, 0.88f), cc(0.15f, 0.15f, 0.17f), cd(0.6f, 0.8f, 1.0f);
    float ra = 0.6f;
    if (kind == "Bed") {
        Box(a, {0, 0.22f, 0}, {1.5f, 0.3f, 2.1f});                       // frame
        Box(a, {0, 0.55f, 1.02f}, {1.5f, 0.9f, 0.08f});                  // headboard
        Box(b, {0, 0.42f, -0.05f}, {1.4f, 0.16f, 1.95f});                // mattress
        Box(d, {0, 0.53f, -0.35f}, {1.42f, 0.06f, 1.3f});                // blanket
        Box(b, {-0.35f, 0.56f, 0.78f}, {0.55f, 0.12f, 0.32f});
        Box(b, {0.35f, 0.56f, 0.78f}, {0.55f, 0.12f, 0.32f});
        cd = {0.35f, 0.45f, 0.75f};
    } else if (kind == "Fridge") {
        Box(b, {0, 0.95f, 0}, {0.75f, 1.9f, 0.7f});
        Box(c, {0.3f, 1.35f, -0.37f}, {0.04f, 0.4f, 0.04f});
        Box(c, {0.3f, 0.6f, -0.37f}, {0.04f, 0.3f, 0.04f});
        Box(c, {0, 1.05f, -0.355f}, {0.74f, 0.015f, 0.02f});
    } else if (kind == "Stove") {
        Box(b, {0, 0.45f, 0}, {0.75f, 0.9f, 0.65f});
        Box(c, {0, 0.91f, 0}, {0.72f, 0.03f, 0.62f});
        for (int i = 0; i < 4; ++i) Cyl(c, {i % 2 ? 0.17f : -0.17f, 0.935f, i / 2 ? 0.14f : -0.14f}, {0.2f, 0.02f, 0.2f});
        Box(c, {0, 0.45f, -0.33f}, {0.6f, 0.5f, 0.02f});
    } else if (kind == "Sofa") {
        Box(a, {0, 0.25f, 0}, {2.0f, 0.4f, 0.9f});
        Box(a, {0, 0.6f, 0.38f}, {2.0f, 0.7f, 0.2f});
        Box(a, {-0.92f, 0.45f, 0}, {0.18f, 0.5f, 0.9f});
        Box(a, {0.92f, 0.45f, 0}, {0.18f, 0.5f, 0.9f});
        Box(d, {-0.42f, 0.5f, -0.05f}, {0.8f, 0.14f, 0.7f});
        Box(d, {0.42f, 0.5f, -0.05f}, {0.8f, 0.14f, 0.7f});
        ca = {0.35f, 0.4f, 0.55f}; cd = {0.45f, 0.5f, 0.65f}; ra = 0.9f;
    } else if (kind == "TV") {
        Box(a, {0, 0.25f, 0}, {1.6f, 0.5f, 0.45f});                       // cabinet
        Box(c, {0, 0.95f, 0.05f}, {1.3f, 0.75f, 0.06f});                  // screen frame
        Box(d, {0, 0.95f, 0.015f}, {1.22f, 0.67f, 0.01f});                // screen (glows)
        Box(c, {0, 0.55f, 0.05f}, {0.1f, 0.12f, 0.1f});
        cd = {0.3f, 0.55f, 0.9f};
    } else if (kind == "Table") {
        Box(a, {0, 0.74f, 0}, {1.4f, 0.06f, 0.9f});
        for (int i = 0; i < 4; ++i) Box(a, {i % 2 ? 0.62f : -0.62f, 0.36f, i / 2 ? 0.38f : -0.38f}, {0.06f, 0.72f, 0.06f});
    } else if (kind == "Chair") {
        Box(a, {0, 0.45f, 0}, {0.45f, 0.05f, 0.45f});
        Box(a, {0, 0.75f, 0.2f}, {0.45f, 0.6f, 0.05f});
        for (int i = 0; i < 4; ++i) Box(a, {i % 2 ? 0.19f : -0.19f, 0.22f, i / 2 ? 0.19f : -0.19f}, {0.04f, 0.44f, 0.04f});
    } else if (kind == "Shower") {
        Box(b, {0, 0.05f, 0}, {1.0f, 0.1f, 1.0f});                        // tray, open at the front (-Z)
        Box(d, {-0.48f, 1.05f, 0}, {0.02f, 1.9f, 1.0f});                  // glass side
        Cyl(c, {0.0f, 1.15f, 0.45f}, {0.03f, 2.1f, 0.03f}, {0, 0, 0}, 8);
        Cyl(c, {0.0f, 2.2f, 0.28f}, {0.22f, 0.03f, 0.22f});
        Box(c, {0.0f, 2.21f, 0.38f}, {0.03f, 0.03f, 0.18f});
        cd = {0.7f, 0.85f, 0.95f};
    } else if (kind == "Toilet") {
        Box(b, {0, 0.2f, 0}, {0.38f, 0.4f, 0.5f});
        Cyl(b, {0, 0.42f, -0.08f}, {0.42f, 0.08f, 0.55f});
        Box(b, {0, 0.6f, 0.24f}, {0.42f, 0.45f, 0.2f});
    } else if (kind == "Desk") {
        Box(a, {0, 0.74f, 0}, {1.3f, 0.05f, 0.65f});
        Box(a, {-0.55f, 0.37f, 0}, {0.05f, 0.74f, 0.6f});
        Box(a, {0.55f, 0.37f, 0}, {0.05f, 0.74f, 0.6f});
        Box(c, {0, 1.05f, 0.15f}, {0.6f, 0.38f, 0.04f});                  // monitor
        Box(d, {0, 1.05f, 0.125f}, {0.55f, 0.33f, 0.01f});
        Box(c, {0, 0.82f, 0.18f}, {0.06f, 0.14f, 0.06f});
        Box(c, {0, 0.775f, -0.12f}, {0.45f, 0.02f, 0.15f});               // keyboard
        cd = {0.35f, 0.75f, 0.55f};
    } else if (kind == "Bookshelf") {
        Box(a, {0, 1.0f, 0}, {1.0f, 2.0f, 0.35f});
        for (int s = 0; s < 4; ++s)
            for (int k = 0; k < 7; ++k)
                Box(k % 3 == 0 ? d : b, {-0.4f + k * 0.13f, 0.3f + s * 0.45f, -0.03f}, {0.08f, 0.3f + 0.04f * (k % 2), 0.25f});
        cb = {0.7f, 0.25f, 0.2f}; cd = {0.25f, 0.4f, 0.6f};
    } else if (kind == "Plant pot") {
        Cyl(a, {0, 0.2f, 0}, {0.35f, 0.4f, 0.35f}, {0, 0, 0}, 14);
        for (int i = 0; i < 7; ++i) b.Append(Sphere(8, 6), TRS({std::cos(i * 0.9f) * 0.14f, 0.55f + (i % 3) * 0.12f, std::sin(i * 0.9f) * 0.14f}, glm::vec3(0.16f)));
        ca = {0.65f, 0.35f, 0.22f}; cb = {0.25f, 0.55f, 0.22f};
    } else if (kind == "Counter") {
        Box(a, {0, 0.45f, 0}, {2.0f, 0.9f, 0.65f});
        Box(b, {0, 0.92f, 0}, {2.05f, 0.05f, 0.7f});
        cb = {0.85f, 0.82f, 0.78f};
    }
    std::vector<PropPart> parts;
    if (!a.vertices.empty()) parts.push_back({a, Mat(ca, ra)});
    if (!b.vertices.empty()) parts.push_back({b, Mat(cb, 0.4f)});
    if (!c.vertices.empty()) parts.push_back({c, Mat(cc, 0.35f, 0.6f)});
    if (!d.vertices.empty()) {
        bool glow = kind == "TV" || kind == "Desk";
        Material m = Mat(cd, 0.3f, 0.0f, glow ? cd * 2.0f : glm::vec3(0.0f));
        if (kind == "Shower") { m.translucency = 0.8f; m.roughness = 0.05f; }
        parts.push_back({d, m});
    }
    return parts;
}

// Farming ----------------------------------------------------------------------
// A crop on a 1 m tile: kind 0 turnip, 1 potato, 2 tomato, 3 corn, 4 pumpkin; stage 0 seeds, 1 sprout, 2 growing, 3 ripe.
std::vector<PropPart> Crop(int kind, int stage) {
    MeshData mound, leaves, stem, fruit;
    mound.Append(Sphere(10, 6), TRS({0, 0.0f, 0}, {0.36f, 0.08f, 0.36f}));
    if (stage == 0) {
        for (int i = 0; i < 5; ++i) mound.Append(Sphere(6, 4), TRS({std::cos(i * 1.3f) * 0.12f, 0.07f, std::sin(i * 1.3f) * 0.12f}, glm::vec3(0.025f)));
    }
    auto leaf = [&](float yaw, float tilt, float len, float width, float y) {   // an oval leaf leaning out from the stem
        float r = glm::radians(yaw), t = glm::radians(tilt);
        glm::vec3 out(std::sin(r), 0.0f, std::cos(r));
        glm::vec3 c = out * (std::cos(t) * len * 0.5f) + glm::vec3(0.0f, y + std::sin(t) * len * 0.5f, 0.0f);
        leaves.Append(Sphere(8, 5), TRS(c, {width, 0.025f, len}, {-tilt, yaw, 0}));
    };
    float grow = stage == 1 ? 0.45f : stage == 2 ? 0.8f : 1.0f;
    if (stage >= 1) {
        int n = kind == 3 ? 4 : 6;
        for (int i = 0; i < n; ++i) leaf(i * 360.0f / n + kind * 17.0f, 40.0f + 12.0f * (i % 2), 0.34f * grow * (kind == 4 ? 1.35f : 1.0f), 0.16f * grow, 0.04f);
    }
    if (kind == 2 && stage >= 2) {   // tomato: a stake and a vine
        Cyl(stem, {0, 0.45f, 0}, {0.025f, 0.9f, 0.025f}, {0, 0, 0}, 6);
        for (int i = 0; i < 5; ++i) leaf(i * 72.0f + 20.0f, 20.0f, 0.2f, 0.1f, 0.25f + i * 0.13f);
        if (stage == 3) for (int i = 0; i < 6; ++i) fruit.Append(Sphere(10, 8), TRS({std::cos(i * 2.1f) * 0.12f, 0.3f + i * 0.09f, std::sin(i * 2.1f) * 0.12f}, glm::vec3(0.065f)));
    }
    if (kind == 3 && stage >= 2) {   // corn: a tall stalk
        float h = stage == 2 ? 0.9f : 1.7f;
        Cyl(stem, {0, h * 0.5f, 0}, {0.04f, h, 0.04f}, {0, 0, 0}, 8);
        for (int i = 0; i < 6; ++i) leaf(i * 120.0f + 15.0f * i, 25.0f, 0.42f, 0.07f, 0.2f + i * h * 0.13f);
        if (stage == 3) for (int i = 0; i < 2; ++i) fruit.Append(Sphere(10, 10), TRS({i ? 0.09f : -0.09f, h * 0.55f + i * 0.14f, 0.03f}, {0.075f, 0.2f, 0.075f}, {i ? -18.0f : 18.0f, 0, i ? -20.0f : 20.0f}));
    }
    if (stage == 3) {
        if (kind == 0) fruit.Append(Sphere(12, 10), TRS({0, 0.1f, 0}, {0.17f, 0.16f, 0.17f}));                        // turnip bulb
        if (kind == 1) for (int i = 0; i < 4; ++i) fruit.Append(Sphere(8, 6), TRS({std::cos(i * 1.6f) * 0.24f, 0.07f, std::sin(i * 1.6f) * 0.24f}, {0.11f, 0.08f, 0.08f}));
        if (kind == 4) fruit.Append(Sphere(16, 12), TRS({0.05f, 0.18f, 0.05f}, {0.3f, 0.22f, 0.3f}));                // pumpkin
    }
    glm::vec3 fruitCol[] = {{0.92f, 0.85f, 0.95f}, {0.62f, 0.45f, 0.28f}, {0.85f, 0.12f, 0.08f}, {0.95f, 0.8f, 0.25f}, {0.95f, 0.5f, 0.1f}};
    Material lm = Mat({0.25f, 0.55f, 0.18f}, 0.6f);
    lm.doubleSided = true;
    lm.translucency = 0.4f;
    lm.wind = 0.5f;
    std::vector<PropPart> parts = {{mound, Mat({0.3f, 0.2f, 0.12f}, 0.95f)}};
    if (!leaves.vertices.empty()) parts.push_back({leaves, lm});
    if (!stem.vertices.empty()) parts.push_back({stem, Mat(kind == 2 ? glm::vec3(0.5f, 0.38f, 0.22f) : glm::vec3(0.4f, 0.6f, 0.25f), 0.7f)});
    if (!fruit.vertices.empty()) parts.push_back({fruit, Mat(fruitCol[glm::clamp(kind, 0, 4)], 0.35f)});
    return parts;
}

// Water life ------------------------------------------------------------------
std::vector<PropPart> Fish() {   // ~0.35 m long, faces -Z
    MeshData body, fins, eye;
    body.Append(Sphere(14, 10), TRS({0, 0, 0}, {0.09f, 0.11f, 0.32f}));
    body.Append(Sphere(10, 8), TRS({0, 0.01f, -0.12f}, {0.075f, 0.09f, 0.12f}));
    Box(fins, {0, 0, 0.2f}, {0.012f, 0.16f, 0.1f}, {0, 0, 0});            // tail
    Box(fins, {0, 0.07f, 0.17f}, {0.01f, 0.06f, 0.06f}, {-35, 0, 0});
    Box(fins, {0, -0.07f, 0.17f}, {0.01f, 0.06f, 0.06f}, {35, 0, 0});
    Box(fins, {0, 0.1f, 0.0f}, {0.01f, 0.06f, 0.12f}, {-10, 0, 0});        // back fin
    Box(fins, {0.05f, -0.03f, -0.06f}, {0.05f, 0.006f, 0.04f}, {0, 0, -25});
    Box(fins, {-0.05f, -0.03f, -0.06f}, {0.05f, 0.006f, 0.04f}, {0, 0, 25});
    eye.Append(Sphere(8, 6), TRS({0.05f, 0.03f, -0.2f}, glm::vec3(0.018f)));
    eye.Append(Sphere(8, 6), TRS({-0.05f, 0.03f, -0.2f}, glm::vec3(0.018f)));
    Material skin = Mat({0.75f, 0.78f, 0.8f}, 0.25f, 0.6f);   // silvery; MeshRenderer colour tints it
    Material fin = Mat({0.7f, 0.72f, 0.75f}, 0.4f, 0.2f);
    fin.doubleSided = true;
    fin.translucency = 0.4f;
    return {{body, skin}, {fins, fin}, {eye, Mat({0.02f, 0.02f, 0.02f}, 0.1f)}};
}

// A thin wavy ribbon from the ground up (both faces share the strip, the material is double-sided).
static void Ribbon(MeshData& d, glm::vec3 base, float yaw, float h, float w, float phase, float curl) {
    const int N = 14;
    uint32_t start = (uint32_t)d.vertices.size();
    glm::vec3 side(std::cos(yaw), 0.0f, std::sin(yaw)), fwd(-side.z, 0.0f, side.x);
    for (int i = 0; i <= N; ++i) {
        float t = (float)i / N;
        glm::vec3 c = base + glm::vec3(0.0f, t * h, 0.0f) + fwd * (std::sin(t * 5.0f + phase) * 0.09f * t + curl * t * t) +
                      side * (std::cos(t * 3.0f + phase) * 0.05f * t);
        float half = w * (0.35f + 0.65f * std::sin(glm::min(t * 1.3f, 1.0f) * 3.14159f * 0.5f)) * (1.0f - t * 0.75f);
        float tw = std::sin(t * 4.0f + phase) * 0.6f;   // ribbon twists a little as it rises
        glm::vec3 s = side * std::cos(tw) + fwd * std::sin(tw);
        glm::vec3 n = glm::normalize(glm::cross(s, glm::vec3(0, 1, 0)));
        d.vertices.push_back({c - s * half, n, {0.0f, t}});
        d.vertices.push_back({c + s * half, n, {1.0f, t}});
    }
    for (int i = 0; i < N; ++i) {
        uint32_t k = start + i * 2;
        d.indices.insert(d.indices.end(), {k, k + 1, k + 2, k + 1, k + 3, k + 2});
    }
}

std::vector<PropPart> Seaweed() {   // a clump of wavy ribbons, ~1.2-1.6 m, swaying
    MeshData leaves, dark;
    for (int k = 0; k < 11; ++k) {
        float a = k * 2.399f, r = 0.04f + 0.05f * (k % 4);
        glm::vec3 base(std::cos(a) * r, -0.02f, std::sin(a) * r);
        float h = 0.8f + 0.11f * (k % 5);
        Ribbon(k % 3 == 0 ? dark : leaves, base, a * 1.7f, h, 0.05f + 0.012f * (k % 3), k * 1.3f, 0.12f * ((k % 2) ? 1.0f : -1.0f));
    }
    Material m = Mat({0.2f, 0.36f, 0.1f}, 0.55f), m2 = Mat({0.32f, 0.3f, 0.08f}, 0.6f);
    for (Material* x : {&m, &m2}) { x->doubleSided = true; x->wind = 1.0f; x->translucency = 0.6f; }
    return {{leaves, m}, {dark, m2}};
}

// A flat disc with a wedge cut out, like a water-lily leaf.
static void Pad(MeshData& d, glm::vec3 c, float r, float rot) {
    const int N = 22;
    uint32_t centre = (uint32_t)d.vertices.size();
    d.vertices.push_back({c, {0, 1, 0}, {0.5f, 0.5f}});
    for (int i = 0; i <= N; ++i) {
        float a = rot + 0.35f + (6.2832f - 0.7f) * i / N;
        float rr = r * (0.96f + 0.04f * std::sin(i * 2.7f));
        d.vertices.push_back({c + glm::vec3(std::cos(a) * rr, 0.004f * std::sin(i * 1.3f), std::sin(a) * rr), {0, 1, 0},
                              {0.5f + 0.5f * std::cos(a), 0.5f + 0.5f * std::sin(a)}});
    }
    for (int i = 0; i < N; ++i) d.indices.insert(d.indices.end(), {centre, centre + 2 + i, centre + 1 + i});
}

std::vector<PropPart> LilyPads() {   // a few floating leaves and a flower, ~2 m across
    MeshData pads, petals, heart;
    for (int k = 0; k < 7; ++k) {
        float a = k * 2.2f, r = 0.15f + 0.15f * k;
        Pad(pads, {std::cos(a) * r, 0.0f, std::sin(a) * r}, 0.16f + 0.05f * (k % 3), a * 3.0f);
    }
    glm::vec3 fc(0.32f, 0.0f, -0.12f);
    for (int ring = 0; ring < 2; ++ring)
        for (int i = 0; i < 8; ++i) {
            float tilt = ring ? 55.0f : 30.0f, len = ring ? 0.07f : 0.1f;
            float yaw = i * 45.0f + ring * 22.5f, ya = glm::radians(yaw);
            glm::vec3 dir(std::sin(ya), 0.0f, std::cos(ya));
            Box(petals, fc + dir * (len * 0.8f) + glm::vec3(0, 0.03f + ring * 0.03f, 0), {0.045f, 0.01f, len * 1.8f}, {-tilt, yaw, 0});
        }
    Box(heart, fc + glm::vec3(0, 0.06f, 0), {0.05f, 0.03f, 0.05f});
    Material pad = Mat({0.16f, 0.36f, 0.1f}, 0.35f);
    pad.doubleSided = true;
    Material pet = Mat({0.97f, 0.78f, 0.86f}, 0.5f);
    pet.translucency = 0.5f;
    return {{pads, pad}, {petals, pet}, {heart, Mat({1.0f, 0.8f, 0.2f}, 0.6f, 0.0f, glm::vec3(0.3f, 0.22f, 0.04f))}};
}

} // namespace ember::proc
