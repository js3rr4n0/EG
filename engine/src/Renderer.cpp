#include "ember/Renderer.h"
#include "ember/Core.h"

#include <glad/gl.h>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <memory>
#include <vector>

namespace ember {

// ============================================================ shaders =======
static const char* kMeshVS = R"(#version 330 core
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aNormal;
layout(location=2) in vec2 aUV;
uniform mat4 uModel, uNormalMat, uViewProj, uLightSpace;
uniform vec2 uTiling;
out vec3 vWorld; out vec3 vNormal; out vec2 vUV; out vec4 vLight;
void main(){
  vec4 w = uModel * vec4(aPos,1.0);
  vWorld = w.xyz;
  vNormal = mat3(uNormalMat) * aNormal;
  vUV = aUV * uTiling;
  vLight = uLightSpace * w;
  gl_Position = uViewProj * w;
})";

static const char* kMeshFS = R"(#version 330 core
in vec3 vWorld; in vec3 vNormal; in vec2 vUV; in vec4 vLight;
out vec4 FragColor;
uniform sampler2D uAlbedo;
uniform sampler2DShadow uShadow;
uniform vec4 uColor; uniform vec3 uEmissive;
uniform float uSpecular, uShininess; uniform int uUnlit;
uniform vec3 uCamPos, uSunDir, uSunColor, uAmbient, uSkyHorizon;
uniform float uFog; uniform int uShadows;
#define MAX_POINT 8
uniform int uPointCount;
uniform vec3 uPointPos[MAX_POINT]; uniform vec3 uPointColor[MAX_POINT]; uniform float uPointRange[MAX_POINT];
float Shadow(vec3 n, vec3 l){
  if(uShadows==0) return 1.0;
  vec3 p = vLight.xyz / vLight.w * 0.5 + 0.5;
  if(p.z > 1.0) return 1.0;
  float bias = max(0.0025 * (1.0 - dot(n,l)), 0.0006);
  vec2 texel = 1.0 / vec2(textureSize(uShadow,0));
  float s = 0.0;
  for(int x=-1;x<=1;++x) for(int y=-1;y<=1;++y)
    s += texture(uShadow, vec3(p.xy + vec2(x,y)*texel, p.z - bias));
  return s / 9.0;
}
void main(){
  vec4 albedo = texture(uAlbedo, vUV) * uColor;
  if(albedo.a < 0.05) discard;
  if(uUnlit==1){ FragColor = vec4(albedo.rgb + uEmissive, albedo.a); return; }
  vec3 n = normalize(vNormal);
  vec3 v = normalize(uCamPos - vWorld);
  vec3 l = normalize(-uSunDir);
  float hemi = n.y * 0.5 + 0.5;
  vec3 color = albedo.rgb * uAmbient * mix(0.6, 1.2, hemi);
  float sh = Shadow(n, l);
  float diff = max(dot(n,l), 0.0);
  vec3 h = normalize(l + v);
  float spec = pow(max(dot(n,h),0.0), uShininess) * uSpecular;
  color += (albedo.rgb * diff + spec) * uSunColor * sh;
  for(int i=0;i<uPointCount;++i){
    vec3 d = uPointPos[i] - vWorld;
    float dist = length(d);
    vec3 pl = d / max(dist, 1e-4);
    float att = clamp(1.0 - dist / uPointRange[i], 0.0, 1.0); att *= att;
    float pd = max(dot(n,pl),0.0);
    float ps = pow(max(dot(n, normalize(pl+v)),0.0), uShininess) * uSpecular;
    color += (albedo.rgb * pd + ps) * uPointColor[i] * att;
  }
  color += uEmissive;
  if(uFog > 0.0){
    float f = 1.0 - exp(-pow(length(uCamPos - vWorld) * uFog, 2.0));
    color = mix(color, uSkyHorizon, clamp(f,0.0,1.0));
  }
  FragColor = vec4(color, albedo.a);
})";

