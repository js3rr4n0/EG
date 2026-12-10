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

} // namespace ember::proc
