#include "ember/Serializer.h"
#include "ember/Core.h"

#include <nlohmann/json.hpp>

using json = nlohmann::json;

namespace glm {
static void to_json(json& j, const vec2& v) { j = {v.x, v.y}; }
static void to_json(json& j, const vec3& v) { j = {v.x, v.y, v.z}; }
static void to_json(json& j, const vec4& v) { j = {v.x, v.y, v.z, v.w}; }
static void from_json(const json& j, vec2& v) { v = {j.at(0).get<float>(), j.at(1).get<float>()}; }
static void from_json(const json& j, vec3& v) { v = {j.at(0).get<float>(), j.at(1).get<float>(), j.at(2).get<float>()}; }
static void from_json(const json& j, vec4& v) { v = {j.at(0).get<float>(), j.at(1).get<float>(), j.at(2).get<float>(), j.at(3).get<float>()}; }
}

namespace ember {

template <typename T> static void Read(const json& j, const char* key, T& out) {
    if (j.contains(key)) out = j.at(key).get<T>();
}

std::string SceneSerializer::ToString(Scene& scene) {
    json root;
    root["engine"] = "Ember";
    root["version"] = 1;
    root["name"] = scene.name;
    root["gravity"] = scene.gravity;
    auto& env = scene.environment;
    root["environment"] = {
        {"skyTop", env.skyTop}, {"skyHorizon", env.skyHorizon}, {"ambient", env.ambient},
        {"sunDirection", env.sunDirection}, {"sunColor", env.sunColor}, {"sunIntensity", env.sunIntensity},
        {"shadows", env.shadows}, {"shadowDistance", env.shadowDistance}, {"fogDensity", env.fogDensity},
        {"drawSky", env.drawSky}, {"clearColor", env.clearColor}};

    json entities = json::array();
    scene.Each([&](Entity e) {
        json je;
        auto& tag = e.Get<TagComponent>();
        je["id"] = std::to_string(e.ID());
        je["name"] = tag.name;
        if (!tag.tag.empty()) je["tag"] = tag.tag;
        if (!tag.active) je["active"] = false;
        auto& t = e.Get<TransformComponent>();
        je["transform"] = {{"position", t.position}, {"rotation", t.rotation}, {"scale", t.scale}};
        if (auto* c = e.TryGet<MeshRendererComponent>())
            je["meshRenderer"] = {{"mesh", c->mesh}, {"color", c->color}, {"texture", c->texture}, {"tiling", c->tiling},
                                  {"specular", c->specular}, {"shininess", c->shininess}, {"emissive", c->emissive},
                                  {"unlit", c->unlit}, {"castShadows", c->castShadows}};
        if (auto* c = e.TryGet<SpriteRendererComponent>())
            je["spriteRenderer"] = {{"color", c->color}, {"texture", c->texture}, {"order", c->order},
                                    {"flipX", c->flipX}, {"pixelArt", c->pixelArt}, {"uvRect", c->uvRect}};
        if (auto* c = e.TryGet<CameraComponent>())
            je["camera"] = {{"primary", c->primary}, {"orthographic", c->orthographic}, {"fov", c->fov},
                            {"orthoSize", c->orthoSize}, {"near", c->nearClip}, {"far", c->farClip}};
        if (auto* c = e.TryGet<PointLightComponent>())
            je["pointLight"] = {{"color", c->color}, {"intensity", c->intensity}, {"range", c->range}};
        if (auto* c = e.TryGet<RigidBodyComponent>())
            je["rigidBody"] = {{"type", (int)c->type}, {"mass", c->mass}, {"gravityScale", c->gravityScale},
                               {"restitution", c->restitution}, {"friction", c->friction},
                               {"linearDrag", c->linearDrag}, {"lockZ", c->lockZ}, {"velocity", c->velocity}};
        if (auto* c = e.TryGet<BoxColliderComponent>())
            je["boxCollider"] = {{"halfExtents", c->halfExtents}, {"offset", c->offset}, {"isTrigger", c->isTrigger}};
        if (auto* c = e.TryGet<SphereColliderComponent>())
            je["sphereCollider"] = {{"radius", c->radius}, {"offset", c->offset}, {"isTrigger", c->isTrigger}};
        if (auto* c = e.TryGet<ScriptComponent>()) je["script"] = {{"class", c->className}};
        if (auto* c = e.TryGet<AudioSourceComponent>())
            je["audioSource"] = {{"clip", c->clip}, {"volume", c->volume}, {"loop", c->loop}, {"playOnStart", c->playOnStart}};
        entities.push_back(je);
    });
    root["entities"] = entities;
    return root.dump(2);
}

bool SceneSerializer::FromString(Scene& scene, const std::string& text) {
    json root = json::parse(text, nullptr, false);
    if (root.is_discarded()) { EMBER_ERROR("Scene file is not valid JSON"); return false; }
    try {
        scene.Clear();
        Read(root, "name", scene.name);
        Read(root, "gravity", scene.gravity);
        if (root.contains("environment")) {
            auto& j = root["environment"];
            auto& env = scene.environment;
            Read(j, "skyTop", env.skyTop); Read(j, "skyHorizon", env.skyHorizon); Read(j, "ambient", env.ambient);
            Read(j, "sunDirection", env.sunDirection); Read(j, "sunColor", env.sunColor);
            Read(j, "sunIntensity", env.sunIntensity); Read(j, "shadows", env.shadows);
            Read(j, "shadowDistance", env.shadowDistance); Read(j, "fogDensity", env.fogDensity);
            Read(j, "drawSky", env.drawSky); Read(j, "clearColor", env.clearColor);
        }
        for (auto& je : root.value("entities", json::array())) {
            uint64_t id = 0;
            if (je.contains("id")) id = std::stoull(je["id"].get<std::string>());
            Entity e = scene.CreateEntity(je.value("name", "Entity"), id);
            auto& tag = e.Get<TagComponent>();
            Read(je, "tag", tag.tag);
            Read(je, "active", tag.active);
            if (je.contains("transform")) {
                auto& j = je["transform"]; auto& t = e.Get<TransformComponent>();
                Read(j, "position", t.position); Read(j, "rotation", t.rotation); Read(j, "scale", t.scale);
            }
            if (je.contains("meshRenderer")) {
                auto& j = je["meshRenderer"]; auto& c = e.Add<MeshRendererComponent>();
                Read(j, "mesh", c.mesh); Read(j, "color", c.color); Read(j, "texture", c.texture);
                Read(j, "tiling", c.tiling); Read(j, "specular", c.specular); Read(j, "shininess", c.shininess);
                Read(j, "emissive", c.emissive); Read(j, "unlit", c.unlit); Read(j, "castShadows", c.castShadows);
            }
            if (je.contains("spriteRenderer")) {
                auto& j = je["spriteRenderer"]; auto& c = e.Add<SpriteRendererComponent>();
                Read(j, "color", c.color); Read(j, "texture", c.texture); Read(j, "order", c.order);
                Read(j, "flipX", c.flipX); Read(j, "pixelArt", c.pixelArt); Read(j, "uvRect", c.uvRect);
            }
            if (je.contains("camera")) {
                auto& j = je["camera"]; auto& c = e.Add<CameraComponent>();
                Read(j, "primary", c.primary); Read(j, "orthographic", c.orthographic); Read(j, "fov", c.fov);
                Read(j, "orthoSize", c.orthoSize); Read(j, "near", c.nearClip); Read(j, "far", c.farClip);
            }
            if (je.contains("pointLight")) {
                auto& j = je["pointLight"]; auto& c = e.Add<PointLightComponent>();
                Read(j, "color", c.color); Read(j, "intensity", c.intensity); Read(j, "range", c.range);
            }
            if (je.contains("rigidBody")) {
                auto& j = je["rigidBody"]; auto& c = e.Add<RigidBodyComponent>();
                int type = 1; Read(j, "type", type); c.type = (BodyType)type;
                Read(j, "mass", c.mass); Read(j, "gravityScale", c.gravityScale); Read(j, "restitution", c.restitution);
                Read(j, "friction", c.friction); Read(j, "linearDrag", c.linearDrag); Read(j, "lockZ", c.lockZ);
                Read(j, "velocity", c.velocity);
            }
            if (je.contains("boxCollider")) {
                auto& j = je["boxCollider"]; auto& c = e.Add<BoxColliderComponent>();
                Read(j, "halfExtents", c.halfExtents); Read(j, "offset", c.offset); Read(j, "isTrigger", c.isTrigger);
            }
            if (je.contains("sphereCollider")) {
                auto& j = je["sphereCollider"]; auto& c = e.Add<SphereColliderComponent>();
                Read(j, "radius", c.radius); Read(j, "offset", c.offset); Read(j, "isTrigger", c.isTrigger);
            }
            if (je.contains("script")) e.Add<ScriptComponent>().className = je["script"].value("class", "");
            if (je.contains("audioSource")) {
                auto& j = je["audioSource"]; auto& c = e.Add<AudioSourceComponent>();
                Read(j, "clip", c.clip); Read(j, "volume", c.volume); Read(j, "loop", c.loop); Read(j, "playOnStart", c.playOnStart);
            }
        }
    } catch (const std::exception& ex) {
        EMBER_ERROR("Failed to read scene: %s", ex.what());
        return false;
    }
    return true;
}

bool SceneSerializer::Save(Scene& scene, const std::string& path) {
    bool ok = WriteTextFile(path, ToString(scene));
    if (ok) EMBER_INFO("Saved scene '%s'", path.c_str());
    else EMBER_ERROR("Could not write '%s'", path.c_str());
    return ok;
}

bool SceneSerializer::Load(Scene& scene, const std::string& path) {
    std::string text;
    if (!ReadTextFile(AssetPath(path), text)) { EMBER_ERROR("Scene '%s' not found", path.c_str()); return false; }
    bool ok = FromString(scene, text);
    if (ok) EMBER_INFO("Loaded scene '%s' (%zu entities)", path.c_str(), scene.EntityCount());
    return ok;
}

} // namespace ember