static const char* kDepthVS = R"(#version 330 core
layout(location=0) in vec3 aPos;
uniform mat4 uLightSpace, uModel;
void main(){ gl_Position = uLightSpace * uModel * vec4(aPos,1.0); })";
static const char* kDepthFS = R"(#version 330 core
void main(){})";

static const char* kSkyVS = R"(#version 330 core
out vec2 vNdc;
void main(){
  vec2 p = vec2((gl_VertexID<<1)&2, gl_VertexID&2) * 2.0 - 1.0;
  vNdc = p; gl_Position = vec4(p, 0.9999, 1.0);
})";
static const char* kSkyFS = R"(#version 330 core
in vec2 vNdc; out vec4 FragColor;
uniform mat4 uInvViewProj; uniform vec3 uTop, uHorizon, uSunDir, uSunColor; uniform vec3 uCamPos;
void main(){
  vec4 w = uInvViewProj * vec4(vNdc, 1.0, 1.0);
  vec3 dir = normalize(w.xyz / w.w - uCamPos);
  float t = clamp(dir.y, 0.0, 1.0);
  vec3 c = mix(uHorizon, uTop, pow(t, 0.6));
  if(dir.y < 0.0) c = mix(uHorizon, uHorizon * 0.55, clamp(-dir.y*3.0,0.0,1.0));
  float sun = max(dot(dir, normalize(-uSunDir)), 0.0);
  c += uSunColor * (pow(sun, 900.0) * 2.0 + pow(sun, 12.0) * 0.15);
  FragColor = vec4(c, 1.0);
})";

static const char* kSpriteVS = R"(#version 330 core
layout(location=0) in vec3 aPos; layout(location=1) in vec4 aColor;
layout(location=2) in vec2 aUV; layout(location=3) in float aTex;
uniform mat4 uViewProj;
out vec4 vColor; out vec2 vUV; flat out int vTex;
void main(){ vColor=aColor; vUV=aUV; vTex=int(aTex); gl_Position = uViewProj * vec4(aPos,1.0); })";
static const char* kSpriteFS = R"(#version 330 core
in vec4 vColor; in vec2 vUV; flat in int vTex; out vec4 FragColor;
uniform sampler2D uTex[8];
void main(){
  vec4 t;
  switch(vTex){
    case 0: t=texture(uTex[0],vUV); break; case 1: t=texture(uTex[1],vUV); break;
    case 2: t=texture(uTex[2],vUV); break; case 3: t=texture(uTex[3],vUV); break;
    case 4: t=texture(uTex[4],vUV); break; case 5: t=texture(uTex[5],vUV); break;
    case 6: t=texture(uTex[6],vUV); break; default: t=texture(uTex[7],vUV); break;
  }
  vec4 c = t * vColor;
  if(c.a < 0.01) discard;
  FragColor = c;
})";

static const char* kLineVS = R"(#version 330 core
layout(location=0) in vec3 aPos; layout(location=1) in vec4 aColor;
uniform mat4 uViewProj; out vec4 vColor;
void main(){ vColor=aColor; gl_Position = uViewProj*vec4(aPos,1.0); })";
static const char* kLineFS = R"(#version 330 core
in vec4 vColor; out vec4 FragColor; void main(){ FragColor=vColor; })";

