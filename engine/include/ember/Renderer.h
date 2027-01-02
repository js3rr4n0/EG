#pragma once
// Ember forward+ HDR renderer: PBR materials, cascaded shadows, automatic instancing,
// frustum culling, GPU grass, water with screen-space reflections, decals and a
// post-processing stack (bloom, god rays, tonemapping, FXAA, resolution scaling).
#include "ember/Graphics.h"
#include <glm/glm.hpp>
#include <string>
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

// 4.1: what has happened to ONE object (a parcel): stains, burns, dents, crushed flat, and labels stuck on it.
// Everything is in the model's own space at rest, so it follows the object and its flaps.
struct ObjectWear {
    enum Kind { Water = 0, Burn = 1, Oil = 2, Mud = 3, Ink = 4 };
    static constexpr int kMarks = 28, kDents = 20, kLabels = 3, kTapes = 24;
    std::vector<glm::vec4> marks;      // centre, radius
    std::vector<glm::vec4> markInfo;   // kind, strength 0..1, seed, glowing embers 0..1
    std::vector<glm::vec4> dents;      // centre, radius
    std::vector<glm::vec4> push;       // how far the middle moves (x, y, z)
    std::vector<glm::vec4> labels;     // centre, side (0 front +Z, 1 top +Y, 2 back -Z)
    std::vector<glm::vec4> labelSize;  // half width, half height, first and last v of the picture
    std::vector<glm::vec4> tapeA, tapeB, tapeN;   // 4.2: strips of tape: from (and half width), to (and a seed), the side they are on
    Texture* labelTexture = nullptr;
    float crush = 0.0f;                // 0..1 flattened
    float burnt = 0.0f, soaked = 0.0f; // 4.2: 0..1 the whole thing, from a few spots to all of it
    glm::vec3 lo{0.0f}, hi{1.0f};      // the model's box
};

struct Material {
    const ObjectWear* wear = nullptr;
    glm::vec4 color{1.0f};
    Texture* albedo = nullptr;
    Texture* normal = nullptr;
    Texture* orm = nullptr;          // R = ambient occlusion, G = roughness, B = metallic (glTF layout)
    Texture* emissiveMap = nullptr;  // what glows and in which colour (lava, screens, fire); multiplied by emissive
    glm::vec2 tiling{1.0f};
    glm::vec2 uvOffset{0.0f};        // sprite sheets: which frame
    float metallic = 0.0f;
    float roughness = 0.7f;
    float normalStrength = 1.0f;
    glm::vec3 emissive{0.0f};
    float alphaCutoff = 0.0f;        // > 0 enables alpha testing (leaves, fences)
    bool blend = false;              // real transparency (glass, liquids): drawn after everything opaque, no shadow
    bool doubleSided = false;
    bool unlit = false;
    bool triplanar = false;          // world-space projection (rocks, cliffs) - no UVs needed
    float triplanarScale = 0.25f;
    float moss = 0.0f;               // 0..1 moss on upward-facing surfaces
    float wind = 0.0f;               // 0..1 vertex sway (foliage)
    float translucency = 0.0f;       // light passing through thin leaves
    bool terrain = false;            // internal: terrain splat shader
    float cutAbove = 1e9f;           // nothing above this world height is drawn (cut-away walls in life sims)
    bool nightGlow = false;          // emissive only after sunset (lit windows, street lamps, headlights)
    float seaLevel = -10000.0f;      // internal (terrain): beaches
    float snowHeight = 0.0f;         // internal (terrain): snow-capped peaks
    glm::vec4 terrainCut{0.0f};      // internal (terrain): x,z centre, w radius; y 1 = cut inside (horizon), 2 = cut outside (chunks)
    // 3.7 per-object style
    float toon = 0.0f;               // > 0: cel shading with this many light bands
    float rim = 0.0f;                // rim light strength
    glm::vec3 rimColor{1.0f};
    float outline = 0.0f;            // outline width (pixels at 1080p), 0 = none
    glm::vec3 outlineColor{0.0f};
    bool operator==(const Material& o) const;
};

