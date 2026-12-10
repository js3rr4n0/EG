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
    if (!scene.hudTitle.empty() || !scene.hudObjective.empty()) root["hud"] = {{"title", scene.hudTitle}, {"objective", scene.hudObjective}};
    auto& env = scene.environment;
    root["environment"] = {
        {"skyTop", env.skyTop}, {"skyHorizon", env.skyHorizon}, {"ambient", env.ambient},
        {"sunDirection", env.sunDirection}, {"sunColor", env.sunColor}, {"sunIntensity", env.sunIntensity},
        {"shadows", env.shadows}, {"shadowDistance", env.shadowDistance}, {"fogDensity", env.fogDensity},
        {"drawSky", env.drawSky}, {"clearColor", env.clearColor}, {"ambientIntensity", env.ambientIntensity},
        {"fogHeightFalloff", env.fogHeightFalloff}, {"fogColor", env.fogColor}, {"clouds", env.clouds}, {"tonemap", env.tonemap},
        {"exposure", env.exposure}, {"bloom", env.bloom}, {"godRays", env.godRays}, {"contrast", env.contrast},
        {"saturation", env.saturation}, {"temperature", env.temperature}, {"vignette", env.vignette}, {"windStrength", env.windStrength}};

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
            je["meshRenderer"] = {{"mesh", c->mesh}, {"color", c->color}, {"texture", c->texture}, {"normalMap", c->normalMap},
                                  {"ormMap", c->ormMap}, {"tiling", c->tiling}, {"metallic", c->metallic}, {"roughness", c->roughness},
                                  {"normalStrength", c->normalStrength}, {"emissive", c->emissive}, {"alphaCutoff", c->alphaCutoff},
                                  {"doubleSided", c->doubleSided}, {"unlit", c->unlit}, {"castShadows", c->castShadows},
                                  {"triplanar", c->triplanar}, {"triplanarScale", c->triplanarScale}, {"moss", c->moss},
                                  {"wind", c->wind}, {"translucency", c->translucency}, {"useModelMaterials", c->useModelMaterials}};
        if (auto* c = e.TryGet<SpriteRendererComponent>())
            je["spriteRenderer"] = {{"color", c->color}, {"texture", c->texture}, {"order", c->order},
                                    {"flipX", c->flipX}, {"pixelArt", c->pixelArt}, {"uvRect", c->uvRect}};
        if (auto* c = e.TryGet<CameraComponent>())
            je["camera"] = {{"primary", c->primary}, {"orthographic", c->orthographic}, {"fov", c->fov},
                            {"orthoSize", c->orthoSize}, {"near", c->nearClip}, {"far", c->farClip},
                            {"aperture", c->aperture}, {"focusDistance", c->focusDistance}};
        if (auto* c = e.TryGet<PointLightComponent>())
            je["pointLight"] = {{"color", c->color}, {"intensity", c->intensity}, {"range", c->range}};
        if (auto* c = e.TryGet<RigidBodyComponent>())
            je["rigidBody"] = {{"type", (int)c->type}, {"mass", c->mass}, {"gravityScale", c->gravityScale},
                               {"restitution", c->restitution}, {"friction", c->friction},
                               {"linearDrag", c->linearDrag}, {"lockZ", c->lockZ}, {"velocity", c->velocity},
                               {"stepHeight", c->stepHeight}, {"buoyancy", c->buoyancy}, {"freezeRotation", c->freezeRotation}};
        if (auto* c = e.TryGet<BoxColliderComponent>())
            je["boxCollider"] = {{"halfExtents", c->halfExtents}, {"offset", c->offset}, {"isTrigger", c->isTrigger}};
        if (auto* c = e.TryGet<SphereColliderComponent>())
            je["sphereCollider"] = {{"radius", c->radius}, {"offset", c->offset}, {"isTrigger", c->isTrigger}};
        if (auto* c = e.TryGet<ScriptComponent>()) je["script"] = {{"class", c->className}};
        if (auto* c = e.TryGet<AudioSourceComponent>())
            je["audioSource"] = {{"clip", c->clip}, {"volume", c->volume}, {"loop", c->loop}, {"playOnStart", c->playOnStart}};
        if (auto* c = e.TryGet<AnimatorComponent>())
            je["animator"] = {{"clip", c->clip}, {"speed", c->speed}, {"loop", c->loop}, {"playing", c->playing},
                              {"inPlace", c->inPlace}, {"blendTime", c->blendTime}};
        if (auto* c = e.TryGet<TerrainComponent>())
            je["terrain"] = {{"seed", c->seed}, {"chunkSize", c->chunkSize}, {"resolution", c->resolution}, {"viewChunks", c->viewChunks},
                             {"heightScale", c->heightScale}, {"frequency", c->frequency}, {"octaves", c->octaves},
                             {"flatCenter", c->flatCenter}, {"flatRadius", c->flatRadius}, {"flatHeight", c->flatHeight},
                             {"pondCenter", c->pondCenter}, {"pondRadius", c->pondRadius}, {"pondDepth", c->pondDepth},
                             {"grassDensity", c->grassDensity}, {"treeDensity", c->treeDensity}, {"rockDensity", c->rockDensity},
                             {"fernDensity", c->fernDensity}, {"bushDensity", c->bushDensity}, {"grassColorBase", c->grassColorBase},
                             {"grassColorTip", c->grassColorTip}, {"grassHeight", c->grassHeight}, {"tint", c->tint}};
        if (auto* c = e.TryGet<WaterComponent>())
            je["water"] = {{"shallowColor", c->shallowColor}, {"deepColor", c->deepColor}, {"clarity", c->clarity}, {"waveStrength", c->waveStrength}};
        if (auto* c = e.TryGet<DecalComponent>())
            je["decal"] = {{"texture", c->texture}, {"color", c->color}, {"roughness", c->roughness}, {"wetness", c->wetness}};
        if (auto* c = e.TryGet<ParticleEmitterComponent>())
            je["particles"] = {{"preset", c->preset}, {"texture", c->texture}, {"emitting", c->emitting}, {"loop", c->loop},
                               {"rate", c->rate}, {"burst", c->burst}, {"lifetime", c->lifetime}, {"lifetimeVariance", c->lifetimeVariance},
                               {"speed", c->speed}, {"speedVariance", c->speedVariance}, {"direction", c->direction}, {"spread", c->spread},
                               {"spawnBox", c->spawnBox}, {"gravity", c->gravity}, {"drag", c->drag}, {"startSize", c->startSize},
                               {"endSize", c->endSize}, {"startColor", c->startColor}, {"endColor", c->endColor}, {"spin", c->spin},
                               {"additive", c->additive}, {"lit", c->lit}, {"maxParticles", c->maxParticles}, {"duration", c->duration},
                               {"destroyWhenDone", c->destroyWhenDone}};
        if (auto* c = e.TryGet<DestructibleComponent>())
            je["destructible"] = {{"pieces", c->pieces}, {"force", c->force}, {"debrisLifetime", c->debrisLifetime}, {"dust", c->dust},
                                  {"breakOnImpact", c->breakOnImpact}, {"impactSpeed", c->impactSpeed}, {"sound", c->sound}};
        if (auto* c = e.TryGet<CinematicComponent>()) {
            json keys = json::array();
            for (auto& k : c->keys)
                keys.push_back({{"time", k.time}, {"position", k.position}, {"rotation", k.rotation}, {"fov", k.fov},
                                {"focusDistance", k.focusDistance}, {"aperture", k.aperture}});
            je["cinematic"] = {{"keys", keys}, {"duration", c->duration}, {"playOnStart", c->playOnStart}, {"loop", c->loop},
                               {"letterbox", c->letterbox}, {"skippable", c->skippable}, {"subtitle", c->subtitle}};
        }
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
        scene.hudTitle.clear(); scene.hudObjective.clear();
        if (root.contains("hud")) { Read(root["hud"], "title", scene.hudTitle); Read(root["hud"], "objective", scene.hudObjective); }
        if (root.contains("environment")) {
            auto& j = root["environment"];
            auto& env = scene.environment;
            Read(j, "skyTop", env.skyTop); Read(j, "skyHorizon", env.skyHorizon); Read(j, "ambient", env.ambient);
            Read(j, "sunDirection", env.sunDirection); Read(j, "sunColor", env.sunColor);
            Read(j, "sunIntensity", env.sunIntensity); Read(j, "shadows", env.shadows);
            Read(j, "shadowDistance", env.shadowDistance); Read(j, "fogDensity", env.fogDensity);
            Read(j, "drawSky", env.drawSky); Read(j, "clearColor", env.clearColor);
            Read(j, "ambientIntensity", env.ambientIntensity); Read(j, "fogHeightFalloff", env.fogHeightFalloff);
            Read(j, "fogColor", env.fogColor); Read(j, "clouds", env.clouds); Read(j, "tonemap", env.tonemap);
            Read(j, "exposure", env.exposure); Read(j, "bloom", env.bloom); Read(j, "godRays", env.godRays);
            Read(j, "contrast", env.contrast); Read(j, "saturation", env.saturation); Read(j, "temperature", env.temperature);
            Read(j, "vignette", env.vignette); Read(j, "windStrength", env.windStrength);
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
                Read(j, "normalMap", c.normalMap); Read(j, "ormMap", c.ormMap); Read(j, "tiling", c.tiling);
                Read(j, "metallic", c.metallic); Read(j, "roughness", c.roughness); Read(j, "normalStrength", c.normalStrength);
                Read(j, "emissive", c.emissive); Read(j, "alphaCutoff", c.alphaCutoff); Read(j, "doubleSided", c.doubleSided);
                Read(j, "unlit", c.unlit); Read(j, "castShadows", c.castShadows); Read(j, "triplanar", c.triplanar);
                Read(j, "triplanarScale", c.triplanarScale); Read(j, "moss", c.moss); Read(j, "wind", c.wind);
                Read(j, "translucency", c.translucency); Read(j, "useModelMaterials", c.useModelMaterials);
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
                Read(j, "aperture", c.aperture); Read(j, "focusDistance", c.focusDistance);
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
                Read(j, "velocity", c.velocity); Read(j, "stepHeight", c.stepHeight);
                Read(j, "buoyancy", c.buoyancy); Read(j, "freezeRotation", c.freezeRotation);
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
            if (je.contains("animator")) {
                auto& j = je["animator"]; auto& c = e.Add<AnimatorComponent>();
                Read(j, "clip", c.clip); Read(j, "speed", c.speed); Read(j, "loop", c.loop); Read(j, "playing", c.playing);
                Read(j, "inPlace", c.inPlace); Read(j, "blendTime", c.blendTime);
            }
            if (je.contains("terrain")) {
                auto& j = je["terrain"]; auto& c = e.Add<TerrainComponent>();
                Read(j, "seed", c.seed); Read(j, "chunkSize", c.chunkSize); Read(j, "resolution", c.resolution);
                Read(j, "viewChunks", c.viewChunks); Read(j, "heightScale", c.heightScale); Read(j, "frequency", c.frequency);
                Read(j, "octaves", c.octaves); Read(j, "flatCenter", c.flatCenter); Read(j, "flatRadius", c.flatRadius);
                Read(j, "flatHeight", c.flatHeight); Read(j, "pondCenter", c.pondCenter); Read(j, "pondRadius", c.pondRadius);
                Read(j, "pondDepth", c.pondDepth); Read(j, "grassDensity", c.grassDensity); Read(j, "treeDensity", c.treeDensity);
                Read(j, "rockDensity", c.rockDensity); Read(j, "fernDensity", c.fernDensity); Read(j, "bushDensity", c.bushDensity);
                Read(j, "grassColorBase", c.grassColorBase); Read(j, "grassColorTip", c.grassColorTip);
                Read(j, "grassHeight", c.grassHeight); Read(j, "tint", c.tint);
            }
            if (je.contains("water")) {
                auto& j = je["water"]; auto& c = e.Add<WaterComponent>();
                Read(j, "shallowColor", c.shallowColor); Read(j, "deepColor", c.deepColor); Read(j, "clarity", c.clarity);
                Read(j, "waveStrength", c.waveStrength);
            }
            if (je.contains("decal")) {
                auto& j = je["decal"]; auto& c = e.Add<DecalComponent>();
                Read(j, "texture", c.texture); Read(j, "color", c.color); Read(j, "roughness", c.roughness); Read(j, "wetness", c.wetness);
            }
            if (je.contains("particles")) {
                auto& j = je["particles"]; auto& c = e.Add<ParticleEmitterComponent>();
                if (j.contains("preset")) ApplyParticlePreset(c, j["preset"].get<std::string>());   // preset first, fields override
                Read(j, "texture", c.texture); Read(j, "emitting", c.emitting); Read(j, "loop", c.loop);
                Read(j, "rate", c.rate); Read(j, "burst", c.burst); Read(j, "lifetime", c.lifetime); Read(j, "lifetimeVariance", c.lifetimeVariance);
                Read(j, "speed", c.speed); Read(j, "speedVariance", c.speedVariance); Read(j, "direction", c.direction); Read(j, "spread", c.spread);
                Read(j, "spawnBox", c.spawnBox); Read(j, "gravity", c.gravity); Read(j, "drag", c.drag); Read(j, "startSize", c.startSize);
                Read(j, "endSize", c.endSize); Read(j, "startColor", c.startColor); Read(j, "endColor", c.endColor); Read(j, "spin", c.spin);
                Read(j, "additive", c.additive); Read(j, "lit", c.lit); Read(j, "maxParticles", c.maxParticles); Read(j, "duration", c.duration);
                Read(j, "destroyWhenDone", c.destroyWhenDone);
            }
            if (je.contains("destructible")) {
                auto& j = je["destructible"]; auto& c = e.Add<DestructibleComponent>();
                Read(j, "pieces", c.pieces); Read(j, "force", c.force); Read(j, "debrisLifetime", c.debrisLifetime); Read(j, "dust", c.dust);
                Read(j, "breakOnImpact", c.breakOnImpact); Read(j, "impactSpeed", c.impactSpeed); Read(j, "sound", c.sound);
            }
            if (je.contains("cinematic")) {
                auto& j = je["cinematic"]; auto& c = e.Add<CinematicComponent>();
                Read(j, "duration", c.duration); Read(j, "playOnStart", c.playOnStart); Read(j, "loop", c.loop);
                Read(j, "letterbox", c.letterbox); Read(j, "skippable", c.skippable); Read(j, "subtitle", c.subtitle);
                for (auto& k : j.value("keys", json::array())) {
                    CameraKey ck;
                    Read(k, "time", ck.time); Read(k, "position", ck.position); Read(k, "rotation", ck.rotation); Read(k, "fov", ck.fov);
                    Read(k, "focusDistance", ck.focusDistance); Read(k, "aperture", ck.aperture);
                    c.keys.push_back(ck);
                }
            }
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