static const char* kGridVS = R"(#version 330 core
layout(location=0) in vec3 aPos;
uniform mat4 uViewProj; uniform vec3 uCenter; uniform int uPlane2D;
out vec3 vWorld;
void main(){
  vec3 p = aPos * 400.0;
  vec3 w = uPlane2D==1 ? vec3(p.x + uCenter.x, p.z + uCenter.y, 0.0) : vec3(p.x + uCenter.x, 0.0, p.z + uCenter.z);
  vWorld = w; gl_Position = uViewProj * vec4(w,1.0);
})";
static const char* kGridFS = R"(#version 330 core
in vec3 vWorld; out vec4 FragColor; uniform vec3 uCamPos; uniform int uPlane2D;
float line(vec2 c, float scale){
  vec2 g = abs(fract(c/scale - 0.5) - 0.5) / fwidth(c/scale);
  return 1.0 - min(min(g.x,g.y), 1.0);
}
void main(){
  vec2 c = uPlane2D==1 ? vWorld.xy : vWorld.xz;
  float minor = line(c, 1.0), major = line(c, 10.0);
  float dist = uPlane2D==1 ? 0.0 : length(uCamPos.xz - c);
  float fade = uPlane2D==1 ? 1.0 : 1.0 - smoothstep(25.0, 90.0, dist);
  vec4 col = vec4(0.55,0.55,0.6, max(minor*0.25, major*0.55) * fade);
  vec2 axis = abs(c) / fwidth(c);
  if(axis.y < 1.0) col = vec4(0.9,0.25,0.25,0.9*fade);   // X axis
  if(axis.x < 1.0) col = uPlane2D==1 ? vec4(0.3,0.85,0.3,0.9) : vec4(0.25,0.45,0.95,0.9*fade);
  if(col.a < 0.01) discard;
  FragColor = col;
})";

// ============================================================ state =========
struct MeshCmd { const Mesh* mesh; glm::mat4 model; Material mat; bool shadows; };
struct SpriteCmd { glm::mat4 model; glm::vec4 color; Texture* tex; int order; float depth; bool flip; glm::vec4 uv; };
struct LineVertex { glm::vec3 pos; glm::vec4 color; };
struct SpriteVertex { glm::vec3 pos; glm::vec4 color; glm::vec2 uv; float tex; };

static constexpr int kMaxSprites = 4096;
static constexpr int kMaxLines = 32768;

struct RendererData {
    std::unique_ptr<Shader> mesh, depth, sky, sprite, line, grid;
    std::unique_ptr<ShadowMap> shadow;
    uint32_t emptyVao = 0;
    uint32_t spriteVao = 0, spriteVbo = 0, spriteIbo = 0;
    uint32_t lineVao = 0, lineVbo = 0;
    std::vector<MeshCmd> meshes;
    std::vector<SpriteCmd> sprites;
    std::vector<PointLightData> points;
    std::vector<LineVertex> lines;
    std::vector<SpriteVertex> spriteVerts;
    RenderCamera cam;
    Environment env;
    int vw = 1, vh = 1;
    bool showGrid = false, grid2D = false;
};
static RendererData* R = nullptr;

void Renderer::Init(int shadowMapSize) {
    R = new RendererData();
    R->mesh = std::make_unique<Shader>(kMeshVS, kMeshFS, "mesh");
    R->depth = std::make_unique<Shader>(kDepthVS, kDepthFS, "depth");
    R->sky = std::make_unique<Shader>(kSkyVS, kSkyFS, "sky");
    R->sprite = std::make_unique<Shader>(kSpriteVS, kSpriteFS, "sprite");
    R->line = std::make_unique<Shader>(kLineVS, kLineFS, "line");
    R->grid = std::make_unique<Shader>(kGridVS, kGridFS, "grid");
    R->shadow = std::make_unique<ShadowMap>(shadowMapSize);
    glGenVertexArrays(1, &R->emptyVao);

    // Sprite batch buffers
    glGenVertexArrays(1, &R->spriteVao);
    glGenBuffers(1, &R->spriteVbo);
    glGenBuffers(1, &R->spriteIbo);
    glBindVertexArray(R->spriteVao);
    glBindBuffer(GL_ARRAY_BUFFER, R->spriteVbo);
    glBufferData(GL_ARRAY_BUFFER, kMaxSprites * 4 * sizeof(SpriteVertex), nullptr, GL_DYNAMIC_DRAW);
    std::vector<uint32_t> idx(kMaxSprites * 6);
    for (uint32_t i = 0; i < kMaxSprites; ++i) {
        uint32_t b = i * 4;
        uint32_t q[6] = {b, b + 1, b + 2, b, b + 2, b + 3};
        std::copy(q, q + 6, idx.begin() + i * 6);
    }
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, R->spriteIbo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, idx.size() * 4, idx.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(SpriteVertex), (void*)offsetof(SpriteVertex, pos));
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(SpriteVertex), (void*)offsetof(SpriteVertex, color));
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(SpriteVertex), (void*)offsetof(SpriteVertex, uv));
    glEnableVertexAttribArray(3); glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, sizeof(SpriteVertex), (void*)offsetof(SpriteVertex, tex));

    // Line buffers
    glGenVertexArrays(1, &R->lineVao);
    glGenBuffers(1, &R->lineVbo);
    glBindVertexArray(R->lineVao);
    glBindBuffer(GL_ARRAY_BUFFER, R->lineVbo);
    glBufferData(GL_ARRAY_BUFFER, kMaxLines * sizeof(LineVertex), nullptr, GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(LineVertex), (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(LineVertex), (void*)offsetof(LineVertex, color));
    glBindVertexArray(0);

    R->meshes.reserve(1024);
    R->sprites.reserve(1024);
    R->spriteVerts.reserve(kMaxSprites * 4);
}