// Names of the art styles (Environment::style), in order. "None" first.
const std::vector<const char*>& ArtStyleNames();
// The last error compiling a custom post shader (Environment::postShader), "" when it compiled.
const std::string& PostShaderError();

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
    glm::vec2 windDirection{1.0f, 0.35f};   // on the ground plane (x, z)
    float aoIntensity = 1.0f;        // screen-space ambient occlusion
    float aoRadius = 0.7f;
    // Time of day & weather (Scene turns these into sun / sky / fog values every frame)
    bool dayNight = false;           // drive sun, sky and light from timeOfDay
    float timeOfDay = 13.0f;         // hours, 0..24
    float dayLength = 0.0f;          // real minutes per in-game day while playing, 0 = time stands still
    int weather = 0;                 // 0 clear, 1 cloudy, 2 rain, 3 storm, 4 fog, 5 snow
    float cloudCover = 0.45f;        // 0 clear sky .. 1 overcast
    float cloudBase = 700.0f;        // volumetric clouds: height of the cloud bottoms (metres)
    float cloudThickness = 850.0f;   // how tall the clouds can grow
    float cloudDensity = 1.0f;       // thin wisps (0.3) .. heavy cumulus (2)
    float cloudSpeed = 1.0f;         // how fast the wind moves them
    float volumetric = 0.0f;         // ray-marched light scattering (sun shafts through fog / trees)
    float heat = 0.0f;               // hot air: the picture shimmers above the ground (deserts, lava)
    float dust = 0.0f;               // sand / dust storm: brown haze, grit on the camera lens
    bool lensEffects = true;         // rain drops, frost, heat and mud on the camera lens while playing
    // art style: a filter over the whole picture (pixel art, retro, cel shading, comic, sketch...). See ArtStyleNames().
    int style = 0;
    float styleAmount = 1.0f;        // 0..1 mixes with the normal picture
    float stylePixel = 4.0f;         // pixel styles: size of a pixel on screen
    float styleOutline = 1.0f;       // outline width (cel, comic, sketch, blueprint)
    // 3.7: more looks on top, one after another
    struct StyleLayer { int style = 0; float amount = 1.0f; };
    std::vector<StyleLayer> styleLayers;   // more art styles over the first one (VHS over pixel art, comic over noir...)
    std::string lut;                 // colour grading: a .cube file or a PNG strip (N*N x N), "" = none
    float lutAmount = 1.0f;
    std::string postShader;          // your own GLSL effect file (vec3 Effect(vec2 uv)), "" = none
    glm::vec4 postParams{0.5f};      // its four values (uParams), 0..1 sliders in the editor
    // derived each frame (not saved)
    glm::vec4 lens{0.0f};            // what is on the lens now: x water drops, y frost, z heat shimmer, w dust
    float wetness = 0.0f, snow = 0.0f, lightning = 0.0f, night = 0.0f, rain = 0.0f;
    // underwater tint (set by the scene when the camera is below a water surface)
    float underwater = 0.0f;
    glm::vec3 underwaterColor{0.05f, 0.25f, 0.3f};
};

