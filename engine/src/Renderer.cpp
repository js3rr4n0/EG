#include "ember/Renderer.h"
#include "ember/Assets.h"
#include "ember/Core.h"
#include "Shaders.h"
#include "PathTracer.h"
#include "CloudNoise.h"

#include <glad/gl.h>
#include <filesystem>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <algorithm>
#include <chrono>
#include <cstring>
#include <map>
#include <memory>
#include <unordered_map>
#include <vector>

namespace ember {
static int g_lampRefresh = 0;   // frames in which every lamp redraws its shadow


using namespace shaders;

const std::vector<const char*>& ArtStyleNames() {
    static const std::vector<const char*> names = {"None", "Pixel art", "Retro 8-bit", "Handheld green", "16-bit", "Cel shading", "Comic book",
                                                   "Pencil sketch", "Watercolour", "Oil painting", "CRT arcade", "VHS tape", "Noir",
                                                   "Old photo", "Night vision", "Thermal camera", "Blueprint", "128-bit era",
                                                   "Impasto oil"};
    return names;
}

bool Material::operator==(const Material& o) const {
    return wear == o.wear && color == o.color && albedo == o.albedo && normal == o.normal && orm == o.orm && emissiveMap == o.emissiveMap && tiling == o.tiling && uvOffset == o.uvOffset &&
           metallic == o.metallic && roughness == o.roughness && normalStrength == o.normalStrength && emissive == o.emissive &&
           alphaCutoff == o.alphaCutoff && blend == o.blend && doubleSided == o.doubleSided && unlit == o.unlit && triplanar == o.triplanar &&
           triplanarScale == o.triplanarScale && moss == o.moss && wind == o.wind && translucency == o.translucency && terrain == o.terrain &&
           seaLevel == o.seaLevel && snowHeight == o.snowHeight && nightGlow == o.nightGlow && terrainCut == o.terrainCut && cutAbove == o.cutAbove &&
           toon == o.toon && rim == o.rim && rimColor == o.rimColor && outline == o.outline && outlineColor == o.outlineColor;
}

// ============================================================== state =======
struct FrameUBO {
    glm::mat4 viewProj, view, proj, invViewProj;
    glm::mat4 cascadeMat[4];
    glm::vec4 cascadeSplits;
    glm::vec4 camPos, sunDir, sunColor, skyTop, skyHorizon, ambient, fogColor, screen, shadowParams;
    glm::vec4 pointPos[32], pointColor[32];
    glm::vec4 cascadeTexel;
    glm::vec4 wind;        // xy direction (x, z), z strength, w gust phase
    glm::vec4 weather;     // x wetness, y snow, z lightning flash, w night
    glm::vec4 sky;         // x cloud cover, y underwater, z rain, w unused
    glm::vec4 clouds;      // x base, y thickness, z volumetric on, w density
    glm::vec4 cloudDrift;  // xy wind offset, z slow change
    glm::vec4 pointDir[32];
    glm::mat4 lampMat[16];
    glm::vec4 lampInfo[16], lampRect[16];
};
static constexpr int kLights = 32, kLampTiles = 16;

struct Single { InstanceData inst; glm::vec4 sphere; };
struct Group { const InstanceData* data; int count; glm::vec3 bmin, bmax; };
struct Batch {
    const Mesh* mesh;
    int material;
    bool shadows;
    std::vector<Single> singles;
    std::vector<Group> groups;
};
struct SkinnedCmd { const Mesh* mesh; int material; glm::mat4 model; std::vector<glm::mat4> bones; bool shadows; glm::vec4 sphere; };
struct SpriteCmd { glm::mat4 model; glm::vec4 color; Texture* tex; int order; float depth; bool flip; glm::vec4 uv; };
struct LineVertex { glm::vec3 pos; glm::vec4 color; };
struct SpriteVertex { glm::vec3 pos; glm::vec4 color; glm::vec2 uv; float tex; };

static constexpr int kMaxSprites = 4096;
static constexpr int kMaxLines = 65536;

enum Variant { V_SKINNED = 1, V_ALPHA = 2, V_TRIPLANAR = 4, V_TERRAIN = 8, V_WIND = 16, V_OUTLINE = 32, V_WEAR = 64 };

struct RendererData {
    GraphicsSettings settings;
    std::map<int, std::unique_ptr<Shader>> meshShaders, depthShaders;
    std::unique_ptr<Shader> sky, grass, water, decal, sprite, line, grid, bloomDown, bloomUp, godRays, composite, final;
    std::unique_ptr<Shader> ssao, ssaoApply, taa, dofFocus, dofPrefilter, dofBokeh, dofPost, dofCombine, motionBlur;
    std::unique_ptr<RenderTarget> ao, history[2], dofHalfA, dofHalfB, dofOut, focus[2], mbOut, giA, giB;
    std::unique_ptr<Shader> ssgi, ssBlur, ssLight, volumetric, addTex;
    std::unique_ptr<RenderTarget> volRT;
    std::unique_ptr<Shader> lampAir, lampAirAdd;
    int lampAtlas = 0;
    uint32_t rawSampler = 0;
    struct LampTile { uint32_t id = 0; uint64_t hash = 0; uint32_t used = 0; glm::mat4 view{0.0f}; };
    LampTile lampTiles[16];
    int lampGrid = 0;
    std::unique_ptr<Mesh> oceanMesh;
    int focusIndex = 0;
    bool focusValid = false;
    float lastTime = 0.0f;
    std::vector<glm::vec2> dofKernel[3];
    // shadow cascade cache
    glm::mat4 shadowVP[4];
    float shadowTexel[4] = {};
    glm::vec3 shadowCamPos[4], shadowCamFwd[4];
    bool lampShadowsValid = false;
    bool shadowValid = false;
    glm::vec3 shadowSun{0.0f};
    int shadowRes = 0, shadowCount = 0;
    // GPU timer queries (3 frames in flight so reading never stalls)
    GLuint queries[3][GP_Count] = {};
    bool queryUsed[3][GP_Count] = {};
    float gpuMs[GP_Count] = {};
    int queryFrame = 0, activePass = -1;
    bool timersOk = false;
    int historyIndex = 0;
    bool historyValid = false;
    glm::mat4 prevViewProj{1.0f};
    glm::vec3 prevCamPos{0.0f};
    uint32_t frameIndex = 0;
    std::vector<GrassBender> benders;
    struct ParticleBatch { Texture* tex; bool additive, lit; const ParticleInstance* data; int count; float dist; };
    std::vector<ParticleBatch> particles;
    std::unique_ptr<Shader> particleShader;
    uint32_t particleVao = 0, particleQuad = 0, particleInst = 0;
    size_t particleCap = 0;
    std::unique_ptr<ShadowMap> shadow;
    std::unique_ptr<RenderTarget> hdr, depthCopy, colorCopy, rays, ldr, ldr2;
    // 3.7 screen effects: style layers, LUT grading, the game's own shader
    std::unique_ptr<Shader> stylePass, grade, custom;
    std::shared_ptr<Texture> lut;
    std::string lutPath, customPath, customError;
    int lutSize = 0, customCheck = 0;
    long long customStamp = 0;
    std::vector<std::unique_ptr<RenderTarget>> bloom;
    uint32_t ubo = 0, emptyVao = 0, spriteVao = 0, spriteVbo = 0, spriteIbo = 0, lineVao = 0, lineVbo = 0;
    Mesh* planeMesh = nullptr;
    Mesh* cubeMesh = nullptr;

    RenderCamera cam;
    Environment env;
    int outW = 1, outH = 1, inW = 1, inH = 1;
    GLint prevFbo = 0;
    glm::vec4 frustum[6];
    std::vector<Material> materials;
    std::vector<Batch> batches;
    std::unordered_map<uint64_t, int> batchIndex;
    std::vector<SkinnedCmd> skinned;
    std::vector<SpriteCmd> sprites;
    std::vector<PointLightData> points;
    std::vector<LineVertex> lines;
    std::vector<SpriteVertex> spriteVerts;
    std::vector<WaterParams> waters;
    std::vector<DecalData> decals;
    std::vector<InstanceData> scratch;
    GrassParams grassParams;
    bool hasGrass = false;
    Texture* terrainLayers[8] = {};
    bool showGrid = false, grid2D = false;
    RenderStats stats, lastStats;
    FrameUBO ubo_data;
    // volumetric clouds
    std::unique_ptr<Shader> cloudShader;
    std::unique_ptr<RenderTarget> cloudRT;
    uint32_t cloudNoise = 0, cloudMap = 0;
    glm::vec2 cloudDrift{0.0f};
    float cloudEvolve = 0.0f;
    float dynScale = 1.0f;   // dynamic resolution factor
    // interactive water: a wave simulation (256x256, 64 m) that follows the camera
    std::unique_ptr<Shader> rippleShader;
    std::unique_ptr<RenderTarget> ripple[2];
    int rippleCur = 0;
    glm::ivec2 rippleCell{0};   // texel of the area's corner (moves in whole texels)
    float rippleAcc = 0.0f;
    std::vector<glm::vec4> ripples;   // xz, radius, strength
    // path traced photo mode
    PathTraceSettings pt;
    std::unique_ptr<Shader> ptShader, ptResolve;
    std::unique_ptr<RenderTarget> ptAccum;
    int ptSamples = 0;
    bool ptActive = false, ptRebuild = true;
    glm::mat4 ptView{0.0f}, ptProj{0.0f};
    glm::vec3 ptBuildPos{0.0f};
    float ptTime = 0.0f;
    std::string ptStatus;
    std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
};
static RendererData* R = nullptr;
const std::string& PostShaderError() { static std::string none; return R ? R->customError : none; }

static glm::vec3 Lin(const glm::vec3& c) { return glm::pow(glm::max(c, glm::vec3(0.0f)), glm::vec3(2.2f)); }

static void BindFrame(Shader& s) {
    GLuint idx = glGetUniformBlockIndex(s.Id(), "Frame");
    if (idx != GL_INVALID_INDEX) glUniformBlockBinding(s.Id(), idx, 0);
}

static std::unique_ptr<Shader> Make(const std::string& vs, const std::string& fs, const char* name,
                                    const std::vector<std::string>& defs = {}, bool lighting = false) {
    std::string head = std::string(kFrameBlock) + kCommon;
    auto s = std::make_unique<Shader>(head + vs, head + (lighting ? kLighting : "") + fs, name, defs);
    BindFrame(*s);
    if (lighting) { s->Bind(); s->Set("uCloudMap", 13); }   // cloud shadows: weather map on unit 13
    return s;
}

static std::vector<std::string> Defines(int v) {
    std::vector<std::string> d;
    if (v & V_SKINNED) d.push_back("SKINNED");
    if (v & V_ALPHA) d.push_back("ALPHA_TEST");
    if (v & V_TRIPLANAR) d.push_back("TRIPLANAR");
    if (v & V_TERRAIN) d.push_back("TERRAIN");
    if (v & V_WIND) d.push_back("WIND");
    if (v & V_OUTLINE) d.push_back("OUTLINE");
    if (v & V_WEAR) d.push_back("WEAR");
    return d;
}

static Shader& MeshShader(int v) {
    auto& s = R->meshShaders[v];
    if (!s) {
        s = Make(kMeshVS, kMeshFS, "mesh", Defines(v), true);
        s->Bind();
        s->Set("uAlbedo", 0); s->Set("uNormalMap", 1); s->Set("uORM", 2); s->Set("uMoss", 3); s->Set("uMossNormal", 4); s->Set("uEmissiveMap", 15);
        s->Set("uShadow", 5); s->Set("uShadowRaw", 14);
        for (int i = 0; i < 4; ++i) {
            s->Set(("uLayerA[" + std::to_string(i) + "]").c_str(), 6 + i);
            s->Set(("uLayerN[" + std::to_string(i) + "]").c_str(), 10 + i);
        }
    }
    return *s;
}

static Shader& DepthShader(int v) {
    v &= (V_SKINNED | V_ALPHA | V_WIND | V_WEAR);
    auto& s = R->depthShaders[v];
    if (!s) { s = Make(kDepthVS, kDepthFS, "depth", Defines(v)); s->Bind(); s->Set("uAlbedo", 0); }
    return *s;
}

static int VariantOf(const Material& m, bool skinned) {
    int v = 0;
    if (skinned) v |= V_SKINNED;
    if (m.alphaCutoff > 0.0f) v |= V_ALPHA;
    if (m.triplanar) v |= V_TRIPLANAR;
    if (m.terrain) v |= V_TERRAIN;
    if (m.wind > 0.0f) v |= V_WIND;
    if (m.wear) v |= V_WEAR;
    return v;
}

// ============================================================= setup ========
void Renderer::Init(int shadowMapSize) {
    R = new RendererData();
    R->settings.shadowResolution = shadowMapSize;
    glGenBuffers(1, &R->ubo);
    glBindBuffer(GL_UNIFORM_BUFFER, R->ubo);
    glBufferData(GL_UNIFORM_BUFFER, sizeof(FrameUBO), nullptr, GL_DYNAMIC_DRAW);
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, R->ubo);

