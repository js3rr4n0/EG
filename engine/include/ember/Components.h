#pragma once
// All built-in components. Components are plain data; systems live in Scene.
#include <cstdint>
#include <string>
#include <vector>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtx/quaternion.hpp>

namespace ember {

class Script;

struct IDComponent { uint64_t id = 0; };

struct TagComponent {
    std::string name = "Entity";
    std::string tag;          // free-form group, e.g. "Player", "Coin"
    bool active = true;
};

struct TransformComponent {
    glm::vec3 position{0.0f};
    glm::vec3 rotation{0.0f};   // Euler angles in degrees
    glm::vec3 scale{1.0f};

    glm::mat4 Matrix() const {
        return glm::translate(glm::mat4(1.0f), position) *
               glm::toMat4(glm::quat(glm::radians(rotation))) *
               glm::scale(glm::mat4(1.0f), scale);
    }
    glm::vec3 Forward() const { return glm::quat(glm::radians(rotation)) * glm::vec3(0, 0, -1); }
    glm::vec3 Right() const { return glm::quat(glm::radians(rotation)) * glm::vec3(1, 0, 0); }
    glm::vec3 Up() const { return glm::quat(glm::radians(rotation)) * glm::vec3(0, 1, 0); }
};

struct MeshRendererComponent {
    std::string mesh = "Cube";         // built-in / procedural name, or a .gltf/.glb/.fbx/.obj path
    glm::vec4 color{1.0f};
    std::string texture;               // albedo, relative to assets/
    std::string normalMap;
    std::string ormMap;                // R = AO, G = roughness, B = metallic
    glm::vec2 tiling{1.0f};
    float metallic = 0.0f;
    float roughness = 0.6f;
    float normalStrength = 1.0f;
    glm::vec3 emissive{0.0f};
    float alphaCutoff = 0.0f;
    bool doubleSided = false;
    bool unlit = false;
    bool castShadows = true;
    bool triplanar = false;            // world-space texturing, no stretching on scaled blocks
    float triplanarScale = 0.25f;
    float moss = 0.0f;
    float wind = 0.0f;
    float translucency = 0.0f;
    bool useModelMaterials = true;     // imported/procedural models keep their own materials (tinted by color)
};

// Skeletal animation player for models with clips (glTF / FBX / Mixamo).
struct AnimatorComponent {
    std::string clip;                  // clip to play (name or part of it, e.g. "Walk")
    float speed = 1.0f;
    bool loop = true;
    bool playing = true;
    bool inPlace = true;               // strip root motion (Mixamo-style)
    float blendTime = 0.25f;
    // runtime
    std::string currentClip;
    float time = 0.0f;
    std::string prevClip;
    float prevTime = 0.0f, blend = 1.0f;
};

// Infinite procedural terrain with grass and scattered vegetation.
struct TerrainComponent {
    uint32_t seed = 1;
    float chunkSize = 48.0f;
    int resolution = 48;
    int viewChunks = 6;                // radius in chunks
    float heightScale = 22.0f;
    float frequency = 0.006f;
    int octaves = 6;
    glm::vec2 flatCenter{0.0f};
    float flatRadius = 0.0f;           // flattened area (for buildings)
    float flatHeight = 0.0f;
    glm::vec2 pondCenter{0.0f};
    float pondRadius = 0.0f;
    float pondDepth = 0.0f;
    float grassDensity = 1.0f;
    float treeDensity = 0.5f;
    float rockDensity = 0.5f;
    float fernDensity = 0.6f;
    float bushDensity = 0.4f;
    glm::vec3 grassColorBase{0.10f, 0.20f, 0.05f};
    glm::vec3 grassColorTip{0.42f, 0.58f, 0.20f};
    float grassHeight = 0.55f;
    glm::vec3 tint{1.0f};
};

// CPU particle system (dust, smoke, fire, sparks, splashes, fireflies, leaves, rain...).
struct ParticleEmitterComponent {
    std::string preset = "Dust";
    std::string texture = "textures/fx/smoke.png";
    bool emitting = true;
    bool loop = true;
    float rate = 20.0f;               // particles per second
    int burst = 0;                    // particles emitted at once when it starts
    float lifetime = 2.0f, lifetimeVariance = 0.5f;
    float speed = 1.0f, speedVariance = 0.5f;
    glm::vec3 direction{0.0f, 1.0f, 0.0f};
    float spread = 30.0f;             // cone angle in degrees
    glm::vec3 spawnBox{0.0f};         // spawn volume (local half size)
    float gravity = 0.0f;             // multiplier of scene gravity
    float drag = 0.5f;
    float startSize = 0.3f, endSize = 1.0f;
    glm::vec4 startColor{1.0f}, endColor{1.0f, 1.0f, 1.0f, 0.0f};
    float spin = 30.0f;               // degrees / second (random sign)
    bool additive = false;            // glowing (fire, sparks, fireflies)
    bool lit = true;                  // affected by sun/ambient (smoke, dust)
    int maxParticles = 400;
    float duration = 0.0f;            // > 0: stop emitting after this many seconds
    bool destroyWhenDone = false;     // remove the entity when all particles died
};

// Fills an emitter with one of the built-in looks: Dust, Smoke, Fire, Sparks, Splash, Fireflies,
// Falling Leaves, Rain, Mist, Debris Dust.
void ApplyParticlePreset(ParticleEmitterComponent& e, const std::string& preset);
const std::vector<std::string>& ParticlePresets();

// Breaks into tumbling chunks with dust when Scene::Break() is called (or on hard impacts).
struct DestructibleComponent {
    int pieces = 3;                   // chunks per axis (scaled by the object's proportions)
    float force = 6.0f;
    float debrisLifetime = 12.0f;
    bool dust = true;
    bool breakOnImpact = true;
    float impactSpeed = 9.0f;         // m/s of the hitting body
    std::string sound = "sounds/crumble.wav";
};

// Destroys the entity after `remaining` seconds (debris, effects). Shrinks during the last second.
struct LifetimeComponent {
    float remaining = 5.0f;
    bool shrink = true;
    glm::vec3 startScale{0.0f};
};

struct CameraKey {
    float time = 0.0f;
    glm::vec3 position{0.0f};
    glm::vec3 rotation{0.0f};         // pitch, yaw, roll (degrees)
    float fov = 60.0f;
    float focusDistance = 0.0f;       // 0 = auto
    float aperture = 0.0f;            // depth of field strength
};

// Camera sequence for cutscenes / trailers. Record it from the editor's Cinematics panel.
struct CinematicComponent {
    std::vector<CameraKey> keys;
    float duration = 10.0f;
    bool playOnStart = false;
    bool loop = false;
    bool letterbox = true;
    bool skippable = true;
    std::string subtitle;             // shown at the bottom while playing
    // runtime
    bool playing = false;
    float time = 0.0f;
};

struct WaterComponent {             // unit plane on XZ, sized by Transform scale
    glm::vec3 shallowColor{0.24f, 0.36f, 0.26f};
    glm::vec3 deepColor{0.03f, 0.09f, 0.07f};
    float clarity = 1.6f;
    float waveStrength = 1.0f;
};

struct DecalComponent {             // projected along the box's local -Y
    std::string texture;
    glm::vec4 color{1.0f};
    float roughness = 0.7f;
    float wetness = 0.0f;              // > 0 = puddle-like reflective film
};

struct SpriteRendererComponent {
    glm::vec4 color{1.0f};
    std::string texture;
    int order = 0;                     // higher draws on top
    bool flipX = false;
    bool pixelArt = true;              // nearest filtering
    glm::vec4 uvRect{0, 0, 1, 1};      // for sprite sheets
};

struct CameraComponent {
    bool primary = true;
    bool orthographic = false;
    float fov = 60.0f;                 // degrees, perspective
    float orthoSize = 10.0f;           // vertical size, orthographic
    float nearClip = 0.1f;
    float farClip = 500.0f;
    float aperture = 0.0f;             // depth of field strength (0 = off)
    float focusDistance = 0.0f;        // metres, 0 = auto-focus

