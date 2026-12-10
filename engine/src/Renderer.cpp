#include "ember/Renderer.h"
#include "ember/Assets.h"
#include "ember/Core.h"
#include "Shaders.h"

#include <glad/gl.h>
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

using namespace shaders;

bool Material::operator==(const Material& o) const {
    return color == o.color && albedo == o.albedo && normal == o.normal && orm == o.orm && tiling == o.tiling &&
           metallic == o.metallic && roughness == o.roughness && normalStrength == o.normalStrength && emissive == o.emissive &&
           alphaCutoff == o.alphaCutoff && doubleSided == o.doubleSided && unlit == o.unlit && triplanar == o.triplanar &&
           triplanarScale == o.triplanarScale && moss == o.moss && wind == o.wind && translucency == o.translucency && terrain == o.terrain;
}

GraphicsSettings GraphicsSettings::Preset(int p) {
    GraphicsSettings s;
    s.preset = p;
    switch (p) {
        case 0:  // Low: ~1 GB RAM laptops / integrated GPUs
            s.renderScale = 0.67f; s.upscaler = 1; s.sharpness = 0.6f; s.taa = false; s.fxaa = true; s.ssao = false; s.dof = false;
            s.bloom = false; s.godRays = false;
            s.ssr = false; s.shadowResolution = 1024; s.shadowCascades = 2; s.softShadows = false;
            s.grassDensity = 0.35f; s.grassDistance = 30.0f; s.drawDistance = 180.0f; s.lodBias = 0.6f; break;
        case 1:  // Medium
            s.renderScale = 0.75f; s.upscaler = 1; s.sharpness = 0.5f; s.bloom = true; s.godRays = true; s.ssr = false; s.ssao = false;
            s.shadowResolution = 1024; s.shadowCascades = 3; s.grassDensity = 0.6f; s.grassDistance = 45.0f;
            s.drawDistance = 280.0f; s.lodBias = 0.8f; break;
        case 3:  // Ultra
            s.renderScale = 1.0f; s.shadowResolution = 4096; s.shadowCascades = 4; s.grassDensity = 2.0f;
            s.grassDistance = 90.0f; s.drawDistance = 700.0f; s.lodBias = 1.6f; break;
        default: // High
            break;
    }
    return s;
}

// ============================================================== state =======
struct FrameUBO {
    glm::mat4 viewProj, view, proj, invViewProj;
    glm::mat4 cascadeMat[4];
    glm::vec4 cascadeSplits;
    glm::vec4 camPos, sunDir, sunColor, skyTop, skyHorizon, ambient, fogColor, screen, shadowParams;
    glm::vec4 pointPos[8], pointColor[8];
    glm::vec4 cascadeTexel;
};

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

enum Variant { V_SKINNED = 1, V_ALPHA = 2, V_TRIPLANAR = 4, V_TERRAIN = 8, V_WIND = 16 };

struct RendererData {
    GraphicsSettings settings;
    std::map<int, std::unique_ptr<Shader>> meshShaders, depthShaders;
    std::unique_ptr<Shader> sky, grass, water, decal, sprite, line, grid, bloomDown, bloomUp, godRays, composite, final;
    std::unique_ptr<Shader> ssao, ssaoApply, taa, dof, dofCombine;
    std::unique_ptr<RenderTarget> ao, history[2], dofBlur, dofOut;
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
    std::unique_ptr<RenderTarget> hdr, depthCopy, colorCopy, rays, ldr;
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
    std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
};
static RendererData* R = nullptr;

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
    return s;
}

static std::vector<std::string> Defines(int v) {
    std::vector<std::string> d;
    if (v & V_SKINNED) d.push_back("SKINNED");
    if (v & V_ALPHA) d.push_back("ALPHA_TEST");
    if (v & V_TRIPLANAR) d.push_back("TRIPLANAR");
    if (v & V_TERRAIN) d.push_back("TERRAIN");
    if (v & V_WIND) d.push_back("WIND");
    return d;
}

static Shader& MeshShader(int v) {
    auto& s = R->meshShaders[v];
    if (!s) {
        s = Make(kMeshVS, kMeshFS, "mesh", Defines(v), true);
        s->Bind();
        s->Set("uAlbedo", 0); s->Set("uNormalMap", 1); s->Set("uORM", 2); s->Set("uMoss", 3); s->Set("uMossNormal", 4);
        s->Set("uShadow", 5);
        for (int i = 0; i < 4; ++i) {
            s->Set(("uLayerA[" + std::to_string(i) + "]").c_str(), 6 + i);
            s->Set(("uLayerN[" + std::to_string(i) + "]").c_str(), 10 + i);
        }
    }
    return *s;
}