    R->sky = Make(kSkyVS, kSkyFS, "sky");
    R->grass = Make(kGrassVS, kGrassFS, "grass", {}, true);
    R->water = Make(std::string(kOceanCommon) + kWaterVS, std::string(kOceanCommon) + kWaterFS, "water", {}, true);
    R->decal = Make(kDecalVS, kDecalFS, "decal", {}, true);
    R->sprite = Make(kSpriteVS, kSpriteFS, "sprite");
    R->line = Make(kLineVS, kLineFS, "line");
    R->grid = Make(kGridVS, kGridFS, "grid");
    R->bloomDown = Make(kFullscreenVS, kBloomDownFS, "bloomDown");
    R->bloomUp = Make(kFullscreenVS, kBloomUpFS, "bloomUp");
    R->godRays = Make(kFullscreenVS, kGodRaysFS, "godRays");
    R->composite = Make(kFullscreenVS, kCompositeFS, "composite");
    R->stylePass = Make(kFullscreenVS, kCompositeFS, "stylePass", {"STACK_PASS"});
    R->grade = Make(kFullscreenVS, kGradeFS, "grade");
    R->final = Make(kFullscreenVS, kFinalFS, "final");
    R->ssao = Make(kFullscreenVS, kSsaoFS, "ssao");
    R->ssaoApply = Make(kFullscreenVS, kSsaoApplyFS, "ssaoApply");
    R->taa = Make(kFullscreenVS, kTaaFS, "taa");
    R->dofFocus = Make(kFullscreenVS, kDofFocusFS, "dofFocus");
    R->dofPrefilter = Make(kFullscreenVS, kDofPrefilterFS, "dofPrefilter");
    R->dofBokeh = Make(kFullscreenVS, kDofBokehFS, "dofBokeh");
    R->dofPost = Make(kFullscreenVS, kDofPostFS, "dofPost");
    R->dofCombine = Make(kFullscreenVS, kDofCombineFS, "dofCombine");
    R->motionBlur = Make(kFullscreenVS, kMotionBlurFS, "motionBlur");
    R->ssgi = Make(kFullscreenVS, std::string(kSsCommon) + kSsgiFS, "ssgi");
    R->ssBlur = Make(kFullscreenVS, std::string(kSsCommon) + kSsBlurFS, "ssBlur");
    R->ssLight = Make(kFullscreenVS, std::string(kSsCommon) + kSsLightFS, "ssLight");
    R->volumetric = Make(kFullscreenVS, std::string(kSsCommon) + kVolumetricFS, "volumetric", {}, true);
    R->volumetric->Bind(); R->volumetric->Set("uShadow", 5); R->volumetric->Set("uShadowRaw", 14); R->volumetric->Set("uDepth", 0);
    R->addTex = Make(kFullscreenVS, kCopyFS, "addTex");
    R->volRT = std::make_unique<RenderTarget>(16, 16, TextureFormat::RGBA16F, false);
    {   // dense grid for the ocean (vertices pulled toward the centre in the shader)
        const int n = 192;
        std::vector<Vertex> v;
        std::vector<uint32_t> idx;
        for (int z = 0; z <= n; ++z)
            for (int x = 0; x <= n; ++x) v.push_back({glm::vec3(x / (float)n - 0.5f, 0.0f, z / (float)n - 0.5f), glm::vec3(0, 1, 0), glm::vec2(0)});
        for (int z = 0; z < n; ++z)
            for (int x = 0; x < n; ++x) {
                uint32_t a = z * (n + 1) + x, b = a + 1, c = a + n + 1, d = c + 1;
                idx.insert(idx.end(), {a, c, b, b, c, d});
            }
        R->oceanMesh = std::make_unique<Mesh>(v, idx);
    }
    R->giA = std::make_unique<RenderTarget>(16, 16, TextureFormat::RGBA16F, false);
    R->giB = std::make_unique<RenderTarget>(16, 16, TextureFormat::RGBA16F, false);
    // ring kernels (1 + 7 + 14 + ...): 22, 43 and 71 samples
    for (int q = 0; q < 3; ++q) {
        int rings = 3 + q;
        for (int i = 0; i < rings; ++i) {
            int count = i == 0 ? 1 : i * 7;
            float r = (float)i / (rings - 1);
            for (int j = 0; j < count; ++j) {
                float a = glm::two_pi<float>() * j / count + i * 0.35f;
                R->dofKernel[q].push_back(glm::vec2(std::cos(a), std::sin(a)) * r);
            }
        }
    }
#ifdef EMBER_GLES
    R->timersOk = false;
#else
    R->timersOk = true;
#endif
    glGenQueries(3 * GP_Count, &R->queries[0][0]);
    if (glGetError() != GL_NO_ERROR) R->timersOk = false;
    R->ao = std::make_unique<RenderTarget>(16, 16, TextureFormat::RGBA8, false);
    for (auto& h : R->history) h = std::make_unique<RenderTarget>(16, 16, TextureFormat::RGBA16F, false);
    R->dofHalfA = std::make_unique<RenderTarget>(16, 16, TextureFormat::RGBA16F, false);
    R->dofHalfB = std::make_unique<RenderTarget>(16, 16, TextureFormat::RGBA16F, false);
    R->dofOut = std::make_unique<RenderTarget>(16, 16, TextureFormat::RGBA16F, false);
    R->mbOut = std::make_unique<RenderTarget>(16, 16, TextureFormat::RGBA16F, false);
    for (auto& f : R->focus) f = std::make_unique<RenderTarget>(1, 1, TextureFormat::RGBA16F, false);
    R->particleShader = Make(kParticleVS, kParticleFS, "particles", {}, true);
    R->particleShader->Bind();
    R->particleShader->Set("uTex", 0); R->particleShader->Set("uSceneDepth", 1); R->particleShader->Set("uShadow", 5); R->particleShader->Set("uShadowRaw", 14);
    glGenVertexArrays(1, &R->particleVao);
    glGenBuffers(1, &R->particleQuad);
    glGenBuffers(1, &R->particleInst);
    glBindVertexArray(R->particleVao);
    float quad[8] = {-0.5f, -0.5f, 0.5f, -0.5f, -0.5f, 0.5f, 0.5f, 0.5f};
    glBindBuffer(GL_ARRAY_BUFFER, R->particleQuad);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
    glBindBuffer(GL_ARRAY_BUFFER, R->particleInst);
    R->particleCap = 4096;
    glBufferData(GL_ARRAY_BUFFER, R->particleCap * sizeof(ParticleInstance), nullptr, GL_STREAM_DRAW);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(ParticleInstance), (void*)0); glVertexAttribDivisor(1, 1);
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(ParticleInstance), (void*)16); glVertexAttribDivisor(2, 1);
    glEnableVertexAttribArray(3); glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, sizeof(ParticleInstance), (void*)32); glVertexAttribDivisor(3, 1);
    glEnableVertexAttribArray(4); glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, sizeof(ParticleInstance), (void*)offsetof(ParticleInstance, velocity)); glVertexAttribDivisor(4, 1);
    glBindVertexArray(0);
    for (Shader* s : {R->grass.get(), R->water.get(), R->decal.get()}) { s->Bind(); s->Set("uShadow", 5); s->Set("uShadowRaw", 14); }
    R->grass->Bind(); R->grass->Set("uHeight", 0);
    R->water->Bind(); R->water->Set("uSceneColor", 0); R->water->Set("uSceneDepth", 1);
    R->decal->Bind(); R->decal->Set("uSceneDepth", 0); R->decal->Set("uDecal", 1); R->decal->Set("uDecalNormal", 2);
    R->sprite->Bind();
    for (int i = 0; i < 8; ++i) R->sprite->Set(("uTex[" + std::to_string(i) + "]").c_str(), i);
    MeshShader(0); MeshShader(V_TRIPLANAR); DepthShader(0);

    R->hdr = std::make_unique<RenderTarget>(16, 16, TextureFormat::RGBA16F, true);
    R->depthCopy = std::make_unique<RenderTarget>(16, 16, TextureFormat::RGBA8, true);
    R->colorCopy = std::make_unique<RenderTarget>(16, 16, TextureFormat::RGBA16F, false);
    R->rays = std::make_unique<RenderTarget>(16, 16, TextureFormat::RGBA16F, false);
    R->ldr = std::make_unique<RenderTarget>(16, 16, TextureFormat::RGBA8, false);
    R->ldr2 = std::make_unique<RenderTarget>(16, 16, TextureFormat::RGBA8, false);
    for (int i = 0; i < 6; ++i) R->bloom.push_back(std::make_unique<RenderTarget>(16, 16, TextureFormat::RGBA16F, false));
    glGenVertexArrays(1, &R->emptyVao);

    glGenVertexArrays(1, &R->spriteVao);
    glGenBuffers(1, &R->spriteVbo);
    glGenBuffers(1, &R->spriteIbo);
    glBindVertexArray(R->spriteVao);
    glBindBuffer(GL_ARRAY_BUFFER, R->spriteVbo);
    glBufferData(GL_ARRAY_BUFFER, kMaxSprites * 4 * sizeof(SpriteVertex), nullptr, GL_DYNAMIC_DRAW);
    std::vector<uint32_t> idx(kMaxSprites * 6);
    for (uint32_t i = 0; i < kMaxSprites; ++i) {
        uint32_t b = i * 4, q[6] = {b, b + 1, b + 2, b, b + 2, b + 3};
        std::copy(q, q + 6, idx.begin() + i * 6);
    }
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, R->spriteIbo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, idx.size() * 4, idx.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(SpriteVertex), (void*)offsetof(SpriteVertex, pos));
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(SpriteVertex), (void*)offsetof(SpriteVertex, color));
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(SpriteVertex), (void*)offsetof(SpriteVertex, uv));
    glEnableVertexAttribArray(3); glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, sizeof(SpriteVertex), (void*)offsetof(SpriteVertex, tex));

    glGenVertexArrays(1, &R->lineVao);
    glGenBuffers(1, &R->lineVbo);
    glBindVertexArray(R->lineVao);
    glBindBuffer(GL_ARRAY_BUFFER, R->lineVbo);
    glBufferData(GL_ARRAY_BUFFER, kMaxLines * sizeof(LineVertex), nullptr, GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(LineVertex), (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(LineVertex), (void*)offsetof(LineVertex, color));
    glBindVertexArray(0);

    R->planeMesh = Assets::GetMesh("Plane");
    R->cubeMesh = Assets::GetMesh("Cube");
    ApplySettings();
}

void Renderer::Shutdown() {
    if (!R) return;
    glDeleteBuffers(1, &R->ubo);
    glDeleteVertexArrays(1, &R->emptyVao);
    glDeleteVertexArrays(1, &R->spriteVao);
    glDeleteBuffers(1, &R->spriteVbo);
    glDeleteBuffers(1, &R->spriteIbo);
    glDeleteVertexArrays(1, &R->lineVao);
    glDeleteBuffers(1, &R->lineVbo);
    glDeleteVertexArrays(1, &R->particleVao);
    glDeleteBuffers(1, &R->particleQuad);
    glDeleteBuffers(1, &R->particleInst);
    if (R->timersOk) glDeleteQueries(3 * GP_Count, &R->queries[0][0]);
    pt::Shutdown();
    if (R->cloudNoise) glDeleteTextures(1, &R->cloudNoise);
    if (R->cloudMap) glDeleteTextures(1, &R->cloudMap);
    delete R;
    R = nullptr;
}

GraphicsSettings& Renderer::Settings() { static GraphicsSettings fallback; return R ? R->settings : fallback; }
PathTraceSettings& Renderer::PathTracing() { static PathTraceSettings fallback; return R ? R->pt : fallback; }
int Renderer::PathTraceSamples() { return R && R->ptActive ? R->ptSamples : 0; }
void Renderer::ResetPathTrace() { if (R) { R->ptRebuild = true; R->ptSamples = 0; } }
const std::string& Renderer::PathTraceStatus() { static std::string none; return R ? R->ptStatus : none; }

void Renderer::ApplySettings() {
    auto& s = R->settings;
    s.shadowCascades = glm::clamp(s.shadowCascades, 1, 4);
    s.renderScale = glm::clamp(s.renderScale, 0.25f, 2.0f);
    s.aoQuality = glm::clamp(s.aoQuality, 0, 3);
    s.dofQuality = glm::clamp(s.dofQuality, 0, 2);
    s.ptBounces = glm::clamp(s.ptBounces, 1, 8);
    s.ptMaxSamples = glm::clamp(s.ptMaxSamples, 16, 16384);
    R->pt.bounces = s.ptBounces;
    R->pt.maxSamples = s.ptMaxSamples;
    int atlas = std::clamp(s.shadowResolution, 256, 4096) * 2;
    if (!R->shadow || R->shadow->Size() != atlas) { R->shadow = std::make_unique<ShadowMap>(atlas); R->shadowValid = false; }
    static int lastAniso = -1;
    if (s.anisotropy != lastAniso) { Texture::SetAnisotropy(s.anisotropy); lastAniso = s.anisotropy; }
    Texture::SetQuality(s.textureQuality);
}

// ------------------------------------------------------------ GPU timers ----
#ifndef GL_TIME_ELAPSED   // OpenGL ES: no GPU timers (timersOk stays off)
#define GL_TIME_ELAPSED 0x88BF
#define glGetQueryObjectui64v(q, n, v) (*(v) = 0)
#endif
static void PassBegin(int p) {
    if (!R->timersOk) return;
    if (R->activePass >= 0) { glEndQuery(GL_TIME_ELAPSED); }
    int f = R->queryFrame % 3;
    glBeginQuery(GL_TIME_ELAPSED, R->queries[f][p]);
    R->queryUsed[f][p] = true;
    R->activePass = p;
}
static void PassEnd() {
    if (!R->timersOk || R->activePass < 0) return;
    glEndQuery(GL_TIME_ELAPSED);
    R->activePass = -1;
}
// Reads the slot written three frames ago, then frees it for this frame.
static void CollectTimers() {
    if (!R->timersOk) return;
    int f = R->queryFrame % 3;
    for (int p = 0; p < GP_Count; ++p) {
        float ms = 0.0f;
        if (R->queryUsed[f][p]) {
            GLuint64 ns = 0;
            glGetQueryObjectui64v(R->queries[f][p], GL_QUERY_RESULT, &ns);
            ms = (float)(ns / 1.0e6);
            R->queryUsed[f][p] = false;
        }
        R->gpuMs[p] = R->gpuMs[p] * 0.9f + ms * 0.1f;
    }
}

float Renderer::Time() {
    static auto fallback = std::chrono::steady_clock::now();
    return std::chrono::duration<float>(std::chrono::steady_clock::now() - (R ? R->start : fallback)).count();
}
void Renderer::RefreshLampShadows(int frames) { g_lampRefresh = std::max(g_lampRefresh, frames); }
const RenderStats& Renderer::LastStats() { return R->lastStats; }

// ============================================================ culling =======
static void ExtractFrustum(const glm::mat4& m, glm::vec4* p) {
    for (int i = 0; i < 4; ++i) {
        p[0][i] = m[i][3] + m[i][0]; p[1][i] = m[i][3] - m[i][0];
        p[2][i] = m[i][3] + m[i][1]; p[3][i] = m[i][3] - m[i][1];
        p[4][i] = m[i][3] + m[i][2]; p[5][i] = m[i][3] - m[i][2];
    }
    for (int i = 0; i < 6; ++i) p[i] /= glm::length(glm::vec3(p[i]));
}
bool Renderer::SphereVisible(const glm::vec3& c, float r) {
    for (int i = 0; i < 6; ++i) if (glm::dot(glm::vec3(R->frustum[i]), c) + R->frustum[i].w < -r) return false;
    return true;
}
bool Renderer::BoxVisible(const glm::vec3& mn, const glm::vec3& mx) {
    for (int i = 0; i < 6; ++i) {
        glm::vec3 n(R->frustum[i]);
        glm::vec3 p(n.x >= 0 ? mx.x : mn.x, n.y >= 0 ? mx.y : mn.y, n.z >= 0 ? mx.z : mn.z);
        if (glm::dot(n, p) + R->frustum[i].w < 0) return false;
    }
    return true;
}

// ========================================================== submission ======
void Renderer::BeginScene(const RenderCamera& cam, const Environment& env, int w, int h) {
    Texture::Pump();   // pictures that finished loading since the last frame
    R->cam = cam;
    R->env = env;
    R->outW = std::max(w, 1);
    R->outH = std::max(h, 1);
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &R->prevFbo);
    R->materials.clear();
    R->batches.clear();
    R->batchIndex.clear();
    R->skinned.clear();
    R->sprites.clear();
    R->points.clear();
    R->lines.clear();
    R->waters.clear();
    R->decals.clear();
    R->hasGrass = false;
    R->benders.clear();
    R->particles.clear();
    R->stats = {};
    ExtractFrustum(cam.projection * cam.view, R->frustum);
}

