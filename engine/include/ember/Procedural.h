#pragma once
// CPU mesh generators: primitives, architecture pieces and vegetation.
#include "ember/Graphics.h"
#include <vector>

namespace ember::proc {

struct MeshData {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    void Append(const MeshData& o, const glm::mat4& t = glm::mat4(1.0f));
    void RecalculateNormals();
};

MeshData Cube();
MeshData Sphere(int segments = 24, int rings = 16);
MeshData Plane(int subdivisions = 1);
MeshData Quad();
MeshData Cylinder(int segments = 24);
MeshData Arch(int segments = 16);                 // unit arch: 1 wide, 1 tall, 1 deep, semicircular opening
MeshData Stairs(int steps = 6);                   // unit staircase
MeshData Rock(uint32_t seed, int detail = 3);     // ~1 m mossy boulder
MeshData Fern(uint32_t seed, int fronds = 10);    // ~1.2 m fern (uses fern texture)
MeshData Vines(uint32_t seed);                    // hanging vine cards (~4 m)

struct TreeMeshes { MeshData trunk, leaves; };
TreeMeshes Tree(uint32_t seed, int lod);          // jungle tree, ~16-24 m, lod 0..2
TreeMeshes Bush(uint32_t seed);
TreeMeshes Pine(uint32_t seed, int lod);          // 4.0: a pine / fir, ~11-21 m, whorls of needle sprigs; lod 0..2

} // namespace ember::proc
