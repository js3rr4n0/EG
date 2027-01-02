#pragma once
#include <ember/Props.h>
// Asset cache: built-in primitives, procedural models (trees, rocks, ferns...), imported models and textures.
#include "ember/Model.h"
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

namespace ember {

class Assets {
public:
    static void Init();
    static void Shutdown();
    // Built-in names: Cube, Sphere, Plane, Quad, Cylinder, Arch, Stairs,
    // Tree 1..6, Bush 1..3, Rock 1..6, Fern 1..3, Vines 1..3 - or a path to .gltf/.glb/.fbx/.obj
    static Model* GetModel(const std::string& name);
    static Mesh* GetMesh(const std::string& name);      // first submesh
    static const std::vector<std::string>& MeshNames();
    // Drops cached shape models ("shape:...") that are no longer used (after editing sliders).
    static void PurgeShapes(const std::unordered_set<std::string>& keep);
    static std::shared_ptr<Texture> GetTexture(const std::string& path, bool pixelArt = false);
    // The file changed on disk (texture creator): the next GetTexture loads it again.
    static void ReloadTexture(const std::string& path);
    static void SetTexture(const std::string& name, std::shared_ptr<Texture> t);   // 4.1: a picture made by the program ("canvas:screen")
    // Models: a "<name>.model.json" from the Modeler changed on disk; or a model shown under a name without a file
    // (the Modeler's live preview). parts = what proc::PropPart lists hold.
    static void ReloadModel(const std::string& name);
    static void SetModelParts(const std::string& name, const std::vector<proc::PropPart>& parts);
    static Texture* White();
    static Texture* FlatNormal();
    // Shared nature materials (used by procedural models and terrain foliage)
    static Material BarkMaterial();
    static Material LeavesMaterial();
    static Material NeedlesMaterial();   // 4.0 pines
    static Material RockMaterial();
    static Material FernMaterial();
    static Material VinesMaterial();
};

} // namespace ember