static int MaterialIndex(const Material& m) {
    for (size_t i = 0; i < R->materials.size(); ++i) if (R->materials[i] == m) return (int)i;
    R->materials.push_back(m);
    return (int)R->materials.size() - 1;
}

static Batch& GetBatch(const Mesh* mesh, const Material& m, bool shadows) {
    int mi = MaterialIndex(m);
    uint64_t key = ((uint64_t)(uintptr_t)mesh << 16) ^ ((uint64_t)mi << 1) ^ (shadows ? 1 : 0);
    auto it = R->batchIndex.find(key);
    if (it != R->batchIndex.end()) {
        Batch& b = R->batches[it->second];
        if (b.mesh == mesh && b.material == mi && b.shadows == shadows) return b;
    }
    R->batches.push_back({mesh, mi, shadows, {}, {}});
    R->batchIndex[key] = (int)R->batches.size() - 1;
    return R->batches.back();
}

static glm::vec4 WorldSphere(const Mesh* mesh, const glm::mat4& t) {
    glm::vec3 c = glm::vec3(t * glm::vec4((mesh->boundsMin + mesh->boundsMax) * 0.5f, 1.0f));
    float s = std::max(glm::length(glm::vec3(t[0])), std::max(glm::length(glm::vec3(t[1])), glm::length(glm::vec3(t[2]))));
    return glm::vec4(c, std::max(mesh->boundsRadius * s, 0.01f));
}

void Renderer::SubmitMesh(const Mesh* mesh, const glm::mat4& t, const Material& m, bool shadows, const glm::vec4& tint) {
    if (!mesh) return;
    glm::vec4 sph = WorldSphere(mesh, t);
    float distCam = glm::length(glm::vec3(sph) - R->cam.position) - sph.w;
    if (distCam > R->settings.drawDistance) { R->stats.culled++; return; }
    bool visible = SphereVisible(glm::vec3(sph), sph.w);
    bool shadowRelevant = shadows && !m.unlit && distCam < R->env.shadowDistance * R->settings.shadowDistance;
    if (!visible && !shadowRelevant) { R->stats.culled++; return; }
    if (!visible) R->stats.culled++;
    GetBatch(mesh, m, shadows && !m.unlit).singles.push_back({{t, tint}, visible ? sph : glm::vec4(glm::vec3(sph), -sph.w)});
}

void Renderer::SubmitInstances(const Mesh* mesh, const Material& m, const InstanceData* inst, int count, bool shadows,
                               const glm::vec3& mn, const glm::vec3& mx) {
    if (!mesh || count <= 0) return;
    GetBatch(mesh, m, shadows).groups.push_back({inst, count, mn, mx});
}

void Renderer::SubmitSkinned(const Mesh* mesh, const glm::mat4& t, const Material& m, const std::vector<glm::mat4>& bones, bool shadows) {
    if (!mesh) return;
    glm::vec4 sph = WorldSphere(mesh, t);
    sph.w = sph.w * 2.0f + 1.0f;   // animated poses may leave the bind-pose bounds
    R->skinned.push_back({mesh, MaterialIndex(m), t, bones, shadows, sph});
}

void Renderer::SubmitSprite(const glm::mat4& t, const glm::vec4& color, Texture* tex, int order, bool flipX, glm::vec4 uv) {
    float depth = glm::length(glm::vec3(t[3]) - R->cam.position);
    R->sprites.push_back({t, color, tex ? tex : Assets::White(), order, depth, flipX, uv});
}
void Renderer::SubmitPointLight(const PointLightData& l) {
    glm::vec3 c = l.position;
    if (glm::distance(c, R->cam.position) - l.range > R->settings.drawDistance * 0.5f) return;
    if (!SphereVisible(c, l.range)) return;
    R->points.push_back(l);
}
void Renderer::SubmitWater(const WaterParams& w) { R->waters.push_back(w); }
void Renderer::SubmitDecal(const DecalData& d) {
    glm::vec3 c(d.transform[3]);
    float r = glm::length(glm::vec3(d.transform * glm::vec4(0.5f, 0.5f, 0.5f, 0.0f)));
    if (SphereVisible(c, r) && glm::length(c - R->cam.position) < R->settings.drawDistance * 0.5f) R->decals.push_back(d);
}
void Renderer::SubmitParticles(Texture* tex, bool additive, bool lit, const ParticleInstance* p, int count) {
    if (count <= 0) return;
    glm::vec3 c(p[0].posSize);
    R->particles.push_back({tex ? tex : Assets::White(), additive, lit, p, count, glm::length(c - R->cam.position)});
}

void Renderer::AddGrassBender(const GrassBender& b) { if (R->benders.size() < 16) R->benders.push_back(b); }
void Renderer::AddWaterRipple(const glm::vec3& p, float radius, float strength) {
    if (R->ripples.size() < 32) R->ripples.push_back(glm::vec4(p.x, p.z, radius, strength));
}
void Renderer::SetGrass(const GrassParams* g) { R->hasGrass = g != nullptr; if (g) R->grassParams = *g; }
void Renderer::SetTerrainTextures(Texture* const layers[8]) { for (int i = 0; i < 8; ++i) R->terrainLayers[i] = layers[i]; }

void Renderer::DrawLine(const glm::vec3& a, const glm::vec3& b, const glm::vec4& c) {
    if (R->lines.size() + 2 > (size_t)kMaxLines) return;
    R->lines.push_back({a, c});
    R->lines.push_back({b, c});
}
void Renderer::DrawWireBox(const glm::mat4& t, const glm::vec3& he, const glm::vec4& c) {
    glm::vec3 p[8];
    for (int i = 0; i < 8; ++i)
        p[i] = glm::vec3(t * glm::vec4((i & 1 ? 1 : -1) * he.x, (i & 2 ? 1 : -1) * he.y, (i & 4 ? 1 : -1) * he.z, 1.0f));
    const int e[12][2] = {{0,1},{2,3},{4,5},{6,7},{0,2},{1,3},{4,6},{5,7},{0,4},{1,5},{2,6},{3,7}};
    for (auto& k : e) DrawLine(p[k[0]], p[k[1]], c);
}
void Renderer::DrawWireSphere(const glm::vec3& center, float r, const glm::vec4& c) {
    const int seg = 32;
    for (int axis = 0; axis < 3; ++axis)
        for (int i = 0; i < seg; ++i) {
            auto pt = [&](float a) {
                glm::vec2 q(std::cos(a) * r, std::sin(a) * r);
                if (axis == 0) return center + glm::vec3(q.x, q.y, 0);
                if (axis == 1) return center + glm::vec3(q.x, 0, q.y);
                return center + glm::vec3(0, q.x, q.y);
            };
            DrawLine(pt(glm::two_pi<float>() * i / seg), pt(glm::two_pi<float>() * (i + 1) / seg), c);
        }
}
void Renderer::SetGrid(bool enabled, bool plane2D) { R->showGrid = enabled; R->grid2D = plane2D; }

// ============================================================ drawing =======
static void BindWear(Shader& s, const Material& m, bool shade) {
    const ObjectWear& w = *m.wear;
    int dents = std::min((int)w.dents.size(), ObjectWear::kDents);
    s.Set("uDentCount", dents);
    if (dents) { s.SetArray("uDent", w.dents.data(), dents); s.SetArray("uPush", w.push.data(), dents); }
    s.Set("uCrush", w.crush);
    s.Set("uWearLo", w.lo);
    s.Set("uWearHi", w.hi);
    if (!shade) return;
    int marks = std::min((int)w.marks.size(), ObjectWear::kMarks), labels = w.labelTexture ? std::min((int)w.labels.size(), ObjectWear::kLabels) : 0;
    s.Set("uMarkCount", marks);
    if (marks) { s.SetArray("uMark", w.marks.data(), marks); s.SetArray("uMarkInfo", w.markInfo.data(), marks); }
    int tapes = std::min((int)w.tapeA.size(), ObjectWear::kTapes);
    s.Set("uTapeCount", tapes);
    s.Set("uBurnt", w.burnt);
    s.Set("uSoaked", w.soaked);
    if (tapes) { s.SetArray("uTapeA", w.tapeA.data(), tapes); s.SetArray("uTapeB", w.tapeB.data(), tapes); s.SetArray("uTapeN", w.tapeN.data(), tapes); }
    s.Set("uLabelCount", labels);
    if (labels) { s.SetArray("uLabel", w.labels.data(), labels); s.SetArray("uLabelSize", w.labelSize.data(), labels); w.labelTexture->Bind(6); s.Set("uLabelTex", 6); }
}

static void BindMaterial(Shader& s, const Material& m) {
    if (m.wear) BindWear(s, m, true);
    (m.albedo ? m.albedo : Assets::White())->Bind(0);
    (m.normal ? m.normal : Assets::FlatNormal())->Bind(1);
    (m.orm ? m.orm : Assets::White())->Bind(2);
    (m.emissiveMap ? m.emissiveMap : Assets::White())->Bind(15);
    s.Set("uColor", m.color);
    s.Set("uTiling", m.tiling);
    s.Set("uUVOffset", m.uvOffset);
    s.Set("uMetallic", m.metallic);
    s.Set("uRoughness", m.roughness);
    s.Set("uNormalStrength", m.normalStrength);
    s.Set("uEmissive", m.emissive);
    s.Set("uAlphaCutoff", m.alphaCutoff);
    s.Set("uBlend", m.blend ? 1.0f : 0.0f);
    s.Set("uMossAmount", m.moss);
    s.Set("uTranslucency", m.translucency * R->settings.foliageTranslucency);
    s.Set("uTriScale", m.triplanarScale);
    s.Set("uWind", m.wind);
    s.Set("uHasNormal", m.normal ? 1 : 0);
    s.Set("uHasORM", m.orm ? 1 : 0);
    s.Set("uUnlit", m.unlit ? 1 : 0);
    s.Set("uDoubleSided", m.doubleSided ? 1 : 0);
    s.Set("uNightGlow", m.nightGlow ? 1 : 0);
    s.Set("uCutAbove", m.cutAbove);
    s.Set("uToon", m.toon);
    s.Set("uRim", m.rim);
    s.Set("uRimColor", m.rimColor);
    s.Set("uOutlineColor", m.outlineColor);
    if (m.terrain) { s.Set("uSeaLevel", m.seaLevel); s.Set("uSnowHeight", m.snowHeight); s.Set("uTerrainCut", m.terrainCut); }
}

static void DepthMaterial(Shader& s, const Material& m) {
    if (m.wear) BindWear(s, m, false);
    (m.albedo ? m.albedo : Assets::White())->Bind(0);
    s.Set("uAlphaCutoff", m.alphaCutoff);
    s.Set("uTiling", m.tiling);
    s.Set("uUVOffset", m.uvOffset);
    s.Set("uWind", m.wind);
}

// Collects the instances of a batch that pass the tests into R->scratch.
template <typename SphereTest, typename BoxTest>
static int Gather(const Batch& b, bool mainPass, SphereTest sphereTest, BoxTest boxTest) {
    R->scratch.clear();
    for (auto& s : b.singles) {
        if (mainPass) { if (s.sphere.w > 0) R->scratch.push_back(s.inst); }
        else if (sphereTest(glm::vec3(s.sphere), std::abs(s.sphere.w))) R->scratch.push_back(s.inst);
    }
    for (auto& g : b.groups)
        if (boxTest(g.bmin, g.bmax)) R->scratch.insert(R->scratch.end(), g.data, g.data + g.count);
    return (int)R->scratch.size();
}

static void SetupCascades(FrameUBO& u, glm::mat4* lightVP, int& count) {
    auto& cam = R->cam;
    count = R->settings.shadowCascades;
    glm::vec3 L = glm::normalize(R->env.sunDirection);
    float n = std::max(cam.nearClip, 0.05f), f = std::min(R->env.shadowDistance * R->settings.shadowDistance, cam.farClip);
    float splits[5];
    splits[0] = n;
    for (int i = 1; i <= count; ++i) {
        float p = (float)i / count;
        float logS = n * std::pow(f / n, p), uniS = n + (f - n) * p;
        splits[i] = glm::mix(uniS, logS, 0.75f);
    }
    glm::mat4 invView = glm::inverse(cam.view);
    float tanY = 1.0f / cam.projection[1][1], tanX = 1.0f / cam.projection[0][0];
    int res = R->shadow->Size() / 2;
    glm::vec3 up = std::abs(L.y) > 0.99f ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0);
    glm::mat4 lightView = glm::lookAt(glm::vec3(0), L, up);
    u.cascadeSplits = glm::vec4(1e9f);
    for (int i = 0; i < 4; ++i) {
        if (i >= count) { u.cascadeMat[i] = glm::mat4(1); continue; }
        float d0 = splits[i], d1 = splits[i + 1];
        glm::vec3 corners[8];
        int k = 0;
        for (float d : {d0, d1})
            for (int sx = -1; sx <= 1; sx += 2)
                for (int sy = -1; sy <= 1; sy += 2)
                    corners[k++] = glm::vec3(invView * glm::vec4(sx * d * tanX, sy * d * tanY, -d, 1.0f));
        glm::vec3 center(0);
        for (auto& c : corners) center += c;
        center /= 8.0f;
        float radius = 0;
        for (auto& c : corners) radius = std::max(radius, glm::length(c - center));
        radius = std::ceil(radius * 16.0f) / 16.0f;
        float texel = radius * 2.0f / res;
        glm::vec3 lc = glm::vec3(lightView * glm::vec4(center, 1.0f));
        lc.x = std::floor(lc.x / texel) * texel;
        lc.y = std::floor(lc.y / texel) * texel;
        glm::mat4 proj = glm::ortho(lc.x - radius, lc.x + radius, lc.y - radius, lc.y + radius, -lc.z - radius - 120.0f, -lc.z + radius + 10.0f);
        lightVP[i] = proj * lightView;
        u.cascadeMat[i] = lightVP[i];
        u.cascadeSplits[i] = d1;
        u.cascadeTexel[i] = texel;
    }
}