// Hardware-dependent settings (the player's "Graphics" menu).
// Every user-facing graphics option. The built-in settings menu (ember/ui/SettingsMenu.h) edits this
// for any game; SaveUserSettings/LoadUserSettings persist it.
struct GraphicsSettings {
    int preset = 2;                  // 0 low, 1 medium, 2 high, 3 ultra, 4 custom
    // display (applied by the window / app)
    int displayMode = 0;             // 0 windowed, 1 borderless fullscreen, 2 exclusive fullscreen
    int resolutionW = 0, resolutionH = 0, refreshRate = 0;   // 0 = desktop / current
    bool vsync = true;
    int fpsLimit = 0;                // 0 = unlimited
    float fov = 0.0f;                // 0 = use the camera's own field of view
    // resolution & anti-aliasing
    float renderScale = 1.0f;        // internal resolution 0.25..2 (above 1 = supersampling)
    int upscaler = 1;                // 0 bilinear, 1 sharpened (FSR-style), 2 nearest (pixel art)
    float sharpness = 0.5f;
    bool taa = true;                 // temporal anti-aliasing; with renderScale < 1 it also upscales temporally
    bool fxaa = false;               // cheap fallback when TAA is off
    // lighting
    bool shadows = true;
    int shadowResolution = 2048;     // per cascade
    int shadowCascades = 3;          // 1..4
    bool softShadows = true;
    float shadowDistance = 1.0f;     // multiplier on the scene's shadow distance
    bool shadowCache = true;         // far cascades refresh every 2nd / 4th frame
    bool ssao = true;
    int aoQuality = 1;               // 0 low (8 samples) .. 3 ultra (24)
    bool ssr = true;                 // water reflections
    bool ssrSurfaces = false;        // screen-space ray-traced reflections on wet / glossy surfaces
    bool ssgi = false;               // screen-space ray-traced global illumination (1 bounce)
    bool contactShadows = false;     // ray-marched short shadows (grass, small details)
    bool volumetricFog = true;       // ray-marched sun shafts / fog (otherwise a cheap screen-space version)
    int ptBounces = 3;               // photo mode (path tracing): light bounces
    int ptMaxSamples = 512;          // photo mode: samples per pixel before the picture is finished
    // effects
    bool bloom = true;
    float bloomIntensity = 1.0f;
    bool godRays = true;
    float godRaysIntensity = 1.0f;
    bool dof = true;                 // depth of field (used by cameras with an aperture)
    int dofQuality = 1;              // 0 low, 1 high, 2 ultra
    bool motionBlur = false;
    float motionBlurStrength = 0.5f;
    float filmGrain = 0.0f;
    int artStyle = -1;               // -1 = the game's own style, else the player's choice (accessibility, taste)
    float chromaticAberration = 0.0f;
    float vignette = 1.0f;           // multiplier on the scene's vignette
    float brightness = 1.0f;         // exposure multiplier
    float contrast = 1.0f;           // multiplier on the scene's contrast
    float saturation = 1.0f;
    // world detail
    float grassDensity = 1.0f;       // 0 disables grass
    float grassDistance = 60.0f;
    float drawDistance = 400.0f;
    float viewDistance = 3000.0f;    // horizon: low-detail terrain out to this distance (metres)
    float lodBias = 1.0f;
    float particleDensity = 1.0f;
    float foliageTranslucency = 1.0f;
    int anisotropy = 8;              // texture filtering 1..16
    int textureQuality = 0;          // 0 full, 1 half, 2 quarter resolution (saves video memory; applies to newly loaded textures)
    int cloudQuality = 3;            // 0 flat painted clouds, 1-4 volumetric (ray-marched) clouds, more steps each level
    bool dynamicResolution = false;  // lower / raise the render scale on its own to hold the FPS target
    int dynamicTarget = 60;          // FPS the dynamic resolution aims for
    bool lensEffects = true;         // rain drops, frost and heat shimmer on the camera
    std::string language;            // the game's language for this player ("" = what the game says, "en", "es")
    // sound (4.0)
    float masterVolume = 1.0f, musicVolume = 0.8f, effectsVolume = 1.0f, ambienceVolume = 1.0f;
    // controls (3.6)
    float mouseSpeed = 1.0f;         // mouse look speed
    bool invertMouseY = false;
    bool gamepad = true;             // use a connected gamepad / controller
    float padLookSpeed = 1.0f;       // right stick look speed
    bool padInvertY = false;
    std::vector<int> padKeys;        // the key each gamepad button presses (empty = the defaults, see Input::GamepadKeys)
    static GraphicsSettings Preset(int p);
    static GraphicsSettings Phone(int screenHeight);   // the first run on a phone: about 800 lines, 60 FPS, no heavy effects
};

// Persistence of GraphicsSettings (settings.json next to the executable).
bool LoadUserSettings(GraphicsSettings& s, const std::string& path = "settings.json");
// Sets one setting by name from a JSON value ("volumetricFog", "false") - command line / tools.
bool ApplySetting(GraphicsSettings& s, const std::string& key, const std::string& value);
bool SaveUserSettings(const GraphicsSettings& s, const std::string& path = "settings.json");