static Shader& DepthShader(int v) {
    v &= (V_SKINNED | V_ALPHA | V_WIND);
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
    R->water = Make(kWaterVS, kWaterFS, "water", {}, true);
    R->decal = Make(kDecalVS, kDecalFS, "decal", {}, true);
    R->sprite = Make(kSpriteVS, kSpriteFS, "sprite");
    R->line = Make(kLineVS, kLineFS, "line");
    R->grid = Make(kGridVS, kGridFS, "grid");
    R->bloomDown = Make(kFullscreenVS, kBloomDownFS, "bloomDown");
    R->bloomUp = Make(kFullscreenVS, kBloomUpFS, "bloomUp");
    R->godRays = Make(kFullscreenVS, kGodRaysFS, "godRays");
    R->composite = Make(kFullscreenVS, kCompositeFS, "composite");
    R->final = Make(kFullscreenVS, kFinalFS, "final");
    R->ssao = Make(kFullscreenVS, kSsaoFS, "ssao");
    R->ssaoApply = Make(kFullscreenVS, kSsaoApplyFS, "ssaoApply");
    R->taa = Make(kFullscreenVS, kTaaFS, "taa");
    R->dof = Make(kFullscreenVS, kDofFS, "dof");
    R->dofCombine = Make(kFullscreenVS, kDofCombineFS, "dofCombine");
    R->ao = std::make_unique<RenderTarget>(16, 16, TextureFormat::RGBA8, false);
    for (auto& h : R->history) h = std::make_unique<RenderTarget>(16, 16, TextureFormat::RGBA16F, false);
    R->dofBlur = std::make_unique<RenderTarget>(16, 16, TextureFormat::RGBA16F, false);
    R->dofOut = std::make_unique<RenderTarget>(16, 16, TextureFormat::RGBA16F, false);
    R->particleShader = Make(kParticleVS, kParticleFS, "particles", {}, true);
    R->particleShader->Bind();
    R->particleShader->Set("uTex", 0); R->particleShader->Set("uSceneDepth", 1); R->particleShader->Set("uShadow", 5);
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
    glBindVertexArray(0);
    for (Shader* s : {R->grass.get(), R->water.get(), R->decal.get()}) { s->Bind(); s->Set("uShadow", 5); }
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
    delete R;
    R = nullptr;
}

GraphicsSettings& Renderer::Settings() { return R->settings; }

void Renderer::ApplySettings() {
    auto& s = R->settings;
    s.shadowCascades = glm::clamp(s.shadowCascades, 1, 4);
    s.renderScale = glm::clamp(s.renderScale, 0.25f, 2.0f);
    int atlas = std::clamp(s.shadowResolution, 256, 4096) * 2;
    if (!R->shadow || R->shadow->Size() != atlas) R->shadow = std::make_unique<ShadowMap>(atlas);
}

float Renderer::Time() { return std::chrono::duration<float>(std::chrono::steady_clock::now() - R->start).count(); }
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
    bool shadowRelevant = shadows && !m.unlit && distCam < R->env.shadowDistance;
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
void Renderer::SubmitPointLight(const PointLightData& l) { if (R->points.size() < 8) R->points.push_back(l); }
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
static void BindMaterial(Shader& s, const Material& m) {
    (m.albedo ? m.albedo : Assets::White())->Bind(0);
    (m.normal ? m.normal : Assets::FlatNormal())->Bind(1);
    (m.orm ? m.orm : Assets::White())->Bind(2);
    s.Set("uColor", m.color);
    s.Set("uTiling", m.tiling);
    s.Set("uMetallic", m.metallic);
    s.Set("uRoughness", m.roughness);
    s.Set("uNormalStrength", m.normalStrength);
    s.Set("uEmissive", m.emissive);
    s.Set("uAlphaCutoff", m.alphaCutoff);
    s.Set("uMossAmount", m.moss);
    s.Set("uTranslucency", m.translucency);
    s.Set("uTriScale", m.triplanarScale);
    s.Set("uWind", m.wind);
    s.Set("uHasNormal", m.normal ? 1 : 0);
    s.Set("uHasORM", m.orm ? 1 : 0);
    s.Set("uUnlit", m.unlit ? 1 : 0);
    s.Set("uDoubleSided", m.doubleSided ? 1 : 0);
}

