#pragma once
// Ember forward+ HDR renderer: PBR materials, cascaded shadows, automatic instancing,
// frustum culling, GPU grass, water with screen-space reflections, decals and a
// post-processing stack (bloom, god rays, tonemapping, FXAA, resolution scaling).
#include "ember/Graphics.h"
#include <glm/glm.hpp>
#include <vector>

namespace ember {

struct RenderCamera {
    glm::mat4 view{1.0f};
    glm::mat4 projection{1.0f};
    glm::vec3 position{0.0f};
    bool orthographic = false;
    float nearClip = 0.1f, farClip = 500.0f;
    float aperture = 0.0f;           // depth of field strength (0 = off)
    float focusDistance = 0.0f;      // metres, 0 = auto-focus on the screen centre
    bool cut = false;                // camera cut this frame (resets temporal history)
};

struct Material {
    glm::vec4 color{1.0f};
    Texture* albedo = nullptr;
    Texture* normal = nullptr;
    Texture* orm = nullptr;          // R = ambient occlusion, G = roughness, B = metallic (glTF layout)
    glm::vec2 tiling{1.0f};
    float metallic = 0.0f;
    float roughness = 0.7f;
    float normalStrength = 1.0f;
    glm::vec3 emissive{0.0f};
    float alphaCutoff = 0.0f;        // > 0 enables alpha testing (leaves, fences)
    bool doubleSided = false;
    bool unlit = false;
    bool triplanar = false;          // world-space projection (rocks, cliffs) - no UVs needed
    float triplanarScale = 0.25f;
    float moss = 0.0f;               // 0..1 moss on upward-facing surfaces
    float wind = 0.0f;               // 0..1 vertex sway (foliage)
    float translucency = 0.0f;       // light passing through thin leaves
    bool terrain = false;            // internal: terrain splat shader
    bool operator==(const Material& o) const;
};

struct Environment {
    glm::vec3 skyTop{0.32f, 0.52f, 0.85f};
    glm::vec3 skyHorizon{0.78f, 0.86f, 0.95f};
    glm::vec3 ambient{0.25f, 0.27f, 0.32f};
    float ambientIntensity = 1.0f;
    glm::vec3 sunDirection{-0.4f, -1.0f, -0.3f};
    glm::vec3 sunColor{1.0f, 0.96f, 0.88f};
    float sunIntensity = 1.0f;
    bool shadows = true;
    float shadowDistance = 30.0f;
    float fogDensity = 0.0f;
    float fogHeightFalloff = 0.0f;   // > 0: fog thicker near the ground
    glm::vec3 fogColor{0.0f};        // 0 = use horizon colour
    bool drawSky = true;
    bool clouds = true;
    glm::vec3 clearColor{0.1f, 0.1f, 0.12f};
    // Look / post processing (per scene)
    int tonemap = 1;                 // 0 none (2D), 1 ACES filmic, 2 AgX-like soft
    float exposure = 1.0f;
    float bloom = 0.04f;
    float godRays = 0.0f;            // strength of light shafts
    float contrast = 1.0f, saturation = 1.0f, temperature = 0.0f;
    float vignette = 0.2f;
    float windStrength = 1.0f;
    float aoIntensity = 1.0f;        // screen-space ambient occlusion
    float aoRadius = 0.7f;
};

// Hardware-dependent settings (the player's "Graphics" menu).
struct GraphicsSettings {
    int preset = 2;                  // 0 low, 1 medium, 2 high, 3 ultra, 4 custom
    float renderScale = 1.0f;        // internal resolution 0.25..2
    int upscaler = 1;                // 0 bilinear, 1 sharpened (FSR-style), 2 nearest (pixel art)
    float sharpness = 0.5f;
    bool taa = true;                 // temporal anti-aliasing; with renderScale < 1 it also upscales temporally
    bool fxaa = false;               // cheap fallback when TAA is off
    bool ssao = true;
    bool dof = true;                 // depth of field (used by cameras with an aperture)
    bool bloom = true;
    bool godRays = true;
    bool ssr = true;
    bool shadows = true;
    int shadowResolution = 2048;     // per cascade
    int shadowCascades = 3;          // 1..4
    bool softShadows = true;
    float grassDensity = 1.0f;       // 0 disables grass
    float grassDistance = 60.0f;
    float drawDistance = 400.0f;
    float lodBias = 1.0f;
    bool vsync = true;
    int fpsLimit = 0;                // 0 = unlimited
    static GraphicsSettings Preset(int p);
};

struct PointLightData {
    glm::vec3 position;
    glm::vec3 color;
    float intensity;
    float range;
};

struct GrassParams {
    uint32_t heightTexture = 0;      // RG32F: height, density
    glm::vec2 heightOrigin{0.0f};    // world XZ of texel (0,0)
    float heightSize = 128.0f;       // world size covered
    glm::vec3 colorBase{0.10f, 0.22f, 0.05f};
    glm::vec3 colorTip{0.45f, 0.62f, 0.22f};
    float bladeHeight = 0.55f;
};

struct WaterParams {
    glm::mat4 transform{1.0f};       // unit plane (XZ) scaled
    glm::vec3 shallowColor{0.22f, 0.36f, 0.24f};
    glm::vec3 deepColor{0.03f, 0.09f, 0.07f};
    float clarity = 1.6f;            // meters of visibility
    float waveStrength = 1.0f;
};

struct DecalData {
    glm::mat4 transform{1.0f};       // unit cube
    Texture* texture = nullptr;
    Texture* normal = nullptr;
    glm::vec4 color{1.0f};
    float roughness = 0.6f;
    float wetness = 0.0f;            // darkens + makes glossy (puddles)
};

struct RenderStats { uint32_t culled = 0, instances = 0, batches = 0; };

struct GrassBender { glm::vec3 position; float radius; };

struct ParticleInstance {
    glm::vec4 posSize;     // xyz world position, w size
    glm::vec4 color;
    float rotation;        // radians
};

class Renderer {
public:
    static void Init(int shadowMapSize = 2048);
    static void Shutdown();
    static GraphicsSettings& Settings();
    static void ApplySettings();     // call after changing Settings()