struct PointLightData {
    glm::vec3 position;
    glm::vec3 color;
    float intensity;
    float range;
    float cone = 0.0f;                 // degrees, 0 = all around
    glm::vec3 direction{0.0f, -1.0f, 0.0f};
    bool shadows = false;
    uint32_t id = 0;                   // who it is: a lamp that stays keeps its shadow
    float size = 0.06f;                // metres: the edges of its shadows
    bool real = false;                 // falls off as real light does
    float air = 1.0f;                  // how much is seen in the air (times Environment::volumetric)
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
    bool ocean = false;              // infinite sea around the camera with real waves
    float waveHeight = 0.6f, waveLength = 14.0f, level = 0.0f;
};

struct DecalData {
    glm::mat4 transform{1.0f};       // unit cube
    Texture* texture = nullptr;
    Texture* normal = nullptr;
    glm::vec4 color{1.0f};
    float roughness = 0.6f;
    float wetness = 0.0f;            // darkens + makes glossy (puddles)
};

enum GpuPass { GP_Shadows, GP_Opaque, GP_Grass, GP_RayTrace, GP_AO, GP_Effects, GP_Transparent, GP_PathTrace, GP_Taa, GP_Dof,
               GP_MotionBlur, GP_Bloom, GP_Final, GP_Sky, GP_GI, GP_Count };
struct RenderStats {
    uint32_t culled = 0, instances = 0, batches = 0, shadowCascadesDrawn = 0;
    float gpuMs[GP_Count] = {};      // previous frames' GPU time per pass (timer queries)
    float gpuTotalMs = 0.0f;
    bool gpuTimers = false;
    uint32_t ptSamples = 0;          // accumulated path-tracing samples
    static const char* PassName(int i);
};

struct GrassBender { glm::vec3 position; float radius; };

struct ParticleInstance {
    glm::vec4 posSize;     // xyz world position, w size
    glm::vec4 color;
    float rotation;        // radians
    glm::vec4 velocity{0.0f};   // xyz velocity, w stretch (rain streaks)
};

// Path traced "photo mode": while enabled, every frame adds one more physically based sample (sun and lamp
// light with exact soft shadows, light bouncing between surfaces, sky light through openings, glossy
// reflections) to an image that keeps getting cleaner while the camera stays still. Moving the camera
// starts a new image; call ResetPathTrace() after objects change. Needs a still scene (pause the game).
struct PathTraceSettings {
    bool enabled = false;
    int maxSamples = 512;      // the image stops improving (and costing GPU time) after this many
    int bounces = 3;           // light bounces after the first surface
    float radius = 400.0f;     // objects farther than this (metres) are left out of the traced scene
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
    // Something touches the water here: rings spread out on every water surface (max 32 per frame).
    static void AddWaterRipple(const glm::vec3& position, float radius, float strength);
    static void SetTerrainTextures(Texture* const layers[8]);  // albedo/normal x {grass, dirt, rock, moss}

    // Debug / editor helpers
    static void DrawLine(const glm::vec3& a, const glm::vec3& b, const glm::vec4& color);
    static void DrawWireBox(const glm::mat4& transform, const glm::vec3& halfExtents, const glm::vec4& color);
    static void DrawWireSphere(const glm::vec3& center, float radius, const glm::vec4& color);
    static void SetGrid(bool enabled, bool plane2D = false);
    static void EndScene();

    static PathTraceSettings& PathTracing();
    static int PathTraceSamples();                  // samples in the current image
    static void ResetPathTrace();                   // rebuild the traced scene (objects moved / changed)
    static const std::string& PathTraceStatus();    // "1.2 M triangles, 4800 objects" or an error

    static bool SphereVisible(const glm::vec3& center, float radius);
    static bool BoxVisible(const glm::vec3& mn, const glm::vec3& mx);
    static const RenderStats& LastStats();
    static void RefreshLampShadows(int frames = 4);   // something changed its shape: every lamp redraws its shadow now
    static float Time();
};

} // namespace ember