static void DepthMaterial(Shader& s, const Material& m) {
    (m.albedo ? m.albedo : Assets::White())->Bind(0);
    s.Set("uAlphaCutoff", m.alphaCutoff);
    s.Set("uTiling", m.tiling);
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
    float n = std::max(cam.nearClip, 0.05f), f = std::min(R->env.shadowDistance, cam.farClip);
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
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 7, n * n);
        Stats().drawCalls++;
        Stats().triangles += (uint32_t)(n * n * 5 * 0.6f);
    }
    glEnable(GL_CULL_FACE);
}

void Renderer::EndScene() {
    auto& env = R->env;
    auto& cam = R->cam;
    auto& set = R->settings;
    float scale = cam.orthographic ? 1.0f : set.renderScale;
    R->inW = std::max(1, (int)(R->outW * scale));
    R->inH = std::max(1, (int)(R->outH * scale));
    for (auto* rt : {R->hdr.get(), R->depthCopy.get(), R->colorCopy.get(), R->ldr.get()}) rt->Resize(R->inW, R->inH);
    GLint prevViewport[4];
    glGetIntegerv(GL_VIEWPORT, prevViewport);

    // ---- frame uniforms ----------------------------------------------------
    FrameUBO& u = R->ubo_data;
    bool taa = set.taa && !cam.orthographic;
    glm::mat4 proj = cam.projection;
    glm::vec2 jitter(0.0f);
    if (taa) {
        auto halton = [](uint32_t i, uint32_t b) { float f = 1.0f, r = 0.0f; while (i > 0) { f /= b; r += f * (i % b); i /= b; } return r; };
        uint32_t k = (R->frameIndex % 8) + 1;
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
    bool doShadows = env.shadows && set.shadows && env.sunIntensity > 0.0f && !cam.orthographic &&
                     (!R->batches.empty() || !R->skinned.empty());
    glm::mat4 lightVP[4];
    int cascades = 0;
    if (doShadows) SetupCascades(u, lightVP, cascades);
    u.camPos = glm::vec4(cam.position, Time());
    u.sunDir = glm::vec4(sunDir, doShadows ? 1.0f : 0.0f);
    u.sunColor = glm::vec4(Lin(env.sunColor) * env.sunIntensity * 3.0f, (float)cascades);
    u.skyTop = glm::vec4(Lin(env.skyTop), env.ambientIntensity);
    u.skyHorizon = glm::vec4(Lin(env.skyHorizon), env.fogDensity);
    u.ambient = glm::vec4(Lin(env.ambient), env.fogHeightFalloff);
    u.fogColor = glm::vec4(Lin(env.fogColor), env.windStrength);
    u.screen = glm::vec4(R->inW, R->inH, 1.0f / R->inW, 1.0f / R->inH);
    u.shadowParams = glm::vec4(1.0f / R->shadow->Size(), set.softShadows ? 1.0f : 0.0f, (float)R->points.size(), env.clouds ? 1.0f : 0.0f);
    for (size_t i = 0; i < R->points.size(); ++i) {
        u.pointPos[i] = glm::vec4(R->points[i].position, std::max(R->points[i].range, 0.01f));
        u.pointColor[i] = glm::vec4(Lin(R->points[i].color) * R->points[i].intensity, 0);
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
    if (doShadows) {
        R->shadow->Bind();
        glClear(GL_DEPTH_BUFFER_BIT);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        glEnable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(1.5f, 2.0f);
        int res = R->shadow->Size() / 2;
        for (int c = 0; c < cascades; ++c) {
            glViewport((c % 2) * res, (c / 2) * res, res, res);
            glm::vec4 planes[6];
            ExtractFrustum(lightVP[c], planes);
            auto sphereIn = [&](const glm::vec3& p, float r) {
                for (int i = 0; i < 4; ++i) if (glm::dot(glm::vec3(planes[i]), p) + planes[i].w < -r) return false;
                return true;
            };
            auto boxIn = [&](const glm::vec3& mn, const glm::vec3& mx) {
                for (int i = 0; i < 4; ++i) {
                    glm::vec3 n(planes[i]);
                    glm::vec3 p(n.x >= 0 ? mx.x : mn.x, n.y >= 0 ? mx.y : mn.y, n.z >= 0 ? mx.z : mn.z);
                    if (glm::dot(n, p) + planes[i].w < 0) return false;
                }
                return true;
            };
            for (int bi : order) {
                auto& b = R->batches[bi];
                if (!b.shadows) continue;
                const Material& m = R->materials[b.material];
                int n = Gather(b, false, sphereIn, boxIn);
                if (!n) continue;
                if (m.doubleSided) glDisable(GL_CULL_FACE); else glEnable(GL_CULL_FACE);
                Shader& s = DepthShader(VariantOf(m, false));
                s.Bind();
                s.Set("uLightVP", lightVP[c]);
                DepthMaterial(s, m);
                Mesh::UploadInstances(R->scratch.data(), n);
                b.mesh->DrawInstanced(n);
            }
            for (auto& sk : R->skinned) {
                if (!sk.shadows || !sphereIn(glm::vec3(sk.sphere), sk.sphere.w)) continue;
                const Material& m = R->materials[sk.material];
                Shader& s = DepthShader(VariantOf(m, true));
                s.Bind();
                s.Set("uLightVP", lightVP[c]);
                s.SetArray("uBones", sk.bones.data(), (int)std::min<size_t>(sk.bones.size(), 96));
                DepthMaterial(s, m);
                InstanceData inst{sk.model, glm::vec4(1)};
                Mesh::UploadInstances(&inst, 1);
                sk.mesh->DrawInstanced(1);
            }
        }
        glDisable(GL_POLYGON_OFFSET_FILL);
        glEnable(GL_CULL_FACE);
    }

    // ---- 2. HDR scene: clear + sky ---------------------------------------------
    R->hdr->Bind();
    glm::vec3 clear = Lin(env.drawSky ? env.skyHorizon : env.clearColor);
    glClearColor(clear.r, clear.g, clear.b, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (env.drawSky && !cam.orthographic) {
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        R->sky->Bind();
        DrawFullscreen();
        glDepthMask(GL_TRUE);
    }

    // ---- 3. Opaque geometry ---------------------------------------------------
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
        Shader& s = MeshShader(VariantOf(m, true));
        s.Bind();
        BindMaterial(s, m);
        s.SetArray("uBones", sk.bones.data(), (int)std::min<size_t>(sk.bones.size(), 96));
        if (m.doubleSided) glDisable(GL_CULL_FACE); else glEnable(GL_CULL_FACE);
        InstanceData inst{sk.model, glm::vec4(1)};
        Mesh::UploadInstances(&inst, 1);
        sk.mesh->DrawInstanced(1);
    }
    glEnable(GL_CULL_FACE);
    DrawGrass();

    // ---- 4. Decals + water (need copies of depth / colour) ---------------------
    bool ssao = set.ssao && env.aoIntensity > 0.0f && !cam.orthographic;
    bool dof = set.dof && cam.aperture > 0.0f && !cam.orthographic;
    bool needDepth = !R->decals.empty() || !R->waters.empty() || (set.godRays && env.godRays > 0.0f) || ssao || taa || dof;
    if (needDepth) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, R->hdr->Fbo());
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, R->depthCopy->Fbo());
        glBlitFramebuffer(0, 0, R->inW, R->inH, 0, 0, R->inW, R->inH, GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT, GL_NEAREST);
        R->hdr->Bind();
    }
    if (ssao) {
        R->ao->Resize(R->inW / 2, R->inH / 2);
        R->ao->Bind();
        R->ssao->Bind();
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, R->depthCopy->Depth());
        R->ssao->Set("uDepth", 0);
        R->ssao->Set("uInvProj", glm::inverse(proj));
        R->ssao->Set("uRadius", env.aoRadius);
        R->ssao->Set("uIntensity", env.aoIntensity * 1.4f);
        R->ssao->Set("uTexel", glm::vec2(1.0f / R->inW, 1.0f / R->inH));
        DrawFullscreen();
        R->hdr->Bind();
        glEnable(GL_BLEND);
        glBlendFunc(GL_ZERO, GL_SRC_COLOR);
        R->ssaoApply->Bind();
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, R->ao->Color());
        glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, R->depthCopy->Depth());
        R->ssaoApply->Set("uAO", 0);
        R->ssaoApply->Set("uDepth", 1);
        R->ssaoApply->Set("uTexel", glm::vec2(1.0f / R->ao->Width(), 1.0f / R->ao->Height()));
        glDisable(GL_DEPTH_TEST);
        DrawFullscreen();
        glEnable(GL_DEPTH_TEST);
        glDisable(GL_BLEND);
    }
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
    if (!R->waters.empty()) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, R->hdr->Fbo());
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, R->colorCopy->Fbo());
        glBlitFramebuffer(0, 0, R->inW, R->inH, 0, 0, R->inW, R->inH, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        R->hdr->Bind();
        R->water->Bind();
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
            InstanceData id;
            Mesh::UploadInstances(&id, 1);
            R->planeMesh->DrawInstanced(1);
        }
        glEnable(GL_CULL_FACE);
    }

    // ---- 4b. Particles (soft, sorted far to near) --------------------------------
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

    // ---- 6. Post processing ---------------------------------------------------
    uint32_t sceneTex = R->hdr->Color();
    int sceneW = R->inW, sceneH = R->inH;
    if (taa) {
        // Temporal AA (+ temporal upscaling when the render scale is below 1)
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
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, R->hdr->Color());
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
    if (dof) {
        R->dofBlur->Resize(sceneW / 2, sceneH / 2);
        R->dofBlur->Bind();
        R->dof->Bind();
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, sceneTex);
        glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, R->depthCopy->Depth());
        R->dof->Set("uColor", 0);
        R->dof->Set("uDepth", 1);
        R->dof->Set("uFocus", cam.focusDistance);
        R->dof->Set("uAperture", cam.aperture);
        R->dof->Set("uMaxRadius", 12.0f);
        R->dof->Set("uTexel", glm::vec2(1.0f / R->dofBlur->Width(), 1.0f / R->dofBlur->Height()));
        DrawFullscreen();
        R->dofOut->Resize(sceneW, sceneH);
        R->dofOut->Bind();
        R->dofCombine->Bind();
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, sceneTex);
        glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, R->dofBlur->Color());
        R->dofCombine->Set("uSharp", 0);
        R->dofCombine->Set("uBlur", 1);
        DrawFullscreen();
        sceneTex = R->dofOut->Color();
    }
    R->ldr->Resize(sceneW, sceneH);
    bool bloom = set.bloom && env.bloom > 0.0f && env.tonemap != 0;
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
    if (set.godRays && env.godRays > 0.0f && env.drawSky && !cam.orthographic) {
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
            R->godRays->Set("uStrength", env.godRays * glm::smoothstep(0.0f, 0.5f, facing));
            DrawFullscreen();
            rays = true;
        }
    }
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
    R->composite->Set("uBloomStr", env.bloom);
    R->composite->Set("uExposure", env.tonemap == 0 ? 1.0f : env.exposure);
    R->composite->Set("uTonemap", env.tonemap);
    R->composite->Set("uContrast", env.contrast);
    R->composite->Set("uSaturation", env.saturation);
    R->composite->Set("uTemperature", env.temperature);
    R->composite->Set("uVignette", env.tonemap == 0 ? 0.0f : env.vignette);
    DrawFullscreen();

    // ---- 7. Final: FXAA + upscale into the caller's framebuffer ------------------
    glBindFramebuffer(GL_FRAMEBUFFER, R->prevFbo);
    glViewport(prevViewport[0], prevViewport[1], prevViewport[2], prevViewport[3]);
    R->final->Bind();
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, R->ldr->Color());
    bool pixel = set.upscaler == 2 || cam.orthographic;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, pixel ? GL_NEAREST : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, pixel ? GL_NEAREST : GL_LINEAR);
    R->final->Set("uSrc", 0);
    R->final->Set("uSrcTexel", glm::vec2(1.0f / sceneW, 1.0f / sceneH));
    R->final->Set("uFxaa", set.fxaa && !taa && !cam.orthographic ? 1 : 0);
    R->final->Set("uMode", pixel ? 2 : set.upscaler);
    R->final->Set("uSharp", set.upscaler == 1 ? set.sharpness : 0.0f);
    DrawFullscreen();

    glEnable(GL_DEPTH_TEST);
    glBindVertexArray(0);
    R->lastStats = R->stats;
}

} // namespace ember