static void DrawFullscreen() {
    glBindVertexArray(R->emptyVao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

static void FlushSprites(std::vector<Texture*>& slots) {
    if (R->spriteVerts.empty()) return;
    glBindBuffer(GL_ARRAY_BUFFER, R->spriteVbo);
    glBufferSubData(GL_ARRAY_BUFFER, 0, R->spriteVerts.size() * sizeof(SpriteVertex), R->spriteVerts.data());
    for (size_t i = 0; i < slots.size(); ++i) slots[i]->Bind((int)i);
    glBindVertexArray(R->spriteVao);
    glDrawElements(GL_TRIANGLES, (GLsizei)(R->spriteVerts.size() / 4 * 6), GL_UNSIGNED_INT, nullptr);
    Stats().drawCalls++;
    Stats().triangles += (uint32_t)(R->spriteVerts.size() / 2);
    R->spriteVerts.clear();
    slots.clear();
}

static void DrawGrass() {
    auto& g = R->grassParams;
    auto& s = R->settings;
    if (!R->hasGrass || s.grassDensity <= 0.01f || !g.heightTexture || R->cam.orthographic) return;
    Shader& sh = *R->grass;
    sh.Bind();
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, g.heightTexture);
    sh.Set("uHeightOrigin", g.heightOrigin);
    sh.Set("uHeightSize", g.heightSize);
    sh.Set("uColorBase", Lin(g.colorBase));
    sh.Set("uColorTip", Lin(g.colorTip));
    sh.Set("uBladeH", g.bladeHeight);
    sh.Set("uGrassTransl", 0.45f * s.foliageTranslucency);
    glm::vec4 bend[16];
    for (size_t i = 0; i < 16; ++i) bend[i] = i < R->benders.size() ? glm::vec4(R->benders[i].position, R->benders[i].radius) : glm::vec4(0, -1e6f, 0, 0);
    sh.SetArray("uBenders", bend, 16);
    glDisable(GL_CULL_FACE);
    glBindVertexArray(R->emptyVao);
    float baseSpacing = 0.085f / std::sqrt(s.grassDensity);
    float maxDist = std::min(s.grassDistance, g.heightSize * 0.5f - 2.0f);
    float rings[3][3] = {{baseSpacing, 0.0f, maxDist * 0.35f}, {baseSpacing * 1.8f, maxDist * 0.35f, maxDist * 0.7f},
                         {baseSpacing * 3.2f, maxDist * 0.7f, maxDist}};
    for (auto& r : rings) {
        int n = (int)std::ceil(r[2] * 2.0f / r[0]) + 2;
        n = std::min(n, 2000);
        sh.Set("uSpacing", r[0]);
        sh.Set("uInner", r[1]);
        sh.Set("uOuter", r[2]);
        sh.Set("uGridN", n);
        sh.Set("uRingSoft", &r == &rings[0] ? 1.0f : 0.0f);
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 7, n * n);
        Stats().drawCalls++;
        Stats().triangles += (uint32_t)(n * n * 5 * 0.6f);
    }
    glEnable(GL_CULL_FACE);
}

// Captures this frame's draw lists into the ray tracing scene (photo mode).
static void BuildPathTraceScene() {
    pt::FrameIn in;
    in.materials = &R->materials;
    in.night = R->env.night;
    in.camPos = R->cam.position;
    in.radius = R->pt.radius;
    for (auto& b : R->batches) {
        for (auto& sg : b.singles) in.instances.push_back({b.mesh, b.material, sg.inst.model, sg.inst.tint});
        for (auto& g : b.groups)
            for (int i = 0; i < g.count; ++i) in.instances.push_back({b.mesh, b.material, g.data[i].model, g.data[i].tint});
    }
    for (auto& sk : R->skinned) in.skinned.push_back({sk.mesh, sk.material, sk.model, &sk.bones});
    for (auto& l : R->points) in.lights.push_back({l.position, l.range, Lin(l.color) * l.intensity});
    glm::vec3 terrain[4];
    for (int i = 0; i < 4; ++i) terrain[i] = R->terrainLayers[i] ? Lin(glm::vec3(R->terrainLayers[i]->Average())) : glm::vec3(0.2f);
    pt::SetTerrainColors(terrain);
    pt::BuildStats st;
    R->ptActive = pt::Build(in, st);
    char buf[160];
    if (R->ptActive)
        std::snprintf(buf, sizeof(buf), "%.2f M triangles, %zu objects, %zu lights (%.0f ms)", st.triangles / 1e6, st.instances, st.lights, st.ms);
    else
        std::snprintf(buf, sizeof(buf), "nothing to trace");
    R->ptStatus = buf;
    EMBER_INFO("Path tracer: %s", buf);
    R->ptBuildPos = R->cam.position;
    R->ptRebuild = false;
}