    // Begin rendering into the currently bound framebuffer of size w x h.
    static void BeginScene(const RenderCamera& camera, const Environment& env, int width, int height);
    static void SubmitMesh(const Mesh* mesh, const glm::mat4& transform, const Material& material,
                           bool castShadows = true, const glm::vec4& tint = glm::vec4(1.0f));
    // Pre-built instance lists (foliage). Bounds are for culling the whole group.
    static void SubmitInstances(const Mesh* mesh, const Material& material, const InstanceData* instances, int count,
                                bool castShadows, const glm::vec3& boundsMin, const glm::vec3& boundsMax);
    static void SubmitSkinned(const Mesh* mesh, const glm::mat4& transform, const Material& material,
                              const std::vector<glm::mat4>& bones, bool castShadows = true);
    static void SubmitSprite(const glm::mat4& transform, const glm::vec4& color, Texture* texture,
                             int order = 0, bool flipX = false, glm::vec4 uvRect = {0, 0, 1, 1});
    static void SubmitPointLight(const PointLightData& light);
    static void SubmitWater(const WaterParams& water);
    static void SubmitDecal(const DecalData& decal);
    // Camera-facing soft particles; the data must stay alive until EndScene().
    static void SubmitParticles(Texture* texture, bool additive, bool lit, const ParticleInstance* particles, int count);
    static void SetGrass(const GrassParams* grass);   // nullptr = no grass this frame
    static void AddGrassBender(const GrassBender& b);  // characters/objects push the grass aside (max 16)
    static void SetTerrainTextures(Texture* const layers[8]);  // albedo/normal x {grass, dirt, rock, moss}

    // Debug / editor helpers
    static void DrawLine(const glm::vec3& a, const glm::vec3& b, const glm::vec4& color);
    static void DrawWireBox(const glm::mat4& transform, const glm::vec3& halfExtents, const glm::vec4& color);
    static void DrawWireSphere(const glm::vec3& center, float radius, const glm::vec4& color);
    static void SetGrid(bool enabled, bool plane2D = false);
    static void EndScene();

    static bool SphereVisible(const glm::vec3& center, float radius);
    static bool BoxVisible(const glm::vec3& mn, const glm::vec3& mx);
    static const RenderStats& LastStats();
    static float Time();
};

} // namespace ember
