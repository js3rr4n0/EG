#pragma once
#include "ember/Graphics.h"
#include <glm/glm.hpp>

namespace ember {

struct RenderCamera {
    glm::mat4 view{1.0f};
    glm::mat4 projection{1.0f};
    glm::vec3 position{0.0f};
    bool orthographic = false;
};

struct Material {
    glm::vec4 color{1.0f};
    Texture* texture = nullptr;
    glm::vec2 tiling{1.0f};
    float specular = 0.3f;
    float shininess = 32.0f;
    glm::vec3 emissive{0.0f};
    bool unlit = false;
};

struct Environment {
    glm::vec3 skyTop{0.32f, 0.52f, 0.85f};
    glm::vec3 skyHorizon{0.78f, 0.86f, 0.95f};
    glm::vec3 ambient{0.25f, 0.27f, 0.32f};
    glm::vec3 sunDirection{-0.4f, -1.0f, -0.3f};
    glm::vec3 sunColor{1.0f, 0.96f, 0.88f};
    float sunIntensity = 1.0f;
    bool shadows = true;
    float shadowDistance = 30.0f;
    float fogDensity = 0.0f;
    bool drawSky = true;
    glm::vec3 clearColor{0.1f, 0.1f, 0.12f};   // used when sky is off (e.g. 2D games)
};

struct PointLightData {
    glm::vec3 position;
    glm::vec3 color;
    float intensity;
    float range;
};

class Renderer {
public:
    static void Init(int shadowMapSize = 2048);
    static void Shutdown();

    static void BeginScene(const RenderCamera& camera, const Environment& env, int viewportW, int viewportH);
    static void SubmitMesh(const Mesh* mesh, const glm::mat4& transform, const Material& material, bool castShadows = true);
    static void SubmitSprite(const glm::mat4& transform, const glm::vec4& color, Texture* texture,
                             int order = 0, bool flipX = false, glm::vec4 uvRect = {0, 0, 1, 1});
    static void SubmitPointLight(const PointLightData& light);
    // Debug / editor helpers (always drawn on top of opaque geometry).
    static void DrawLine(const glm::vec3& a, const glm::vec3& b, const glm::vec4& color);
    static void DrawWireBox(const glm::mat4& transform, const glm::vec3& halfExtents, const glm::vec4& color);
    static void DrawWireSphere(const glm::vec3& center, float radius, const glm::vec4& color);
    static void SetGrid(bool enabled, bool plane2D = false);
    static void EndScene();
};

} // namespace ember