void Renderer::Shutdown() {
    if (!R) return;
    glDeleteVertexArrays(1, &R->emptyVao);
    glDeleteVertexArrays(1, &R->spriteVao);
    glDeleteBuffers(1, &R->spriteVbo);
    glDeleteBuffers(1, &R->spriteIbo);
    glDeleteVertexArrays(1, &R->lineVao);
    glDeleteBuffers(1, &R->lineVbo);
    delete R;
    R = nullptr;
}

void Renderer::BeginScene(const RenderCamera& cam, const Environment& env, int w, int h) {
    R->cam = cam;
    R->env = env;
    R->vw = std::max(w, 1);
    R->vh = std::max(h, 1);
    R->meshes.clear();
    R->sprites.clear();
    R->points.clear();
    R->lines.clear();
}

void Renderer::SubmitMesh(const Mesh* mesh, const glm::mat4& t, const Material& m, bool shadows) {
    if (mesh) R->meshes.push_back({mesh, t, m, shadows});
}

void Renderer::SubmitSprite(const glm::mat4& t, const glm::vec4& color, Texture* tex, int order, bool flipX, glm::vec4 uv) {
    float depth = glm::length(glm::vec3(t[3]) - R->cam.position);
    R->sprites.push_back({t, color, tex ? tex : Assets::White(), order, depth, flipX, uv});
}

void Renderer::SubmitPointLight(const PointLightData& l) { if (R->points.size() < 8) R->points.push_back(l); }

void Renderer::DrawLine(const glm::vec3& a, const glm::vec3& b, const glm::vec4& c) {
    if (R->lines.size() + 2 > (size_t)kMaxLines) return;
    R->lines.push_back({a, c});
    R->lines.push_back({b, c});
}

void Renderer::DrawWireBox(const glm::mat4& t, const glm::vec3& he, const glm::vec4& c) {
    glm::vec3 p[8];
    for (int i = 0; i < 8; ++i) {
        glm::vec3 local((i & 1 ? 1 : -1) * he.x, (i & 2 ? 1 : -1) * he.y, (i & 4 ? 1 : -1) * he.z);
        p[i] = glm::vec3(t * glm::vec4(local, 1.0f));
    }
    const int e[12][2] = {{0,1},{2,3},{4,5},{6,7},{0,2},{1,3},{4,6},{5,7},{0,4},{1,5},{2,6},{3,7}};
    for (auto& k : e) DrawLine(p[k[0]], p[k[1]], c);
}

void Renderer::DrawWireSphere(const glm::vec3& center, float r, const glm::vec4& c) {
    const int seg = 32;
    for (int axis = 0; axis < 3; ++axis)
        for (int i = 0; i < seg; ++i) {
            float a0 = glm::two_pi<float>() * i / seg, a1 = glm::two_pi<float>() * (i + 1) / seg;
            auto pt = [&](float a) {
                glm::vec2 q(std::cos(a) * r, std::sin(a) * r);
                if (axis == 0) return center + glm::vec3(q.x, q.y, 0);
                if (axis == 1) return center + glm::vec3(q.x, 0, q.y);
                return center + glm::vec3(0, q.x, q.y);
            };
            DrawLine(pt(a0), pt(a1), c);
        }
}