    glm::mat4 Projection(float aspect) const {
        if (orthographic) {
            float h = orthoSize * 0.5f, w = h * aspect;
            return glm::ortho(-w, w, -h, h, -farClip, farClip);
        }
        return glm::perspective(glm::radians(fov), aspect, nearClip, farClip);
    }
};

struct PointLightComponent {
    glm::vec3 color{1.0f, 0.85f, 0.6f};
    float intensity = 1.5f;
    float range = 10.0f;
};

enum class BodyType { Static = 0, Dynamic = 1, Kinematic = 2 };

struct RigidBodyComponent {
    BodyType type = BodyType::Dynamic;
    float mass = 1.0f;
    float gravityScale = 1.0f;
    float restitution = 0.0f;   // bounciness 0..1
    float friction = 0.5f;      // 0..1
    float linearDrag = 0.0f;
    bool lockZ = false;         // 2D games: keep the body on the XY plane
    float stepHeight = 0.0f;    // climb small ledges/stairs automatically (characters)
    float buoyancy = 1.0f;      // in water: > 1 floats, < 1 sinks, 0 ignores water
    bool freezeRotation = true; // false = tumbles (debris)
    bool ignoreDynamic = false; // only collides with static geometry (small fx chips)
    // runtime
    glm::vec3 angularVelocity{0.0f};   // degrees / second
    float submerged = 0.0f;            // 0..1 how deep in water
    float sleepTimer = 0.0f;
    bool sleeping = false;
    float speedBeforeStep = 0.0f;
    // runtime state
    glm::vec3 velocity{0.0f};
    bool grounded = false;
};

struct BoxColliderComponent {
    glm::vec3 halfExtents{0.5f};
    glm::vec3 offset{0.0f};
    bool isTrigger = false;
};

struct SphereColliderComponent {
    float radius = 0.5f;
    glm::vec3 offset{0.0f};
    bool isTrigger = false;
};

struct ScriptComponent {
    std::string className;
    Script* instance = nullptr;   // runtime only
};

struct AudioSourceComponent {
    std::string clip;            // path relative to assets/
    float volume = 1.0f;
    bool loop = false;
    bool playOnStart = true;
};

} // namespace ember