void Renderer::EndScene() {
    auto& env = R->env;
    auto& cam = R->cam;
    auto& set = R->settings;
    // Path traced photo mode: restart the image when the camera moves, rebuild the scene when asked
    bool pt = R->pt.enabled && !cam.orthographic;
#ifdef EMBER_GLES
    if (pt) { R->ptStatus = "not available on phones"; pt = false; }   // it needs texture buffers and a strong GPU
#endif
    if (pt) {
        if (!R->ptShader) {
            R->ptShader = Make(kFullscreenVS, kPathTraceFS, "pathtrace", {}, true);
            R->ptResolve = Make(kFullscreenVS, kPathResolveFS, "pathresolve");
            R->ptAccum = std::make_unique<RenderTarget>(16, 16, TextureFormat::RGBA32F, false);
            if (!R->ptShader->Valid()) { R->ptStatus = "this GPU could not compile the path tracer"; R->pt.enabled = false; pt = false; }
        }
    }
    if (pt) {
        bool moved = cam.view != R->ptView || cam.projection != R->ptProj;
        if (R->ptRebuild || !R->ptActive || glm::distance(cam.position, R->ptBuildPos) > R->pt.radius * 0.25f) BuildPathTraceScene();
        if (moved) { R->ptSamples = 0; R->ptView = cam.view; R->ptProj = cam.projection; R->ptTime = Time(); }
        pt = R->ptActive;
    } else if (R->ptActive) {
        R->ptActive = false;
        R->ptSamples = 0;
        R->ptRebuild = true;
    }
    float scale = cam.orthographic || pt ? 1.0f : set.renderScale;
    {   // dynamic resolution: steer the render scale toward the FPS target
        static float lastT = 0.0f, smoothDt = 1.0f / 60.0f;
        float t = Time(), dtf = glm::clamp(t - lastT, 0.0005f, 0.25f);
        lastT = t;
        smoothDt = glm::mix(smoothDt, dtf, 0.08f);
        if (set.dynamicResolution && !pt && !cam.orthographic) {
            float fps = 1.0f / smoothDt, target = (float)std::max(set.dynamicTarget, 20);
            if (fps < target * 0.93f) R->dynScale -= 0.01f;
            else if (fps > target * 1.12f) R->dynScale += 0.004f;
            R->dynScale = glm::clamp(R->dynScale, 0.5f, 1.0f);
            scale *= R->dynScale;
        } else R->dynScale = 1.0f;
    }
    R->inW = std::max(1, (int)(R->outW * scale));
    R->inH = std::max(1, (int)(R->outH * scale));
    for (auto* rt : {R->hdr.get(), R->depthCopy.get(), R->colorCopy.get(), R->ldr.get()}) rt->Resize(R->inW, R->inH);
    GLint prevViewport[4];
    glGetIntegerv(GL_VIEWPORT, prevViewport);

    // ---- frame uniforms ----------------------------------------------------
    CollectTimers();
    glm::mat4 prevVP = R->prevViewProj;
    float now = pt ? R->ptTime : Time();   // photo mode: wind, waves and clouds hold still
    float frameDt = pt ? 0.0f : glm::clamp(now - R->lastTime, 0.0f, 0.25f);
    R->lastTime = now;
    FrameUBO& u = R->ubo_data;
    bool taa = set.taa && !cam.orthographic && !pt;
    glm::mat4 proj = cam.projection;
    glm::vec2 jitter(0.0f);
    if (taa || pt) {   // photo mode: every sample looks through a different point of the pixel (anti-aliasing)
        auto halton = [](uint32_t i, uint32_t b) { float f = 1.0f, r = 0.0f; while (i > 0) { f /= b; r += f * (i % b); i /= b; } return r; };
        uint32_t k = pt ? (uint32_t)(R->ptSamples % 64) + 1 : (R->frameIndex % 8) + 1;
        jitter = glm::vec2(halton(k, 2) - 0.5f, halton(k, 3) - 0.5f);   // in input pixels
        proj[2][0] += jitter.x * 2.0f / R->inW;
        proj[2][1] += jitter.y * 2.0f / R->inH;
    }
    R->frameIndex++;
    glm::mat4 unjitteredVP = cam.projection * cam.view;
    u.view = cam.view;
    u.proj = proj;
    u.viewProj = proj * cam.view;
    u.invViewProj = glm::inverse(u.viewProj);
    glm::vec3 sunDir = glm::normalize(glm::length(env.sunDirection) > 0 ? env.sunDirection : glm::vec3(0, -1, 0));
    bool doShadows = env.shadows && set.shadows && env.sunIntensity > 0.0f && !cam.orthographic && !pt &&
                     (!R->batches.empty() || !R->skinned.empty());
    glm::mat4 lightVP[4];
    int cascades = 0;
    bool updateCascade[4] = {true, true, true, true};
    if (doShadows) {
        SetupCascades(u, lightVP, cascades);
        bool invalid = !R->shadowValid || R->shadowRes != R->shadow->Size() || R->shadowCount != cascades || !set.shadowCache ||
                       cam.cut || glm::dot(sunDir, R->shadowSun) < 0.99999f;
        glm::vec3 fwd = -glm::vec3(glm::inverse(cam.view)[2]);
        for (int c = 0; c < cascades; ++c) {
            bool due = c < 2 || (c == 2 && R->frameIndex % 2 == 0) || (c == 3 && R->frameIndex % 4 == 1);
            bool moved = glm::dot(fwd, R->shadowCamFwd[c]) < 0.9986f || glm::distance(cam.position, R->shadowCamPos[c]) > 1.5f * (c + 1);
            updateCascade[c] = invalid || due || moved;
            if (updateCascade[c]) {
                R->shadowVP[c] = lightVP[c]; R->shadowTexel[c] = u.cascadeTexel[c];
                R->shadowCamFwd[c] = fwd; R->shadowCamPos[c] = cam.position;
            } else {
                lightVP[c] = R->shadowVP[c];
                u.cascadeMat[c] = lightVP[c];
                u.cascadeTexel[c] = R->shadowTexel[c];
            }
        }
        R->shadowValid = true; R->shadowRes = R->shadow->Size(); R->shadowCount = cascades; R->shadowSun = sunDir;
    } else {
        R->shadowValid = false;
    }
    // keep the 32 lights that matter most (close and strong)
    {
        auto score = [&](const PointLightData& l) { return glm::distance(l.position, cam.position) / std::max(l.range * std::sqrt(l.intensity), 0.01f); };
        std::sort(R->points.begin(), R->points.end(), [&](const PointLightData& a, const PointLightData& b) { return score(a) < score(b); });
        if (R->points.size() > (size_t)kLights) R->points.resize(kLights);
    }
    // indoors (no sun): the closest lamps with a cone share the shadow atlas, 4 or 16 tiles (4.1, 4.2)
    int lampTile[kLights] = {};
    std::vector<int> lampDraw;        // the tiles in use in this frame
    glm::mat4 lampVP[kLampTiles];
    uint64_t lampKey[kLampTiles] = {};
    if (!doShadows && env.shadows && set.shadows && !cam.orthographic && !pt && (!R->batches.empty() || !R->skinned.empty())) {
        std::vector<int> want;
        for (size_t i = 0; i < R->points.size() && want.size() < (size_t)kLampTiles; ++i)
            if (R->points[i].shadows && R->points[i].cone > 0.0f) want.push_back((int)i);
        int grid = want.size() > 4 ? 4 : 2;
        if (grid != R->lampGrid || R->shadow->Size() != R->lampAtlas) { for (auto& t : R->lampTiles) t = {}; R->lampGrid = grid; R->lampAtlas = R->shadow->Size(); }
        auto idOf = [&](int i) { return R->points[i].id ? R->points[i].id : 0x80000000u + (uint32_t)i; };
        for (auto& t : R->lampTiles) t.used = 0;
        std::vector<int> late;        // a lamp keeps its tile while it can: what does not move is not drawn again
        for (int i : want) {
            bool kept = false;
            for (int t = 0; t < grid * grid && !kept; ++t) if (R->lampTiles[t].id == idOf(i) && !R->lampTiles[t].used) { R->lampTiles[t].used = 1; lampTile[i] = t + 1; kept = true; }
            if (!kept) late.push_back(i);
        }
        for (int i : late)
            for (int t = 0; t < grid * grid; ++t) if (!R->lampTiles[t].used) { R->lampTiles[t] = {idOf(i), 0, 1}; lampTile[i] = t + 1; break; }
        for (int i : want) {
            int t = lampTile[i] - 1;
            if (t < 0) continue;
            auto& l = R->points[i];
            glm::vec3 up = std::abs(l.direction.y) > 0.95f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0);
            float angle = glm::radians(std::min(l.cone + 4.0f, 150.0f)), nearZ = 0.08f, farZ = std::max(l.range, 0.5f);
            lampVP[t] = glm::perspective(angle, 1.0f, nearZ, farZ) * glm::lookAt(l.position, l.position + l.direction, up);
            u.lampMat[t] = lampVP[t];
            u.lampInfo[t] = glm::vec4(nearZ, farZ, std::tan(angle * 0.5f), std::max(l.size, 0.01f));
            u.lampRect[t] = glm::vec4((float)(t % grid) / grid, (float)(t / grid) / grid, 1.0f / grid, 1.0f / R->shadow->Size());
            lampKey[t] = 1469598103934665603ull;
            lampDraw.push_back(t);
        }
    }
    int lamps = (int)lampDraw.size();
    R->lampShadowsValid = !doShadows && lamps > 0;
    if (!R->lampShadowsValid) for (auto& t : R->lampTiles) t.hash = 0;      // the sun has drawn over them
    const bool lampsAgain = g_lampRefresh > 0;
    if (g_lampRefresh > 0) --g_lampRefresh;
    u.camPos = glm::vec4(cam.position, Time());
    u.sunDir = glm::vec4(sunDir, doShadows ? 1.0f : 0.0f);
    u.sunColor = glm::vec4(Lin(env.sunColor) * env.sunIntensity * 3.0f, (float)cascades);
    u.skyTop = glm::vec4(Lin(env.skyTop), env.ambientIntensity);
    u.skyHorizon = glm::vec4(Lin(env.skyHorizon), env.fogDensity);
    u.ambient = glm::vec4(Lin(env.ambient), env.fogHeightFalloff);
    u.fogColor = glm::vec4(Lin(env.fogColor), env.windStrength);
    u.screen = glm::vec4(R->inW, R->inH, 1.0f / R->inW, 1.0f / R->inH);
    u.shadowParams = glm::vec4(1.0f / R->shadow->Size(), !set.softShadows ? 0.0f : set.preset < 2 ? 1.0f : set.taa ? 3.0f : 2.0f, (float)R->points.size(), env.clouds ? std::max(env.cloudCover, 0.01f) : 0.0f);
    {
        glm::vec2 wd = glm::length(env.windDirection) > 1e-4f ? glm::normalize(env.windDirection) : glm::vec2(1.0f, 0.0f);
        u.wind = glm::vec4(wd, env.windStrength, now);
        u.weather = glm::vec4(env.wetness, env.snow, env.lightning, env.night);
        u.sky = glm::vec4(env.cloudCover, env.underwater, env.rain, 0.0f);
        // volumetric clouds: the wind pushes the weather map (accumulated, so time never loses precision)
        bool volClouds = env.clouds && env.drawSky && set.cloudQuality > 0 && !cam.orthographic;
        if (volClouds && !R->cloudShader) {
            R->cloudShader = Make(kSkyVS, kCloudsFS, "clouds");
            R->cloudShader->Bind();
            R->cloudShader->Set("uCloudNoise", 12);
            R->cloudShader->Set("uCloudMap", 13);
            R->cloudNoise = clouds::CreateShapeNoise(64);
            R->cloudMap = clouds::CreateWeatherMap(256);
            R->cloudRT = std::make_unique<RenderTarget>(16, 16, TextureFormat::RGBA16F, false);
            R->sky->Bind();
            R->sky->Set("uCloudTex", 0);
        }
        R->cloudDrift += wd * (5.0f + 9.0f * env.windStrength) * env.cloudSpeed * frameDt;
        R->cloudDrift = glm::mod(R->cloudDrift, glm::vec2(20000.0f));
        R->cloudEvolve = std::fmod(R->cloudEvolve + frameDt * 3.0f * env.cloudSpeed, 3000.0f);
        u.clouds = glm::vec4(env.cloudBase, std::max(env.cloudThickness, 50.0f), volClouds && R->cloudShader && R->cloudShader->Valid() ? 1.0f : 0.0f,
                             env.cloudDensity);
        u.cloudDrift = glm::vec4(R->cloudDrift, R->cloudEvolve, 0.0f);
    }
    for (size_t i = 0; i < R->points.size(); ++i) {
        u.pointPos[i] = glm::vec4(R->points[i].position, std::max(R->points[i].range, 0.01f) * (R->points[i].real ? -1.0f : 1.0f));
        u.pointColor[i] = glm::vec4(Lin(R->points[i].color) * R->points[i].intensity, (float)lampTile[i]);
        const auto& l = R->points[i];
        glm::vec3 dir = glm::length(l.direction) > 1e-4f ? glm::normalize(l.direction) : glm::vec3(0, -1, 0);
        u.pointDir[i] = glm::vec4(dir, l.cone > 0.0f ? std::cos(glm::radians(std::min(l.cone, 178.0f) * 0.5f)) : -2.0f);
    }
    glBindBuffer(GL_UNIFORM_BUFFER, R->ubo);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(FrameUBO), &u);
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, R->ubo);

    std::vector<int> order(R->batches.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = (int)i;
    std::sort(order.begin(), order.end(), [](int a, int b) {
        auto& A = R->batches[a]; auto& B = R->batches[b];
        int va = VariantOf(R->materials[A.material], false), vb = VariantOf(R->materials[B.material], false);
        if (va != vb) return va < vb;
        return A.material < B.material;
    });

    // ---- 1. Cascaded shadow maps ----------------------------------------------
    PassBegin(GP_Shadows);
    if (doShadows || lamps > 0) {
        R->shadow->Bind();
        glEnable(GL_SCISSOR_TEST);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        glEnable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(1.5f, 2.0f);
        int grid = doShadows ? 2 : R->lampGrid, res = R->shadow->Size() / grid;
        static uint32_t turn = 0;
        ++turn;
        float nearLamps = 0.0f;   // as far as the second nearest lamp
        if (!doShadows) {
            float one = 1e9f, two = 1e9f;
            for (size_t i = 0; i < R->points.size(); ++i) if (lampTile[i]) { float d = glm::distance(R->points[i].position, cam.position); if (d < one) { two = one; one = d; } else if (d < two) two = d; }
            nearLamps = two;
        }
        for (int k = 0; k < (doShadows ? cascades : lamps); ++k) {
            const int c = doShadows ? k : lampDraw[k];
            const glm::mat4& VP = doShadows ? lightVP[c] : lampVP[c];
            if (doShadows && !updateCascade[c]) continue;
            float minRadius = !doShadows ? 0.03f : c == 2 ? 0.35f : c == 3 ? 0.8f : 0.0f;   // tiny props do not need far shadows
            glm::vec4 planes[6];
            ExtractFrustum(VP, planes);
            // a lamp has an end: nothing beyond its reach throws a shadow (things kept under the floor, other rooms)
            glm::vec3 eye(0.0f); float reach = 1e9f;
            if (!doShadows) for (size_t i = 0; i < R->points.size(); ++i) if (lampTile[i] == c + 1) { eye = R->points[i].position; reach = R->points[i].range; }
            auto sphereIn = [&](const glm::vec3& p, float r) {
                if (glm::distance(p, eye) > reach + r) return false;
                for (int i = 0; i < 4; ++i) if (glm::dot(glm::vec3(planes[i]), p) + planes[i].w < -r) return false;
                return true;
            };
            auto boxIn = [&](const glm::vec3& mn, const glm::vec3& mx) {
                if (glm::distance(glm::clamp(eye, mn, mx), eye) > reach) return false;
                for (int i = 0; i < 4; ++i) {
                    glm::vec3 n(planes[i]);
                    glm::vec3 p(n.x >= 0 ? mx.x : mn.x, n.y >= 0 ? mx.y : mn.y, n.z >= 0 ? mx.z : mn.z);
                    if (glm::dot(n, p) + planes[i].w < 0) return false;
                }
                return true;
            };
            if (!doShadows) {   // the same things in the same places give the same shadow: the tile is still good
                uint64_t h = lampKey[c];
                auto mix = [&](const void* p, size_t n) { auto* q = (const uint32_t*)p; for (size_t i = 0; i < n / 4; ++i) { h ^= q[i]; h *= 1099511628211ull; } };
                mix(&VP, sizeof(VP));
                for (int bi : order) {
                    auto& b = R->batches[bi];
                    if (!b.shadows || b.mesh->boundsRadius < minRadius || R->materials[b.material].blend) continue;
                    if (int n = Gather(b, false, sphereIn, boxIn)) { uint64_t m = (uint64_t)(uintptr_t)b.mesh; mix(&m, 8); for (int i = 0; i < n; ++i) mix(&R->scratch[i].model, sizeof(glm::mat4)); }
                }
                for (auto& sk : R->skinned) {
                    if (!sk.shadows || !sphereIn(glm::vec3(sk.sphere), sk.sphere.w)) continue;
                    mix(&sk.model, sizeof(glm::mat4)); mix(sk.bones.data(), sk.bones.size() * sizeof(glm::mat4));
                }
                if (h == 0) h = 1;
                if (h == R->lampTiles[c].hash && !lampsAgain && turn % 64 != (uint32_t)c * 4) continue;
                // something alive is under many lamps at once: the two nearest follow it every frame, the others take turns
                auto& tile = R->lampTiles[c];
                if (!lampsAgain && tile.hash && tile.view == VP && glm::distance(eye, cam.position) > nearLamps && (turn + c) % 3) continue;
                tile.hash = h; tile.view = VP;
            }
            R->stats.shadowCascadesDrawn++;
            glViewport((c % grid) * res, (c / grid) * res, res, res);
            glScissor((c % grid) * res, (c / grid) * res, res, res);
            glDepthMask(GL_TRUE);
            glClear(GL_DEPTH_BUFFER_BIT);
            for (int bi : order) {
                auto& b = R->batches[bi];
                if (!b.shadows || b.mesh->boundsRadius < minRadius) continue;
                const Material& m = R->materials[b.material];
                if (m.blend) continue;   // glass lets the light through
                int n = Gather(b, false, sphereIn, boxIn);
                if (!n) continue;
                if (m.doubleSided) glDisable(GL_CULL_FACE); else glEnable(GL_CULL_FACE);
                Shader& s = DepthShader(VariantOf(m, false));
                s.Bind();
                s.Set("uLightVP", VP);
                DepthMaterial(s, m);
                Mesh::UploadInstances(R->scratch.data(), n);
                b.mesh->DrawInstanced(n);
            }
            for (auto& sk : R->skinned) {
                if (!sk.shadows || !sphereIn(glm::vec3(sk.sphere), sk.sphere.w)) continue;
                const Material& m = R->materials[sk.material];
                if (m.blend) continue;
                Shader& s = DepthShader(VariantOf(m, true));
                s.Bind();
                s.Set("uLightVP", VP);
                s.SetArray("uBones", sk.bones.data(), (int)std::min<size_t>(sk.bones.size(), 96));
                DepthMaterial(s, m);
                InstanceData inst{sk.model, glm::vec4(1)};
                Mesh::UploadInstances(&inst, 1);
                sk.mesh->DrawInstanced(1);
            }
        }
        glDisable(GL_POLYGON_OFFSET_FILL);
        glDisable(GL_SCISSOR_TEST);
        glEnable(GL_CULL_FACE);
    }
    if (!R->rawSampler) {   // the atlas once more, as plain depth: how far is what makes the shadow
        glGenSamplers(1, &R->rawSampler);
        glSamplerParameteri(R->rawSampler, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glSamplerParameteri(R->rawSampler, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glSamplerParameteri(R->rawSampler, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glSamplerParameteri(R->rawSampler, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glSamplerParameteri(R->rawSampler, GL_TEXTURE_COMPARE_MODE, GL_NONE);
    }
    glActiveTexture(GL_TEXTURE14); glBindTexture(GL_TEXTURE_2D, R->shadow->DepthTexture()); glBindSampler(14, R->rawSampler);
    glActiveTexture(GL_TEXTURE0);

    // ---- 1b. Volumetric clouds (quarter or half resolution) ---------------------
    glActiveTexture(GL_TEXTURE13); glBindTexture(GL_TEXTURE_2D, R->cloudMap);   // also read by every lit shader (cloud shadows)
    glActiveTexture(GL_TEXTURE0);
    if (u.clouds.z > 0.5f) {
        PassBegin(GP_Sky);
        int div = set.cloudQuality >= 4 ? 2 : 4;
        R->cloudRT->Resize(std::max(1, R->inW / div), std::max(1, R->inH / div));
        R->cloudRT->Bind();
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_BLEND);
        R->cloudShader->Bind();
        glActiveTexture(GL_TEXTURE12); glBindTexture(GL_TEXTURE_3D, R->cloudNoise);
        glActiveTexture(GL_TEXTURE0);
        const int steps[5] = {0, 20, 30, 42, 56};
        R->cloudShader->Set("uSteps", steps[glm::clamp(set.cloudQuality, 0, 4)]);
        R->cloudShader->Set("uJitter", taa || pt ? std::fmod(R->frameIndex * 0.618034f, 1.0f) : 0.0f);
        DrawFullscreen();
        glEnable(GL_DEPTH_TEST);
    }

    // ---- 2. HDR scene: clear + sky ---------------------------------------------
    PassBegin(GP_Opaque);
    bool ssfx = (set.ssgi || set.ssrSurfaces || set.contactShadows) && !cam.orthographic;
    bool ssaoOn = set.ssao && env.aoIntensity > 0.0f && !cam.orthographic && !pt;
    bool gbuf = ssfx || pt || ssaoOn;   // SSAO needs normals + albedo to darken only the ambient light
    int gcount = pt ? 4 : 3;
    if (pt) R->hdr->SetExtraColors({TextureFormat::RGBA8, TextureFormat::RGBA8, TextureFormat::RGBA16F});   // + emission
    else if (gbuf) R->hdr->SetExtraColors({TextureFormat::RGBA8, TextureFormat::RGBA8});   // normal+rough, albedo+metal
    else R->hdr->SetExtraColors({});
    R->hdr->Bind();
    glm::vec3 clear = Lin(env.drawSky ? env.skyHorizon : env.clearColor);
    glClearColor(clear.r, clear.g, clear.b, 1.0f);
    R->hdr->DrawBuffers(1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (gbuf) {
        R->hdr->DrawBuffers(gcount);
        const float zero[4] = {0, 0, 0, 0};
        for (int i = 1; i < gcount; ++i) glClearBufferfv(GL_COLOR, i, zero);
        R->hdr->DrawBuffers(1);
    }
    if (env.drawSky && !cam.orthographic) {
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        R->sky->Bind();
        if (u.clouds.z > 0.5f) { glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, R->cloudRT->Color()); }
        DrawFullscreen();
        glDepthMask(GL_TRUE);
    }

    // ---- 3. Opaque geometry ---------------------------------------------------
    if (gbuf) R->hdr->DrawBuffers(gcount);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glDisable(GL_BLEND);
    glActiveTexture(GL_TEXTURE5);
    glBindTexture(GL_TEXTURE_2D, R->shadow->DepthTexture());
    Texture* moss = Assets::GetTexture("textures/nature/moss_albedo.png").get();
    (moss ? moss : Assets::White())->Bind(3);
    for (int i = 0; i < 8; ++i) (R->terrainLayers[i] ? R->terrainLayers[i] : (i < 4 ? Assets::White() : Assets::FlatNormal()))->Bind(6 + i);
    int lastVariant = -1, lastMat = -1;
    Shader* cur = nullptr;
    auto noCull = [](const glm::vec3&, float) { return false; };
    auto boxVis = [](const glm::vec3& mn, const glm::vec3& mx) { return Renderer::BoxVisible(mn, mx); };
    for (int bi : order) {
        auto& b = R->batches[bi];
        const Material& m = R->materials[b.material];
        if (m.blend) continue;   // drawn in the transparent pass
        int n = Gather(b, true, noCull, boxVis);
        if (!n) continue;
        int v = VariantOf(m, false);
        if (v != lastVariant) { cur = &MeshShader(v); cur->Bind(); lastVariant = v; lastMat = -1; }
        if (b.material != lastMat) {
            BindMaterial(*cur, m);
            if (m.doubleSided) glDisable(GL_CULL_FACE); else glEnable(GL_CULL_FACE);
            lastMat = b.material;
        }
        Mesh::UploadInstances(R->scratch.data(), n);
        b.mesh->DrawInstanced(n);
        R->stats.instances += n;
        R->stats.batches++;
    }
    for (auto& sk : R->skinned) {
        if (!SphereVisible(glm::vec3(sk.sphere), sk.sphere.w)) continue;
        const Material& m = R->materials[sk.material];
        if (m.blend) continue;
        Shader& s = MeshShader(VariantOf(m, true));
        s.Bind();
        BindMaterial(s, m);
        s.SetArray("uBones", sk.bones.data(), (int)std::min<size_t>(sk.bones.size(), 96));
        if (m.doubleSided) glDisable(GL_CULL_FACE); else glEnable(GL_CULL_FACE);
        InstanceData inst{sk.model, glm::vec4(1)};
        Mesh::UploadInstances(&inst, 1);
        sk.mesh->DrawInstanced(1);
    }
    {   // per-object outlines (3.7): the back faces again, pushed out a few pixels - only the rim shows behind the object
        bool any = false;
        for (int bi : order) if (R->materials[R->batches[bi].material].outline > 0.0f) { any = true; break; }
        for (auto& sk : R->skinned) if (R->materials[sk.material].outline > 0.0f) { any = true; break; }
        if (any && !cam.orthographic) {
            glEnable(GL_CULL_FACE);
            glCullFace(GL_FRONT);
            for (int bi : order) {
                auto& b = R->batches[bi];
                const Material& m = R->materials[b.material];
                if (m.outline <= 0.0f) continue;
                int n = Gather(b, true, noCull, boxVis);
                if (!n) continue;
                Shader& s = MeshShader(VariantOf(m, false) | V_OUTLINE);
                s.Bind();
                BindMaterial(s, m);
                s.Set("uOutline", m.outline);
                Mesh::UploadInstances(R->scratch.data(), n);
                b.mesh->DrawInstanced(n);
            }
            for (auto& sk : R->skinned) {
                const Material& m = R->materials[sk.material];
                if (m.outline <= 0.0f || !SphereVisible(glm::vec3(sk.sphere), sk.sphere.w)) continue;
                Shader& s = MeshShader(VariantOf(m, true) | V_OUTLINE);
                s.Bind();
                BindMaterial(s, m);
                s.Set("uOutline", m.outline);
                s.SetArray("uBones", sk.bones.data(), (int)std::min<size_t>(sk.bones.size(), 96));
                InstanceData inst{sk.model, glm::vec4(1)};
                Mesh::UploadInstances(&inst, 1);
                sk.mesh->DrawInstanced(1);
            }
            glCullFace(GL_BACK);
            lastVariant = -1;
        }
    }
    glEnable(GL_CULL_FACE);
    PassBegin(GP_Grass);
    DrawGrass();
    if (gbuf) R->hdr->DrawBuffers(1);

    // ---- 4. Decals + water (need copies of depth / colour) ---------------------
    bool ssao = ssaoOn;
    bool dof = set.dof && cam.aperture > 0.0f && !cam.orthographic;
    bool needDepth = !R->decals.empty() || !R->waters.empty() || (set.godRays && env.godRays > 0.0f) || ssao || taa || dof || gbuf;
    if (needDepth) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, R->hdr->Fbo());
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, R->depthCopy->Fbo());
        glBlitFramebuffer(0, 0, R->inW, R->inH, 0, 0, R->inW, R->inH, GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT, GL_NEAREST);
        R->hdr->Bind();
    }
    if (pt) {
        // Path traced photo mode: one more sample into the float accumulation, then the average
        // replaces the rasterised lighting (water, particles and post effects still go on top).
        PassBegin(GP_RayTrace);
        if (R->ptAccum->Width() != R->inW || R->ptAccum->Height() != R->inH) { R->ptAccum->Resize(R->inW, R->inH); R->ptSamples = 0; }
        glDisable(GL_DEPTH_TEST);
        if (R->ptSamples < std::max(1, R->pt.maxSamples)) {
            R->ptAccum->Bind();
            if (R->ptSamples == 0) { glClearColor(0, 0, 0, 0); glClear(GL_COLOR_BUFFER_BIT); }
            glEnable(GL_BLEND);
            glBlendFunc(GL_ONE, GL_ONE);
            Shader& ps = *R->ptShader;
            ps.Bind();
            glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, R->depthCopy->Depth());
            glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, R->hdr->Color(1));
            glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, R->hdr->Color(2));
            glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D, R->hdr->Color(3));
            glActiveTexture(GL_TEXTURE4); glBindTexture(GL_TEXTURE_2D, R->hdr->Color());
            ps.Set("uDepth", 0); ps.Set("uGNormal", 1); ps.Set("uGAlbedo", 2); ps.Set("uGEmissive", 3); ps.Set("uRaster", 4);
            pt::Bind(ps, 6);
            ps.Set("uSample", R->ptSamples);
            ps.Set("uBounces", glm::clamp(R->pt.bounces, 0, 8));
            ps.Set("uSunAngle", 0.012f);
            // sky light: the sky's colours at the brightness the raster ambient uses
            auto lum = [](const glm::vec3& c) { return glm::dot(c, glm::vec3(0.2126f, 0.7152f, 0.0722f)); };
            glm::vec3 top = Lin(env.skyTop), hor = Lin(env.skyHorizon), amb = Lin(env.ambient);
            float skyAvg = lum(glm::mix(hor, top, 0.5f));
            float target = (1.25f * lum(amb) + 0.08f * lum(top)) * env.ambientIntensity;
            ps.Set("uSkyScale", skyAvg > 1e-5f ? glm::clamp(target / skyAvg, 0.02f, 8.0f) : 1.0f);
            float seaLevel = -10000.0f, snow = 0.0f;
            for (auto& m : R->materials) if (m.terrain) { seaLevel = m.seaLevel; snow = m.snowHeight; break; }
            ps.Set("uTerrainSea", seaLevel);
            ps.Set("uTerrainSnow", snow);
            int ocean = 0;
            float oceanY = 0.0f;
            for (auto& w : R->waters) if (w.ocean) { ocean = 1; oceanY = w.level; break; }
            ps.Set("uHasOcean", ocean);
            ps.Set("uOceanY", oceanY);
            DrawFullscreen();
            glDisable(GL_BLEND);
            ++R->ptSamples;
        }
        R->hdr->Bind();
        R->hdr->DrawBuffers(1);
        R->ptResolve->Bind();
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, R->ptAccum->Color());
        R->ptResolve->Set("uAccum", 0);
        R->ptResolve->Set("uInvCount", 1.0f / std::max(1, R->ptSamples));
        DrawFullscreen();
        glEnable(GL_DEPTH_TEST);
    }
    if (ssfx && !pt) {
        // Screen-space ray tracing: one-bounce GI, glossy reflections, contact shadows
        PassBegin(GP_RayTrace);
        glDisable(GL_DEPTH_TEST);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, R->hdr->Fbo());
        glReadBuffer(GL_COLOR_ATTACHMENT0);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, R->colorCopy->Fbo());
        glBlitFramebuffer(0, 0, R->inW, R->inH, 0, 0, R->inW, R->inH, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        float frameNoise = (float)(R->frameIndex % 64);
        if (set.ssgi) {
            int hw = std::max(1, R->inW / 2), hh = std::max(1, R->inH / 2);
            R->giA->Resize(hw, hh);
            R->giB->Resize(hw, hh);
            R->giA->Bind();
            R->ssgi->Bind();
            glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, R->colorCopy->Color());
            glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, R->depthCopy->Depth());
            glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, R->hdr->Color(1));
            R->ssgi->Set("uColor", 0); R->ssgi->Set("uDepth", 1); R->ssgi->Set("uNormal", 2);
            R->ssgi->Set("uFrame", taa ? frameNoise : 0.0f);
            R->ssgi->Set("uRays", set.aoQuality >= 2 ? 4 : 2);
            DrawFullscreen();
            R->ssBlur->Bind();
            R->ssBlur->Set("uSrc", 0); R->ssBlur->Set("uDepth", 1); R->ssBlur->Set("uNormal", 2);
            for (int pass = 0; pass < 2; ++pass) {
                (pass == 0 ? R->giB : R->giA)->Bind();
                glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, (pass == 0 ? R->giA : R->giB)->Color());
                R->ssBlur->Set("uDir", pass == 0 ? glm::vec2(1.0f / hw, 0.0f) : glm::vec2(0.0f, 1.0f / hh));
                DrawFullscreen();
            }
        }
        R->hdr->Bind();
        R->ssLight->Bind();
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, R->colorCopy->Color());
        glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, R->depthCopy->Depth());
        glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, R->hdr->Color(1));
        glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D, R->hdr->Color(2));
        glActiveTexture(GL_TEXTURE4); glBindTexture(GL_TEXTURE_2D, R->giA->Color());
        R->ssLight->Set("uColor", 0); R->ssLight->Set("uDepth", 1); R->ssLight->Set("uNormal", 2);
        R->ssLight->Set("uAlbedo", 3); R->ssLight->Set("uGI", 4);
        R->ssLight->Set("uUseGI", set.ssgi ? 1 : 0);
        R->ssLight->Set("uUseSSR", set.ssrSurfaces ? 1 : 0);
        R->ssLight->Set("uUseContact", set.contactShadows ? 1 : 0);
        R->ssLight->Set("uFrame", taa ? frameNoise : 0.0f);
        R->ssLight->Set("uGIStrength", 1.0f);
        DrawFullscreen();
        glEnable(GL_DEPTH_TEST);
    }
    PassBegin(GP_AO);
    if (ssao) {
        R->ao->Resize(R->inW / 2, R->inH / 2);
        R->ao->Bind();
        R->ssao->Bind();
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, R->depthCopy->Depth());
        glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, R->hdr->Color(1));
        R->ssao->Set("uDepth", 0);
        R->ssao->Set("uGNormal", 1);
        R->ssao->Set("uInvProj", glm::inverse(proj));
        R->ssao->Set("uRadius", std::min(env.aoRadius, 1.5f));
        R->ssao->Set("uIntensity", env.aoIntensity * 1.1f);
        R->ssao->Set("uTexel", glm::vec2(1.0f / R->inW, 1.0f / R->inH));
        const int aoSamples[4] = {8, 12, 16, 24};
        R->ssao->Set("uSamples", aoSamples[set.aoQuality]);
        R->ssao->Set("uFrameRot", taa ? std::fmod(R->frameIndex * 0.618034f, 1.0f) : 0.0f);
        DrawFullscreen();
        R->hdr->Bind();
        R->hdr->DrawBuffers(1);
        glEnable(GL_BLEND);
        glBlendEquation(GL_FUNC_REVERSE_SUBTRACT);   // image - blocked ambient light
        glBlendFunc(GL_ONE, GL_ONE);
        R->ssaoApply->Bind();
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, R->ao->Color());
        glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, R->depthCopy->Depth());
        glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, R->hdr->Color(1));
        glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D, R->hdr->Color(2));
        R->ssaoApply->Set("uAO", 0);
        R->ssaoApply->Set("uDepth", 1);
        R->ssaoApply->Set("uGNormal", 2);
        R->ssaoApply->Set("uGAlbedo", 3);
        R->ssaoApply->Set("uTexel", glm::vec2(1.0f / R->ao->Width(), 1.0f / R->ao->Height()));
        glDisable(GL_DEPTH_TEST);
        DrawFullscreen();
        glEnable(GL_DEPTH_TEST);
        glBlendEquation(GL_FUNC_ADD);
        glDisable(GL_BLEND);
    }
    PassBegin(GP_Effects);
    if (!R->decals.empty()) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        glCullFace(GL_FRONT);   // back faces: also works with the camera inside the box
        R->decal->Bind();
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, R->depthCopy->Depth());
        for (auto& d : R->decals) {
            (d.texture ? d.texture : Assets::White())->Bind(1);
            R->decal->Set("uModel", d.transform);
            R->decal->Set("uInvModel", glm::inverse(d.transform));
            R->decal->Set("uColor", d.color);
            R->decal->Set("uRough", d.roughness);
            R->decal->Set("uWet", d.wetness);
            InstanceData id;
            Mesh::UploadInstances(&id, 1);
            R->cubeMesh->DrawInstanced(1);
        }
        glCullFace(GL_BACK);
        glDepthMask(GL_TRUE);
        glEnable(GL_DEPTH_TEST);
        glDisable(GL_BLEND);
    }
    const float kRippleSize = 64.0f;
    const int kRippleRes = 256;
    if (!R->waters.empty() && set.particleDensity > 0.0f) {
        // ---- interactive water: step the wave equation at 60 Hz, add the new drops ----
        if (!R->rippleShader) {
            R->rippleShader = Make(kFullscreenVS, kRippleFS, "ripples");
            for (auto& r : R->ripple) r = std::make_unique<RenderTarget>(kRippleRes, kRippleRes, TextureFormat::RG16F, false);
            for (auto& r : R->ripple) { r->Bind(); glClearColor(0, 0, 0, 0); glClear(GL_COLOR_BUFFER_BIT); }
        }
        float texel = kRippleSize / kRippleRes;
        glm::ivec2 cell = glm::ivec2(glm::floor(glm::vec2(cam.position.x, cam.position.z) / texel)) - glm::ivec2(kRippleRes / 2);
        if (env.rain > 0.0f) {   // raindrops
            static uint32_t seed = 12345u;
            int drops = (int)(env.rain * 10.0f);
            for (int i = 0; i < drops && R->ripples.size() < 32; ++i) {
                seed = seed * 1664525u + 1013904223u; float a = (seed >> 8) / 16777216.0f;
                seed = seed * 1664525u + 1013904223u; float b = (seed >> 8) / 16777216.0f;
                R->ripples.push_back(glm::vec4(cam.position.x + (a - 0.5f) * 40.0f, cam.position.z + (b - 0.5f) * 40.0f, 0.4f, 0.16f));
            }
        }
        R->rippleAcc = std::min(R->rippleAcc + (pt ? 0.0f : frameDt), 3.0f / 60.0f);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_BLEND);
        bool first = true;
        while (R->rippleAcc >= 1.0f / 60.0f) {
            R->rippleAcc -= 1.0f / 60.0f;
            int src = R->rippleCur, dst = 1 - R->rippleCur;
            R->ripple[dst]->Bind();
            R->rippleShader->Bind();
            glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, R->ripple[src]->Color());
            R->rippleShader->Set("uPrev", 0);
            glm::vec2 shift = first ? glm::vec2(cell - R->rippleCell) / (float)kRippleRes : glm::vec2(0.0f);
            R->rippleShader->Set("uShift", shift);
            int n = first ? (int)R->ripples.size() : 0;
            R->rippleShader->Set("uDropCount", n);
            for (int i = 0; i < n; ++i) {
                glm::vec4 d = R->ripples[i];
                glm::vec2 uv = (glm::vec2(d.x, d.y) / texel - glm::vec2(cell)) / (float)kRippleRes;
                R->rippleShader->Set(("uDrops[" + std::to_string(i) + "]").c_str(), glm::vec4(uv, std::max(d.z, texel) / kRippleSize, d.w));
            }
            DrawFullscreen();
            R->rippleCur = dst;
            if (first) R->rippleCell = cell;
            first = false;
        }
        R->ripples.clear();
        glEnable(GL_DEPTH_TEST);
    }
    if (!R->waters.empty()) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, R->hdr->Fbo());
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, R->colorCopy->Fbo());
        glBlitFramebuffer(0, 0, R->inW, R->inH, 0, 0, R->inW, R->inH, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        R->hdr->Bind();
        R->water->Bind();
        if (R->rippleShader) {
            glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, R->ripple[R->rippleCur]->Color());
            R->water->Set("uRipples", 2);
            float texel = kRippleSize / kRippleRes;
            R->water->Set("uRippleArea", glm::vec4(glm::vec2(R->rippleCell) * texel, kRippleSize, 1.0f));
        } else R->water->Set("uRippleArea", glm::vec4(0.0f));
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, R->colorCopy->Color());
        glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, R->depthCopy->Depth());
        R->water->Set("uSSR", set.ssr ? 1 : 0);
        glDisable(GL_CULL_FACE);
        for (auto& w : R->waters) {
            R->water->Set("uModel", w.transform);
            R->water->Set("uShallow", Lin(w.shallowColor));
            R->water->Set("uDeep", Lin(w.deepColor));
            R->water->Set("uClarity", w.clarity);
            R->water->Set("uWaves", w.waveStrength);
            R->water->Set("uOcean", w.ocean ? 1 : 0);
            R->water->Set("uOceanP", glm::vec4(w.waveHeight, std::max(w.waveLength, 1.0f), w.level, std::min(cam.farClip * 0.95f, 2500.0f)));
            InstanceData id;
            Mesh::UploadInstances(&id, 1);
            (w.ocean ? R->oceanMesh.get() : R->planeMesh)->DrawInstanced(1);
        }
        glEnable(GL_CULL_FACE);
    }

    // ---- 4b. Particles (soft, sorted far to near) --------------------------------
    PassBegin(GP_Transparent);
    {   // glass and liquids: far to near, blended, tested against depth but not written to it
        struct Clear { float dist; int batch, skin; };
        std::vector<Clear> list;
        glm::vec3 eye(glm::inverse(cam.view)[3]);
        for (int bi : order) {
            auto& b = R->batches[bi];
            if (!R->materials[b.material].blend) continue;
            float d = 1e9f;
            for (auto& s : b.singles) d = std::min(d, glm::length(glm::vec3(s.sphere) - eye));
            list.push_back({d, bi, -1});
        }
        for (int i = 0; i < (int)R->skinned.size(); ++i) {
            auto& sk = R->skinned[i];
            if (R->materials[sk.material].blend && SphereVisible(glm::vec3(sk.sphere), sk.sphere.w)) list.push_back({glm::length(glm::vec3(sk.sphere) - eye), -1, i});
        }
        if (!list.empty()) {
            std::stable_sort(list.begin(), list.end(), [](const Clear& a, const Clear& b) { return a.dist > b.dist; });
            R->hdr->Bind();
            R->hdr->DrawBuffers(1);
            glEnable(GL_DEPTH_TEST);
            glDepthFunc(GL_LEQUAL);
            glDepthMask(GL_FALSE);
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glActiveTexture(GL_TEXTURE5); glBindTexture(GL_TEXTURE_2D, R->shadow->DepthTexture());
            glActiveTexture(GL_TEXTURE13); glBindTexture(GL_TEXTURE_2D, R->cloudMap);
            glActiveTexture(GL_TEXTURE0);
            auto noCullB = [](const glm::vec3&, float) { return false; };
            auto boxVisB = [](const glm::vec3& mn, const glm::vec3& mx) { return Renderer::BoxVisible(mn, mx); };
            for (auto& c : list) {
                bool skin = c.skin >= 0;
                const Mesh* mesh = skin ? R->skinned[c.skin].mesh : R->batches[c.batch].mesh;
                const Material& m = R->materials[skin ? R->skinned[c.skin].material : R->batches[c.batch].material];
                Shader& s = MeshShader(VariantOf(m, skin));
                s.Bind();
                BindMaterial(s, m);
                if (m.doubleSided) glDisable(GL_CULL_FACE); else glEnable(GL_CULL_FACE);
                if (skin) {
                    auto& sk = R->skinned[c.skin];
                    s.SetArray("uBones", sk.bones.data(), (int)std::min<size_t>(sk.bones.size(), 96));
                    InstanceData inst{sk.model, glm::vec4(1)};
                    Mesh::UploadInstances(&inst, 1);
                    mesh->DrawInstanced(1);
                } else {
                    int n = Gather(R->batches[c.batch], true, noCullB, boxVisB);
                    if (!n) continue;
                    Mesh::UploadInstances(R->scratch.data(), n);
                    mesh->DrawInstanced(n);
                }
            }
            glDepthMask(GL_TRUE);
            glEnable(GL_CULL_FACE);
            glDisable(GL_BLEND);
        }
    }
    if (!R->particles.empty()) {
        if (!needDepth) {
            glBindFramebuffer(GL_READ_FRAMEBUFFER, R->hdr->Fbo());
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, R->depthCopy->Fbo());
            glBlitFramebuffer(0, 0, R->inW, R->inH, 0, 0, R->inW, R->inH, GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT, GL_NEAREST);
            R->hdr->Bind();
        }
        std::sort(R->particles.begin(), R->particles.end(), [](auto& a, auto& b) { return a.dist > b.dist; });
        glEnable(GL_BLEND);
        glDepthMask(GL_FALSE);
        glDisable(GL_CULL_FACE);
        R->particleShader->Bind();
        glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, R->depthCopy->Depth());
        glBindVertexArray(R->particleVao);
        for (auto& pb : R->particles) {
            if (pb.additive) glBlendFunc(GL_ONE, GL_ONE); else glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            pb.tex->Bind(0);
            R->particleShader->Set("uAdditive", pb.additive ? 1 : 0);
            R->particleShader->Set("uLit", pb.lit ? 1 : 0);
            glBindBuffer(GL_ARRAY_BUFFER, R->particleInst);
            if ((size_t)pb.count > R->particleCap) { while (R->particleCap < (size_t)pb.count) R->particleCap *= 2; }
            glBufferData(GL_ARRAY_BUFFER, R->particleCap * sizeof(ParticleInstance), nullptr, GL_STREAM_DRAW);
            glBufferSubData(GL_ARRAY_BUFFER, 0, pb.count * sizeof(ParticleInstance), pb.data);
            glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, pb.count);
            Stats().drawCalls++;
        }
        glDepthMask(GL_TRUE);
        glEnable(GL_CULL_FACE);
        glDisable(GL_BLEND);
    }

    // ---- 5. Sprites, editor grid, debug lines ---------------------------------
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    if (R->showGrid) {
        glDisable(GL_CULL_FACE);
        glDepthMask(GL_FALSE);
        R->grid->Bind();
        R->grid->Set("uPlane2D", R->grid2D ? 1 : 0);
        InstanceData id;
        Mesh::UploadInstances(&id, 1);
        R->planeMesh->DrawInstanced(1);
        glDepthMask(GL_TRUE);
    }
    if (!R->sprites.empty()) {
        glDisable(GL_CULL_FACE);
        glDepthMask(GL_FALSE);
        std::stable_sort(R->sprites.begin(), R->sprites.end(), [](const SpriteCmd& a, const SpriteCmd& b) {
            if (a.order != b.order) return a.order < b.order;
            return a.depth > b.depth;
        });
        R->sprite->Bind();
        std::vector<Texture*> slots;
        static const glm::vec4 corners[4] = {{-0.5f,-0.5f,0,1},{0.5f,-0.5f,0,1},{0.5f,0.5f,0,1},{-0.5f,0.5f,0,1}};
        for (auto& sp : R->sprites) {
            int slot = -1;
            for (size_t i = 0; i < slots.size(); ++i) if (slots[i] == sp.tex) slot = (int)i;
            if (slot < 0) {
                if (slots.size() == 8) FlushSprites(slots);
                slots.push_back(sp.tex);
                slot = (int)slots.size() - 1;
            }
            if (R->spriteVerts.size() >= kMaxSprites * 4) { FlushSprites(slots); slots.push_back(sp.tex); slot = 0; }
            float u0 = sp.uv.x, v0 = sp.uv.y, u1 = sp.uv.z, v1 = sp.uv.w;
            if (sp.flip) std::swap(u0, u1);
            const glm::vec2 uvs[4] = {{u0, v0}, {u1, v0}, {u1, v1}, {u0, v1}};
            for (int k = 0; k < 4; ++k) R->spriteVerts.push_back({glm::vec3(sp.model * corners[k]), sp.color, uvs[k], (float)slot});
            Stats().sprites++;
        }
        FlushSprites(slots);
        glDepthMask(GL_TRUE);
        glEnable(GL_CULL_FACE);
    }
    if (!R->lines.empty()) {
        glDisable(GL_DEPTH_TEST);
        R->line->Bind();
        glBindVertexArray(R->lineVao);
        glBindBuffer(GL_ARRAY_BUFFER, R->lineVbo);
        glBufferSubData(GL_ARRAY_BUFFER, 0, R->lines.size() * sizeof(LineVertex), R->lines.data());
        glDrawArrays(GL_LINES, 0, (GLsizei)R->lines.size());
        Stats().drawCalls++;
        glEnable(GL_DEPTH_TEST);
    }
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);

    // ---- 5b. Volumetric light scattering (ray-marched through the shadow map) --
    float volStrength = std::max(env.volumetric, env.godRays * 0.5f);
    bool volumetric = set.volumetricFog && volStrength > 0.0f && doShadows && !cam.orthographic;
    if (volumetric) {
        PassBegin(GP_Effects);
        if (!needDepth) {
            glBindFramebuffer(GL_READ_FRAMEBUFFER, R->hdr->Fbo());
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, R->depthCopy->Fbo());
            glBlitFramebuffer(0, 0, R->inW, R->inH, 0, 0, R->inW, R->inH, GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT, GL_NEAREST);
        }
        R->volRT->Resize(std::max(1, R->inW / 2), std::max(1, R->inH / 2));
        R->volRT->Bind();
        R->volumetric->Bind();
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, R->depthCopy->Depth());
        glActiveTexture(GL_TEXTURE5); glBindTexture(GL_TEXTURE_2D, R->shadow->DepthTexture());
        R->volumetric->Set("uStrength", volStrength);
        R->volumetric->Set("uFrame", taa ? (float)(R->frameIndex % 64) : 0.0f);
        R->volumetric->Set("uSteps", set.preset == 3 ? 32 : 20);
        DrawFullscreen();
        R->hdr->Bind();
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        R->addTex->Bind();
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, R->volRT->Color());
        R->addTex->Set("uSrc", 0);
        DrawFullscreen();
        glDisable(GL_BLEND);
    }

    // ---- 5c. Indoors: light in the air around the lamps ------------------------
    if (!volumetric && set.volumetricFog && env.volumetric > 0.0f && !doShadows && lamps > 0 && !cam.orthographic) {
        PassBegin(GP_Effects);
        if (!R->lampAir) {
            R->lampAir = Make(kFullscreenVS, std::string(kSsCommon) + kLampAirFS, "lampAir", {}, true);
            R->lampAirAdd = Make(kFullscreenVS, kLampAirAddFS, "lampAirAdd");
            R->lampAir->Bind(); R->lampAir->Set("uShadow", 5); R->lampAir->Set("uShadowRaw", 14); R->lampAir->Set("uDepth", 0);
        }
        if (!needDepth) {
            glBindFramebuffer(GL_READ_FRAMEBUFFER, R->hdr->Fbo());
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, R->depthCopy->Fbo());
            glBlitFramebuffer(0, 0, R->inW, R->inH, 0, 0, R->inW, R->inH, GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT, GL_NEAREST);
        }
        int div = set.preset >= 2 ? 2 : 3, count = 0;
        R->volRT->Resize(std::max(1, R->inW / div), std::max(1, R->inH / div));
        R->volRT->Bind();
        R->lampAir->Bind();
        for (size_t i = 0; i < R->points.size() && count < 16; ++i)
            if (R->points[i].air > 0.0f) {
                R->lampAir->Set(("uAirK[" + std::to_string(count) + "]").c_str(), R->points[i].air);
                R->lampAir->Set(("uAir[" + std::to_string(count++) + "]").c_str(), (int)i);
            }
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, R->depthCopy->Depth());
        glActiveTexture(GL_TEXTURE5); glBindTexture(GL_TEXTURE_2D, R->shadow->DepthTexture());
        R->lampAir->Set("uAirCount", count);
        R->lampAir->Set("uStrength", env.volumetric * 0.01f);
        R->lampAir->Set("uFrame", taa ? (float)(R->frameIndex % 64) : 0.0f);
        R->lampAir->Set("uSteps", set.preset >= 3 ? 14 : set.preset == 2 ? 10 : 7);
        DrawFullscreen();
        R->hdr->Bind();
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        R->lampAirAdd->Bind();
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, R->volRT->Color());
        R->lampAirAdd->Set("uSrc", 0);
        DrawFullscreen();
        glDisable(GL_BLEND);
    }

    // ---- 6. Post processing ---------------------------------------------------
    uint32_t sceneTex = R->hdr->Color();
    int sceneW = R->inW, sceneH = R->inH;
    if (dof) {
        // Bokeh depth of field at internal resolution (before TAA, which then smooths it further)
        PassBegin(GP_Dof);
        int q = set.dofQuality;
        int hw = std::max(1, R->inW / 2), hh = std::max(1, R->inH / 2);
        float maxCoC = hh * (q == 0 ? 0.018f : q == 1 ? 0.026f : 0.032f);
        auto& prevF = R->focus[R->focusIndex];
        auto& nextF = R->focus[1 - R->focusIndex];
        nextF->Bind();
        R->dofFocus->Bind();
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, R->depthCopy->Depth());
        glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, prevF->Color());
        R->dofFocus->Set("uDepth", 0);
        R->dofFocus->Set("uPrevFocus", 1);
        R->dofFocus->Set("uManual", cam.focusDistance);
        R->dofFocus->Set("uBlend", (!R->focusValid || cam.cut) ? 1.0f : 1.0f - std::exp(-frameDt * 5.0f));
        DrawFullscreen();
        R->focusIndex = 1 - R->focusIndex;
        R->focusValid = true;
        uint32_t focusTex = nextF->Color();

        R->dofHalfA->Resize(hw, hh);
        R->dofHalfB->Resize(hw, hh);
        R->dofHalfA->Bind();
        R->dofPrefilter->Bind();
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, sceneTex);
        glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, R->depthCopy->Depth());
        glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, focusTex);
        R->dofPrefilter->Set("uColor", 0); R->dofPrefilter->Set("uDepth", 1); R->dofPrefilter->Set("uFocusTex", 2);
        R->dofPrefilter->Set("uSrcTexel", glm::vec2(1.0f / R->inW, 1.0f / R->inH));
        R->dofPrefilter->Set("uAperture", cam.aperture);
        R->dofPrefilter->Set("uMaxCoC", maxCoC);
        DrawFullscreen();

        R->dofHalfB->Bind();
        R->dofBokeh->Bind();
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, R->dofHalfA->Color());
        R->dofBokeh->Set("uSrc", 0);
        R->dofBokeh->Set("uTexel", glm::vec2(1.0f / hw, 1.0f / hh));
        auto& kern = R->dofKernel[q];
        R->dofBokeh->SetArray("uKernel", kern.data(), (int)kern.size());
        R->dofBokeh->Set("uCount", (int)kern.size());
        R->dofBokeh->Set("uMaxCoC", maxCoC);
        float ang = taa ? R->frameIndex * 2.39996f : 0.0f;
        R->dofBokeh->Set("uRot", glm::mat2(std::cos(ang), std::sin(ang), -std::sin(ang), std::cos(ang)));
        DrawFullscreen();

        R->dofHalfA->Bind();
        R->dofPost->Bind();
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, R->dofHalfB->Color());
        R->dofPost->Set("uSrc", 0);
        R->dofPost->Set("uTexel", glm::vec2(1.0f / hw, 1.0f / hh));
        DrawFullscreen();

        R->dofOut->Resize(R->inW, R->inH);
        R->dofOut->Bind();
        R->dofCombine->Bind();
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, sceneTex);
        glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, R->dofHalfA->Color());
        glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, R->depthCopy->Depth());
        glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D, focusTex);
        R->dofCombine->Set("uSharp", 0); R->dofCombine->Set("uBlur", 1); R->dofCombine->Set("uDepth", 2); R->dofCombine->Set("uFocusTex", 3);
        R->dofCombine->Set("uAperture", cam.aperture);
        R->dofCombine->Set("uMaxCoC", maxCoC);
        DrawFullscreen();
        sceneTex = R->dofOut->Color();
    } else {
        R->focusValid = false;
    }
    if (taa) {
        // Temporal AA (+ temporal upscaling when the render scale is below 1)
        PassBegin(GP_Taa);
        bool cut = cam.cut || !R->historyValid || glm::length(cam.position - R->prevCamPos) > 4.0f;
        auto& cur = R->history[R->historyIndex];
        auto& prev = R->history[1 - R->historyIndex];
        if (cur->Width() != R->outW || cur->Height() != R->outH) {
            cur->Resize(R->outW, R->outH);
            prev->Resize(R->outW, R->outH);
            cut = true;
        }
        cur->Bind();
        R->taa->Bind();
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, sceneTex);
        glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, prev->Color());
        glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, R->depthCopy->Depth());
        R->taa->Set("uCurrent", 0);
        R->taa->Set("uHistory", 1);
        R->taa->Set("uDepth", 2);
        R->taa->Set("uPrevViewProj", R->prevViewProj);
        R->taa->Set("uJitterUV", jitter / glm::vec2(R->inW, R->inH));
        R->taa->Set("uInTexel", glm::vec2(1.0f / R->inW, 1.0f / R->inH));
        R->taa->Set("uReset", cut ? 1 : 0);
        R->taa->Set("uFeedback", scale < 0.99f ? 0.93f : 0.9f);
        DrawFullscreen();
        sceneTex = cur->Color();
        sceneW = R->outW; sceneH = R->outH;
        R->historyIndex = 1 - R->historyIndex;
        R->historyValid = true;
    } else {
        R->historyValid = false;
    }
    R->prevViewProj = unjitteredVP;
    R->prevCamPos = cam.position;
    if (set.motionBlur && set.motionBlurStrength > 0.0f && !cam.orthographic && !cam.cut && frameDt > 0.0f) {
        PassBegin(GP_MotionBlur);
        R->mbOut->Resize(sceneW, sceneH);
        R->mbOut->Bind();
        R->motionBlur->Bind();
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, sceneTex);
        glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, R->depthCopy->Depth());
        R->motionBlur->Set("uColor", 0);
        R->motionBlur->Set("uDepth", 1);
        R->motionBlur->Set("uCurInvVP", glm::inverse(unjitteredVP));
        R->motionBlur->Set("uPrevVP", prevVP);
        // shutter of half a 60 Hz frame, independent of the real frame rate
        R->motionBlur->Set("uStrength", set.motionBlurStrength * (1.0f / 60.0f) / std::max(frameDt, 1.0f / 500.0f));
        DrawFullscreen();
        sceneTex = R->mbOut->Color();
    }
    R->ldr->Resize(sceneW, sceneH);
    bool bloom = set.bloom && env.bloom > 0.0f && set.bloomIntensity > 0.0f && env.tonemap != 0;
    PassBegin(GP_Bloom);
    if (bloom) {
        int w = sceneW / 2, h = sceneH / 2, levels = 0;
        for (auto& b : R->bloom) {
            if (w < 4 || h < 4) break;
            b->Resize(w, h);
            w /= 2; h /= 2;
            ++levels;
        }
        R->bloomDown->Bind();
        uint32_t src = sceneTex;
        int sw = sceneW, sh = sceneH;
        for (int i = 0; i < levels; ++i) {
            R->bloom[i]->Bind();
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, src);
            R->bloomDown->Set("uSrc", 0);
            R->bloomDown->Set("uTexel", glm::vec2(1.0f / sw, 1.0f / sh));
            R->bloomDown->Set("uPrefilter", i == 0 ? 1 : 0);
            R->bloomDown->Set("uThreshold", 1.0f);
            DrawFullscreen();
            src = R->bloom[i]->Color();
            sw = R->bloom[i]->Width(); sh = R->bloom[i]->Height();
        }
        R->bloomUp->Bind();
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        for (int i = levels - 1; i > 0; --i) {
            R->bloom[i - 1]->Bind();
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, R->bloom[i]->Color());
            R->bloomUp->Set("uSrc", 0);
            R->bloomUp->Set("uTexel", glm::vec2(1.0f / R->bloom[i]->Width(), 1.0f / R->bloom[i]->Height()));
            DrawFullscreen();
        }
        glDisable(GL_BLEND);
    }
    bool rays = false;
    if (!volumetric && set.godRays && env.godRays > 0.0f && set.godRaysIntensity > 0.0f && env.drawSky && !cam.orthographic) {
        glm::vec4 sp = u.viewProj * glm::vec4(cam.position - sunDir * 1000.0f, 1.0f);
        glm::vec3 camFwd = -glm::vec3(glm::inverse(cam.view)[2]);
        float facing = glm::dot(camFwd, -sunDir);
        if (sp.w > 0.0f && facing > 0.0f) {
            glm::vec2 sunUV = glm::vec2(sp) / sp.w * 0.5f + 0.5f;
            R->rays->Resize(R->inW / 2, R->inH / 2);
            R->rays->Bind();
            R->godRays->Bind();
            glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, R->depthCopy->Depth());
            glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, sceneTex);
            R->godRays->Set("uDepth", 0);
            R->godRays->Set("uColor", 1);
            R->godRays->Set("uSunUV", sunUV);
            R->godRays->Set("uStrength", env.godRays * set.godRaysIntensity * glm::smoothstep(0.0f, 0.5f, facing));
            DrawFullscreen();
            rays = true;
        }
    }
    PassBegin(GP_Final);
    R->ldr->Bind();
    R->composite->Bind();
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, sceneTex);
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, bloom ? R->bloom[0]->Color() : 0);
    glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, rays ? R->rays->Color() : 0);
    R->composite->Set("uHdr", 0);
    R->composite->Set("uBloom", 1);
    R->composite->Set("uRays", 2);
    R->composite->Set("uHasBloom", bloom ? 1 : 0);
    R->composite->Set("uHasRays", rays ? 1 : 0);
    bool styled = env.tonemap != 0;   // 2D pixel art stays untouched
    R->composite->Set("uBloomStr", env.bloom * set.bloomIntensity);
    R->composite->Set("uExposure", styled ? env.exposure * set.brightness : 1.0f);
    R->composite->Set("uTonemap", env.tonemap);
    R->composite->Set("uContrast", styled ? env.contrast * set.contrast : env.contrast);
    R->composite->Set("uSaturation", styled ? env.saturation * set.saturation : env.saturation);
    R->composite->Set("uTemperature", env.temperature);
    R->composite->Set("uVignette", styled ? env.vignette * set.vignette : 0.0f);
    R->composite->Set("uGrain", styled ? set.filmGrain : 0.0f);
    R->composite->Set("uChroma", styled ? set.chromaticAberration : 0.0f);
    R->composite->Set("uTime", now);
    R->composite->Set("uWater", Lin(env.underwaterColor));
    R->composite->Set("uLens", styled && set.lensEffects && !cam.orthographic && !pt ? env.lens : glm::vec4(0.0f));
    {   // art style: the player's choice wins over the game's
        int style = set.artStyle >= 0 ? set.artStyle : env.style;
        style = std::clamp(style, 0, (int)ArtStyleNames().size() - 1);
        glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D, R->depthCopy->Depth());
        glActiveTexture(GL_TEXTURE4); glBindTexture(GL_TEXTURE_2D, R->hdr->Color(1));
        R->composite->Set("uStyleDepth", 3);
        R->composite->Set("uStyleNormal", 4);
        R->composite->Set("uStyle", style);
        R->composite->Set("uStyleAmount", set.artStyle >= 0 ? 1.0f : env.styleAmount);
        R->composite->Set("uStylePixel", std::max(1.0f, env.stylePixel * R->inH / 1080.0f * (set.artStyle >= 0 ? 1.0f : 1.0f)));
        R->composite->Set("uStyleOutline", std::max(0.5f, env.styleOutline * std::max(1.0f, R->inH / 1080.0f)));
        R->composite->Set("uDepthParams", glm::vec3(cam.nearClip, cam.farClip, cam.orthographic ? 1.0f : 0.0f));
    }
    DrawFullscreen();

    // ---- 6b. More looks on top (3.7): style layers, LUT grading, the game's own shader ------
    RenderTarget* picture = R->ldr.get();
    auto nextTarget = [&]() {
        RenderTarget* t = picture == R->ldr.get() ? R->ldr2.get() : R->ldr.get();
        t->Resize(sceneW, sceneH);
        t->Bind();
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, picture->Color());
        return t;
    };
    for (auto& layer : env.styleLayers) {
        int st = std::clamp(layer.style, 0, (int)ArtStyleNames().size() - 1);
        if (st <= 0 || layer.amount <= 0.0f || set.artStyle >= 0) continue;   // a player's chosen style replaces the game's look
        RenderTarget* t = nextTarget();
        Shader& s = *R->stylePass;
        s.Bind();
        s.Set("uHdr", 0);
        s.Set("uHasBloom", 0); s.Set("uHasRays", 0); s.Set("uBloomStr", 0.0f);
        s.Set("uExposure", 1.0f); s.Set("uTonemap", 0); s.Set("uContrast", 1.0f); s.Set("uSaturation", 1.0f); s.Set("uTemperature", 0.0f);
        s.Set("uVignette", 0.0f); s.Set("uGrain", 0.0f); s.Set("uChroma", 0.0f); s.Set("uTime", now); s.Set("uLens", glm::vec4(0.0f));
        glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D, R->depthCopy->Depth());
        glActiveTexture(GL_TEXTURE4); glBindTexture(GL_TEXTURE_2D, R->hdr->Color(1));
        s.Set("uStyleDepth", 3); s.Set("uStyleNormal", 4);
        s.Set("uStyle", st);
        s.Set("uStyleAmount", layer.amount);
        s.Set("uStylePixel", std::max(1.0f, env.stylePixel * R->inH / 1080.0f));
        s.Set("uStyleOutline", std::max(0.5f, env.styleOutline * std::max(1.0f, R->inH / 1080.0f)));
        s.Set("uDepthParams", glm::vec3(cam.nearClip, cam.farClip, cam.orthographic ? 1.0f : 0.0f));
        DrawFullscreen();
        picture = t;
    }
    if (env.lut != R->lutPath) {   // colour grading table
        R->lutPath = env.lut;
        R->lut = env.lut.empty() ? nullptr : Texture::LoadLut(env.lut, R->lutSize);
    }
    if (R->lut && env.lutAmount > 0.0f) {
        RenderTarget* t = nextTarget();
        R->grade->Bind();
        R->lut->Bind(1);
        R->grade->Set("uSrc", 0);
        R->grade->Set("uLut", 1);
        R->grade->Set("uLutSize", (float)R->lutSize);
        R->grade->Set("uAmount", std::clamp(env.lutAmount, 0.0f, 1.0f));
        DrawFullscreen();
        picture = t;
    }
    {   // the game's own effect: compiled when the file changes (checked twice a second)
        bool check = env.postShader != R->customPath || (++R->customCheck % 30) == 0;
        if (check) {
            long long stamp = 0;
            std::error_code ec;
            if (!env.postShader.empty()) {
                auto t = std::filesystem::last_write_time(AssetPath(env.postShader), ec);
                if (!ec) stamp = (long long)t.time_since_epoch().count();
            }
            if (env.postShader != R->customPath || stamp != R->customStamp) {
                R->customPath = env.postShader;
                R->customStamp = stamp;
                R->custom.reset();
                R->customError.clear();
                std::string body;
                if (!env.postShader.empty()) {
                    if (!ReadTextFile(AssetPath(env.postShader), body)) R->customError = "Could not read " + env.postShader;
                    else {
                        Shader::ClearError();
                        auto sh = Make(kFullscreenVS, std::string(kCustomHead) + body + kCustomMain, "custom effect");
                        if (sh->Valid()) R->custom = std::move(sh);
                        else R->customError = Shader::LastError().empty() ? "The shader did not compile" : Shader::LastError();
                    }
                }
            }
        }
        if (R->custom) {
            RenderTarget* t = nextTarget();
            Shader& s = *R->custom;
            s.Bind();
            glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, R->depthCopy->Depth());
            s.Set("uSrc", 0);
            s.Set("uDepthTex", 1);
            s.Set("uTime", now);
            s.Set("uResolution", glm::vec2((float)sceneW, (float)sceneH));
            s.Set("uParams", env.postParams);
            s.Set("uDepthParams", glm::vec3(cam.nearClip, cam.farClip, cam.orthographic ? 1.0f : 0.0f));
            DrawFullscreen();
            picture = t;
        }
    }

    // ---- 7. Final: FXAA + upscale into the caller's framebuffer ------------------
    glBindFramebuffer(GL_FRAMEBUFFER, R->prevFbo);
    glViewport(prevViewport[0], prevViewport[1], prevViewport[2], prevViewport[3]);
    R->final->Bind();
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, picture->Color());
    int styleNow = set.artStyle >= 0 ? set.artStyle : env.style;
    bool pixel = set.upscaler == 2 || cam.orthographic || (styleNow >= 1 && styleNow <= 4);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, pixel ? GL_NEAREST : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, pixel ? GL_NEAREST : GL_LINEAR);
    R->final->Set("uSrc", 0);
    R->final->Set("uSrcTexel", glm::vec2(1.0f / sceneW, 1.0f / sceneH));
    R->final->Set("uFxaa", set.fxaa && !taa && !cam.orthographic ? 1 : 0);
    R->final->Set("uMode", pixel ? 2 : set.upscaler);
    R->final->Set("uSharp", set.upscaler == 1 ? set.sharpness : 0.0f);
    DrawFullscreen();

    PassEnd();
    glEnable(GL_DEPTH_TEST);
    glBindVertexArray(0);
    R->queryFrame++;
    float total = 0.0f;
    for (int p = 0; p < GP_Count; ++p) { R->stats.gpuMs[p] = R->gpuMs[p]; total += R->gpuMs[p]; }
    R->stats.gpuTotalMs = total;
    R->stats.gpuTimers = R->timersOk;
    R->lastStats = R->stats;
}

} // namespace ember
