#pragma once
// Models made in the editor's Modeler: simple shapes joined together, rounded, extruded or spun from an outline,
// then sculpted with brushes and painted. Saved as "<name>.model.json" and built into a mesh when loaded, like any model.
#include <ember/Props.h>

#include <string>
#include <vector>

namespace ember {

enum class ModelShape { Box = 0, Sphere, Cylinder, Cone, Torus, Wedge, Capsule, Extrude, Lathe, Count };
const char* ModelShapeName(ModelShape s);

struct ModelPart {
    std::string name;
    ModelShape shape = ModelShape::Box;
    glm::vec3 position{0.0f}, rotation{0.0f}, scale{1.0f};
    glm::vec3 color{0.8f};
    float roughness = 0.6f, metallic = 0.0f;
    glm::vec3 emissive{0.0f};
    std::string texture;               // optional picture (textures/...)
    std::string normalMap;
    float bevel = 0.0f;                // boxes: rounded edges (0..0.5 of the size)
    float thickness = 0.25f;           // torus: tube radius
    float taper = 0.0f;                // cone: top radius (0 = point)
    int sides = 24;                    // round shapes
    std::vector<glm::vec2> outline;    // extrude: shape seen from the front; lathe: (radius, height) profile
    int roundness = 1;                 // extrude / lathe: smooths the outline corners (0..4)
};

struct SculptStroke {
    glm::vec3 position{0.0f};
    float radius = 0.2f, strength = 0.05f;
    int mode = 0;                      // 0 pull out, 1 push in, 2 smooth, 3 flatten
};

struct PaintStroke {
    glm::vec3 position{0.0f};
    float radius = 0.15f;
    glm::vec3 color{1.0f};
};

struct ModelDesc {
    std::vector<ModelPart> parts;
    std::vector<SculptStroke> sculpt;
    std::vector<PaintStroke> paint;
    int detail = 2;                    // 1..4: how many polygons (more = smoother sculpting)
    bool mirror = false;               // brushes act on both sides (left / right, X)
};

// The model as one triangle soup too (for picking and brushes in the editor): which part each triangle came from.
struct BuiltModel {
    std::vector<proc::PropPart> parts;     // ready to render (one per material / paint colour)
    proc::MeshData merged;                 // everything in model space
    std::vector<int> triPart;              // part index of each triangle of `merged`
};

BuiltModel BuildModel(const ModelDesc& desc);
bool LoadModelDesc(const std::string& path, ModelDesc& out);   // path inside the assets / project ("models/made/x.model.json")
bool SaveModelDesc(const std::string& fullPath, const ModelDesc& desc);

}   // namespace ember
