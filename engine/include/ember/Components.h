#pragma once
// All built-in components. Components are plain data; systems live in Scene.
#include <cstdint>
#include <string>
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
    std::string mesh = "Cube";         // built-in name or path to .obj
    glm::vec4 color{1.0f};
    std::string texture;               // path relative to assets/
    glm::vec2 tiling{1.0f};
    float specular = 0.3f;
    float shininess = 32.0f;
    glm::vec3 emissive{0.0f};
    bool unlit = false;
    bool castShadows = true;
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
