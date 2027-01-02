#pragma once
// 3D models with materials, node hierarchy, skinning and animation clips.
// Import: glTF 2.0 (.gltf/.glb from Blender, Sketchfab...) and FBX (.fbx from Mixamo, Blender, Maya...).
#include "ember/Renderer.h"
#include <map>
#include <glm/gtc/quaternion.hpp>
#include <memory>
#include <string>
#include <vector>

namespace ember {

struct ModelMaterial {
    Material material;
    std::shared_ptr<Texture> albedo, normal, orm, emissive;
    std::string name;
};

struct SubMesh {
    std::unique_ptr<Mesh> mesh;
    int material = 0;
    // Skinning: joint node indices + inverse bind matrices (per submesh, so multi-skin files work)
    std::vector<int> joints;
    std::vector<glm::mat4> inverseBind;
    int node = -1;          // node it hangs from (static meshes are baked in bind pose)
};

struct ModelNode {
    std::string name;
    int parent = -1;
    glm::vec3 t{0.0f};
    glm::quat r{1, 0, 0, 0};
    glm::vec3 s{1.0f};
};

struct AnimChannel {
    int node = 0;
    int path = 0;            // 0 translation, 1 rotation, 2 scale
    bool step = false;
    std::vector<float> times;
    std::vector<glm::vec4> values;
};

struct AnimationClip {
    std::string name;
    float duration = 0.0f;
    std::vector<AnimChannel> channels;
};

struct Pose {
    std::vector<glm::vec3> t;
    std::vector<glm::quat> r;
    std::vector<glm::vec3> s;
};

class Model {
public:
    std::string path;
    std::vector<SubMesh> meshes;
    std::vector<ModelMaterial> materials;
    std::vector<ModelNode> nodes;          // sorted parents-first
    std::vector<AnimationClip> clips;
    glm::vec3 boundsMin{-0.5f}, boundsMax{0.5f};
    bool skinned = false;
    int rootMotionNode = -1;               // first joint (hips) - for in-place playback
    // Optional level-of-detail chain (trees). lods[0] is this model.
    std::vector<Model*> lods;
    std::vector<float> lodDistances;       // switch distance for lods[1], lods[2]...

    int FindClip(const std::string& name) const;
    // the same, first through a list of renames (AnimatorComponent::clipMap)
    int FindClip(const std::string& name, const std::vector<std::pair<std::string, std::string>>& renames) const;
    void BindPose(Pose& out) const;
    void Sample(int clip, float time, bool loop, Pose& out, const Pose* rest = nullptr) const;   // rest: where the pieces the clip does not move are
    static void Blend(const Pose& a, const Pose& b, float t, Pose& out);
    void NodeGlobals(const Pose& pose, std::vector<glm::mat4>& out) const;
    void SkinMatrices(const SubMesh& sm, const std::vector<glm::mat4>& globals, std::vector<glm::mat4>& out) const;
    float Radius() const { return glm::length(boundsMax - boundsMin) * 0.5f; }

    static std::unique_ptr<Model> Load(const std::string& path);

    // The model standing still, with its pieces joined: one mesh per material (4.1). A box made of 38 moving flaps
    // costs 38 draws and 38 skeletons a frame while it moves, and 8 shared draws while it doesn't.
    struct StillPart { std::unique_ptr<Mesh> mesh; int material = 0; };
    const std::vector<StillPart>& Still(const std::vector<std::string>& hidden, const std::string& only = "");
private:
    std::map<std::string, std::vector<StillPart>> m_still;
};

} // namespace ember