void Renderer::SetGrid(bool enabled, bool plane2D) { R->showGrid = enabled; R->grid2D = plane2D; }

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

void Renderer::EndScene() {
    auto& env = R->env;
    auto& cam = R->cam;
    glm::mat4 viewProj = cam.projection * cam.view;
    GLint prevFbo = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);
    GLint prevViewport[4];
    glGetIntegerv(GL_VIEWPORT, prevViewport);

    // ---- 1. Shadow pass -----------------------------------------------------
    glm::vec3 sunDir = glm::normalize(glm::length(env.sunDirection) > 0 ? env.sunDirection : glm::vec3(0, -1, 0));
    glm::mat4 lightSpace(1.0f);
    bool doShadows = env.shadows && env.sunIntensity > 0.0f && !R->meshes.empty();
    if (doShadows) {
        float ext = env.shadowDistance;
        float texel = (ext * 2.0f) / R->shadow->Size();
        glm::vec3 focus = cam.position;
        focus = glm::floor(focus / texel) * texel;   // reduce shimmering
        glm::vec3 up = std::abs(sunDir.y) > 0.99f ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0);
        glm::mat4 lv = glm::lookAt(focus - sunDir * ext * 2.0f, focus, up);
        glm::mat4 lp = glm::ortho(-ext, ext, -ext, ext, 0.1f, ext * 5.0f);
        lightSpace = lp * lv;
        R->shadow->Bind();
        glClear(GL_DEPTH_BUFFER_BIT);
        glEnable(GL_DEPTH_TEST);
        glEnable(GL_CULL_FACE);
        glCullFace(GL_FRONT);
        R->depth->Bind();
        R->depth->Set("uLightSpace", lightSpace);
        for (auto& m : R->meshes) {
            if (!m.shadows || m.mat.unlit) continue;
            R->depth->Set("uModel", m.model);
            m.mesh->Draw();
        }
        glCullFace(GL_BACK);
        glBindFramebuffer(GL_FRAMEBUFFER, prevFbo);
        glViewport(prevViewport[0], prevViewport[1], prevViewport[2], prevViewport[3]);
    }

    // ---- 2. Clear + sky ------------------------------------------------------
    glClearColor(env.clearColor.r, env.clearColor.g, env.clearColor.b, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (env.drawSky && !cam.orthographic) {
        glDisable(GL_DEPTH_TEST);
        R->sky->Bind();
        R->sky->Set("uInvViewProj", glm::inverse(viewProj));
        R->sky->Set("uTop", env.skyTop);
        R->sky->Set("uHorizon", env.skyHorizon);
        R->sky->Set("uSunDir", sunDir);
        R->sky->Set("uSunColor", env.sunColor * env.sunIntensity);
        R->sky->Set("uCamPos", cam.position);
        glBindVertexArray(R->emptyVao);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    } else if (env.drawSky) {
        glClearColor(env.skyHorizon.r, env.skyHorizon.g, env.skyHorizon.b, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
    }

    // ---- 3. Opaque meshes ----------------------------------------------------
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    if (!R->meshes.empty()) {
        auto& s = *R->mesh;
        s.Bind();
        s.Set("uViewProj", viewProj);
        s.Set("uLightSpace", lightSpace);
        s.Set("uCamPos", cam.position);
        s.Set("uSunDir", sunDir);
        s.Set("uSunColor", env.sunColor * env.sunIntensity);
        s.Set("uAmbient", env.ambient);
        s.Set("uSkyHorizon", env.drawSky ? env.skyHorizon : env.clearColor);
        s.Set("uFog", env.fogDensity);
        s.Set("uShadows", doShadows ? 1 : 0);
        s.Set("uAlbedo", 0);
        s.Set("uShadow", 1);
        s.Set("uPointCount", (int)R->points.size());
        for (size_t i = 0; i < R->points.size(); ++i) {
            std::string idx = "[" + std::to_string(i) + "]";
            s.Set(("uPointPos" + idx).c_str(), R->points[i].position);
            s.Set(("uPointColor" + idx).c_str(), R->points[i].color * R->points[i].intensity);
            s.Set(("uPointRange" + idx).c_str(), std::max(R->points[i].range, 0.01f));
        }
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, R->shadow->DepthTexture());
        // Sort by texture to reduce state changes.
        std::sort(R->meshes.begin(), R->meshes.end(), [](const MeshCmd& a, const MeshCmd& b) { return a.mat.texture < b.mat.texture; });
        Texture* bound = nullptr;
        bool first = true;
        for (auto& m : R->meshes) {
            Texture* tex = m.mat.texture ? m.mat.texture : Assets::White();
            if (first || tex != bound) { tex->Bind(0); bound = tex; first = false; }
            s.Set("uModel", m.model);
            s.Set("uNormalMat", glm::mat4(glm::transpose(glm::inverse(glm::mat3(m.model)))));
            s.Set("uColor", m.mat.color);
            s.Set("uTiling", m.mat.tiling);
            s.Set("uSpecular", m.mat.specular);
            s.Set("uShininess", std::max(m.mat.shininess, 1.0f));
            s.Set("uEmissive", m.mat.emissive);
            s.Set("uUnlit", m.mat.unlit ? 1 : 0);
            m.mesh->Draw();
        }
    }

    // ---- 4. Grid (editor) ----------------------------------------------------
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    if (R->showGrid) {
        glDisable(GL_CULL_FACE);
        glDepthMask(GL_FALSE);
        R->grid->Bind();
        R->grid->Set("uViewProj", viewProj);
        R->grid->Set("uCamPos", cam.position);
        R->grid->Set("uCenter", glm::floor(cam.position / 10.0f) * 10.0f);
        R->grid->Set("uPlane2D", R->grid2D ? 1 : 0);
        Assets::GetMesh("Plane")->Draw();
        glDepthMask(GL_TRUE);
    }

    // ---- 5. Sprites (alpha blended, sorted back to front) --------------------
    if (!R->sprites.empty()) {
        glDisable(GL_CULL_FACE);
        glDepthMask(GL_FALSE);
        std::stable_sort(R->sprites.begin(), R->sprites.end(), [](const SpriteCmd& a, const SpriteCmd& b) {
            if (a.order != b.order) return a.order < b.order;
            return a.depth > b.depth;
        });
        R->sprite->Bind();
        R->sprite->Set("uViewProj", viewProj);
        for (int i = 0; i < 8; ++i) R->sprite->Set(("uTex[" + std::to_string(i) + "]").c_str(), i);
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
            const glm::vec2 uvs[4] = {{u0,v0},{u1,v0},{u1,v1},{u0,v1}};
            for (int k = 0; k < 4; ++k)
                R->spriteVerts.push_back({glm::vec3(sp.model * corners[k]), sp.color, uvs[k], (float)slot});
            Stats().sprites++;
        }
        FlushSprites(slots);
        glDepthMask(GL_TRUE);
    }

    // ---- 6. Debug lines ------------------------------------------------------
    if (!R->lines.empty()) {
        glDisable(GL_DEPTH_TEST);
        R->line->Bind();
        R->line->Set("uViewProj", viewProj);
        glBindVertexArray(R->lineVao);
        glBindBuffer(GL_ARRAY_BUFFER, R->lineVbo);
        glBufferSubData(GL_ARRAY_BUFFER, 0, R->lines.size() * sizeof(LineVertex), R->lines.data());
        glDrawArrays(GL_LINES, 0, (GLsizei)R->lines.size());
        Stats().drawCalls++;
        glEnable(GL_DEPTH_TEST);
    }
    glDisable(GL_BLEND);
    glBindVertexArray(0);
}

} // namespace ember
