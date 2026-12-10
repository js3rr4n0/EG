#include "ember/Graphics.h"
#include "ember/Core.h"

#include <glad/gl.h>
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtc/constants.hpp>
#include <cmath>
#include <fstream>
#include <tuple>
#include <sstream>
#include <map>

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

namespace ember {

// ---------------------------------------------------------------- Shader ----
static uint32_t Compile(GLenum type, const char* src, const char* name) {
    uint32_t s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    int ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[2048];
        glGetShaderInfoLog(s, sizeof(log), nullptr, log);
        EMBER_ERROR("Shader '%s' (%s) failed:\n%s", name, type == GL_VERTEX_SHADER ? "vs" : "fs", log);
    }
    return s;
}

Shader::Shader(const char* vs, const char* fs, const char* name) {
    uint32_t v = Compile(GL_VERTEX_SHADER, vs, name);
    uint32_t f = Compile(GL_FRAGMENT_SHADER, fs, name);
    m_id = glCreateProgram();
    glAttachShader(m_id, v);
    glAttachShader(m_id, f);
    glLinkProgram(m_id);
    int ok = 0;
    glGetProgramiv(m_id, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[2048];
        glGetProgramInfoLog(m_id, sizeof(log), nullptr, log);
        EMBER_ERROR("Shader '%s' link failed:\n%s", name, log);
    }
    glDeleteShader(v);
    glDeleteShader(f);
}
Shader::~Shader() { glDeleteProgram(m_id); }
void Shader::Bind() const { glUseProgram(m_id); }
int Shader::Loc(const char* name) {
    auto it = m_locs.find(name);
    if (it != m_locs.end()) return it->second;
    int l = glGetUniformLocation(m_id, name);
    m_locs.emplace(name, l);
    return l;
}
void Shader::Set(const char* n, int v) { glUniform1i(Loc(n), v); }
void Shader::Set(const char* n, float v) { glUniform1f(Loc(n), v); }
void Shader::Set(const char* n, const glm::vec2& v) { glUniform2fv(Loc(n), 1, glm::value_ptr(v)); }
void Shader::Set(const char* n, const glm::vec3& v) { glUniform3fv(Loc(n), 1, glm::value_ptr(v)); }
void Shader::Set(const char* n, const glm::vec4& v) { glUniform4fv(Loc(n), 1, glm::value_ptr(v)); }
void Shader::Set(const char* n, const glm::mat4& v) { glUniformMatrix4fv(Loc(n), 1, GL_FALSE, glm::value_ptr(v)); }

// ------------------------------------------------------------------ Mesh ----
Mesh::Mesh(const std::vector<Vertex>& v, const std::vector<uint32_t>& idx) : m_count((uint32_t)idx.size()) {
    if (!v.empty()) {
        boundsMin = boundsMax = v[0].position;
        for (auto& p : v) { boundsMin = glm::min(boundsMin, p.position); boundsMax = glm::max(boundsMax, p.position); }
    }
    glGenVertexArrays(1, &m_vao);
    glGenBuffers(1, &m_vbo);
    glGenBuffers(1, &m_ibo);
    glBindVertexArray(m_vao);
    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    glBufferData(GL_ARRAY_BUFFER, v.size() * sizeof(Vertex), v.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, idx.size() * sizeof(uint32_t), idx.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, position));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, normal));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, uv));
    glBindVertexArray(0);
}
Mesh::~Mesh() {
    glDeleteBuffers(1, &m_vbo);
    glDeleteBuffers(1, &m_ibo);
    glDeleteVertexArrays(1, &m_vao);
}
void Mesh::Draw() const {
    glBindVertexArray(m_vao);
    glDrawElements(GL_TRIANGLES, m_count, GL_UNSIGNED_INT, nullptr);
    Stats().drawCalls++;
    Stats().triangles += m_count / 3;
}

// --------------------------------------------------------------- Texture ----
Texture::Texture(int w, int h, const uint8_t* rgba, bool pixelArt) : m_w(w), m_h(h) {
    glGenTextures(1, &m_id);
    glBindTexture(GL_TEXTURE_2D, m_id);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    if (pixelArt) {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    } else {
        glGenerateMipmap(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    }
}
Texture::~Texture() { glDeleteTextures(1, &m_id); }
void Texture::Bind(int slot) const { glActiveTexture(GL_TEXTURE0 + slot); glBindTexture(GL_TEXTURE_2D, m_id); }

std::shared_ptr<Texture> Texture::Load(const std::string& path, bool pixelArt) {
    int w, h, c;
    stbi_set_flip_vertically_on_load(1);
    uint8_t* data = stbi_load(AssetPath(path).c_str(), &w, &h, &c, 4);
    if (!data) { EMBER_WARN("Could not load texture '%s'", path.c_str()); return nullptr; }
    auto tex = std::make_shared<Texture>(w, h, data, pixelArt);
    stbi_image_free(data);
    return tex;
}

// ----------------------------------------------------------- Framebuffer ----
Framebuffer::Framebuffer(int w, int h) : m_w(w), m_h(h) { Create(); }
Framebuffer::~Framebuffer() { Destroy(); }
void Framebuffer::Create() {
    glGenFramebuffers(1, &m_fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, m_fbo);
    glGenTextures(1, &m_color);
    glBindTexture(GL_TEXTURE_2D, m_color);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, m_w, m_h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_color, 0);
    glGenRenderbuffers(1, &m_depth);
    glBindRenderbuffer(GL_RENDERBUFFER, m_depth);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, m_w, m_h);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, m_depth);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) EMBER_ERROR("Framebuffer incomplete");
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}
void Framebuffer::Destroy() {
    glDeleteFramebuffers(1, &m_fbo);
    glDeleteTextures(1, &m_color);
    glDeleteRenderbuffers(1, &m_depth);
}
void Framebuffer::Resize(int w, int h) {
    if (w <= 0 || h <= 0 || (w == m_w && h == m_h)) return;
    m_w = w; m_h = h;
    Destroy();
    Create();
}
void Framebuffer::Bind() const { glBindFramebuffer(GL_FRAMEBUFFER, m_fbo); glViewport(0, 0, m_w, m_h); }
void Framebuffer::BindDefault(int w, int h) { glBindFramebuffer(GL_FRAMEBUFFER, 0); glViewport(0, 0, w, h); }

// ------------------------------------------------------------- ShadowMap ----
ShadowMap::ShadowMap(int size) : m_size(size) {
    glGenFramebuffers(1, &m_fbo);
    glGenTextures(1, &m_depth);
    glBindTexture(GL_TEXTURE_2D, m_depth);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, size, size, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    float border[] = {1, 1, 1, 1};
    glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, border);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glBindFramebuffer(GL_FRAMEBUFFER, m_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, m_depth, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}
ShadowMap::~ShadowMap() { glDeleteFramebuffers(1, &m_fbo); glDeleteTextures(1, &m_depth); }
void ShadowMap::Bind() const { glBindFramebuffer(GL_FRAMEBUFFER, m_fbo); glViewport(0, 0, m_size, m_size); }

// ----------------------------------------------------------- Primitives -----
static std::unique_ptr<Mesh> MakeCube() {
    std::vector<Vertex> v;
    std::vector<uint32_t> i;
    const glm::vec3 n[6] = {{0,0,1},{0,0,-1},{1,0,0},{-1,0,0},{0,1,0},{0,-1,0}};
    for (int f = 0; f < 6; ++f) {
        glm::vec3 N = n[f];
        glm::vec3 U = glm::abs(N.y) > 0.5f ? glm::vec3(1,0,0) : glm::vec3(0,1,0);
        glm::vec3 R = glm::cross(U, N);
        uint32_t base = (uint32_t)v.size();
        const glm::vec2 c[4] = {{-1,-1},{1,-1},{1,1},{-1,1}};
        for (auto& k : c) v.push_back({(N + R * k.x + U * k.y) * 0.5f, N, (k + 1.0f) * 0.5f});
        i.insert(i.end(), {base, base+1, base+2, base, base+2, base+3});
    }
    return std::make_unique<Mesh>(v, i);
}

static std::unique_ptr<Mesh> MakeSphere(int seg = 24, int rings = 16) {
    std::vector<Vertex> v;
    std::vector<uint32_t> i;
    for (int r = 0; r <= rings; ++r) {
        float phi = glm::pi<float>() * r / rings;
        for (int s = 0; s <= seg; ++s) {
            float th = glm::two_pi<float>() * s / seg;
            glm::vec3 p(std::sin(phi) * std::cos(th), std::cos(phi), std::sin(phi) * std::sin(th));
            v.push_back({p * 0.5f, p, {(float)s / seg, 1.0f - (float)r / rings}});
        }
    }
    for (int r = 0; r < rings; ++r)
        for (int s = 0; s < seg; ++s) {
            uint32_t a = r * (seg + 1) + s, b = a + seg + 1;
            i.insert(i.end(), {a, a + 1, b, b, a + 1, b + 1});
        }
    return std::make_unique<Mesh>(v, i);
}

static std::unique_ptr<Mesh> MakePlane() {
    std::vector<Vertex> v = {
        {{-0.5f,0,-0.5f},{0,1,0},{0,0}}, {{-0.5f,0,0.5f},{0,1,0},{0,1}},
        {{0.5f,0,0.5f},{0,1,0},{1,1}},   {{0.5f,0,-0.5f},{0,1,0},{1,0}}};
    return std::make_unique<Mesh>(v, std::vector<uint32_t>{0,1,2,0,2,3});
}

static std::unique_ptr<Mesh> MakeQuad() {
    std::vector<Vertex> v = {
        {{-0.5f,-0.5f,0},{0,0,1},{0,0}}, {{0.5f,-0.5f,0},{0,0,1},{1,0}},
        {{0.5f,0.5f,0},{0,0,1},{1,1}},   {{-0.5f,0.5f,0},{0,0,1},{0,1}}};
    return std::make_unique<Mesh>(v, std::vector<uint32_t>{0,1,2,0,2,3});
}

static std::unique_ptr<Mesh> MakeCylinder(int seg = 24) {
    std::vector<Vertex> v;
    std::vector<uint32_t> i;
    for (int s = 0; s <= seg; ++s) {  // side
        float th = glm::two_pi<float>() * s / seg;
        glm::vec3 n(std::cos(th), 0, std::sin(th));
        v.push_back({n * 0.5f + glm::vec3(0,-0.5f,0), n, {(float)s/seg, 0}});
        v.push_back({n * 0.5f + glm::vec3(0, 0.5f,0), n, {(float)s/seg, 1}});
    }
    for (int s = 0; s < seg; ++s) {
        uint32_t a = s * 2;
        i.insert(i.end(), {a, a + 1, a + 2, a + 2, a + 1, a + 3});
    }
    for (int cap = 0; cap < 2; ++cap) {
        float y = cap ? 0.5f : -0.5f;
        glm::vec3 N(0, cap ? 1.0f : -1.0f, 0);
        uint32_t center = (uint32_t)v.size();
        v.push_back({{0,y,0}, N, {0.5f,0.5f}});
        for (int s = 0; s <= seg; ++s) {
            float th = glm::two_pi<float>() * s / seg;
            v.push_back({{std::cos(th)*0.5f, y, std::sin(th)*0.5f}, N, {std::cos(th)*0.5f+0.5f, std::sin(th)*0.5f+0.5f}});
        }
        for (int s = 0; s < seg; ++s) {
            if (cap) i.insert(i.end(), {center, center + 2 + s, center + 1 + s});
            else     i.insert(i.end(), {center, center + 1 + s, center + 2 + s});
        }
    }
    return std::make_unique<Mesh>(v, i);
}

// Minimal Wavefront OBJ loader (positions, normals, uvs, triangulated faces).
static std::unique_ptr<Mesh> LoadObj(const std::string& path) {
    std::ifstream f(AssetPath(path));
    if (!f) { EMBER_WARN("Could not open mesh '%s'", path.c_str()); return nullptr; }
    std::vector<glm::vec3> P, N;
    std::vector<glm::vec2> T;
    std::vector<Vertex> verts;
    std::vector<uint32_t> idx;
    std::map<std::tuple<int,int,int>, uint32_t> cache;
    std::string line;
    while (std::getline(f, line)) {
        std::istringstream ss(line);
        std::string tag;
        ss >> tag;
        if (tag == "v") { glm::vec3 p; ss >> p.x >> p.y >> p.z; P.push_back(p); }
        else if (tag == "vn") { glm::vec3 n; ss >> n.x >> n.y >> n.z; N.push_back(n); }
        else if (tag == "vt") { glm::vec2 t; ss >> t.x >> t.y; T.push_back(t); }
        else if (tag == "f") {
            std::vector<uint32_t> face;
            std::string tok;
            while (ss >> tok) {
                int pi = 0, ti = 0, ni = 0;
                std::sscanf(tok.c_str(), "%d/%d/%d", &pi, &ti, &ni);
                if (tok.find("//") != std::string::npos) std::sscanf(tok.c_str(), "%d//%d", &pi, &ni);
                auto key = std::make_tuple(pi, ti, ni);
                auto it = cache.find(key);
                if (it == cache.end()) {
                    Vertex vx{};
                    if (pi > 0 && pi <= (int)P.size()) vx.position = P[pi - 1];
                    if (ti > 0 && ti <= (int)T.size()) vx.uv = T[ti - 1];
                    if (ni > 0 && ni <= (int)N.size()) vx.normal = N[ni - 1];
                    it = cache.emplace(key, (uint32_t)verts.size()).first;
                    verts.push_back(vx);
                }
                face.push_back(it->second);
            }
            for (size_t k = 2; k < face.size(); ++k) idx.insert(idx.end(), {face[0], face[k - 1], face[k]});
        }
    }
    if (N.empty()) { // generate flat-ish normals
        for (size_t k = 0; k + 2 < idx.size(); k += 3) {
            auto& a = verts[idx[k]]; auto& b = verts[idx[k+1]]; auto& c = verts[idx[k+2]];
            glm::vec3 n = glm::normalize(glm::cross(b.position - a.position, c.position - a.position));
            a.normal += n; b.normal += n; c.normal += n;
        }
        for (auto& v : verts) v.normal = glm::length(v.normal) > 0 ? glm::normalize(v.normal) : glm::vec3(0,1,0);
    }
    return std::make_unique<Mesh>(verts, idx);
}

// ---------------------------------------------------------------- Assets ----
static std::unordered_map<std::string, std::unique_ptr<Mesh>> g_meshes;
static std::unordered_map<std::string, std::shared_ptr<Texture>> g_textures;
static std::unique_ptr<Texture> g_white;
static std::vector<std::string> g_meshNames = {"Cube", "Sphere", "Plane", "Quad", "Cylinder"};

void Assets::Init() {
    g_meshes["Cube"] = MakeCube();
    g_meshes["Sphere"] = MakeSphere();
    g_meshes["Plane"] = MakePlane();
    g_meshes["Quad"] = MakeQuad();
    g_meshes["Cylinder"] = MakeCylinder();
    uint8_t white[4] = {255, 255, 255, 255};
    g_white = std::make_unique<Texture>(1, 1, white, true);
}
void Assets::Shutdown() { g_meshes.clear(); g_textures.clear(); g_white.reset(); }
Mesh* Assets::GetMesh(const std::string& name) {
    auto it = g_meshes.find(name);
    if (it != g_meshes.end()) return it->second.get();
    if (name.size() > 4 && name.substr(name.size() - 4) == ".obj") {
        auto m = LoadObj(name);
        Mesh* raw = m.get();
        g_meshes[name] = std::move(m);
        if (raw) g_meshNames.push_back(name);
        return raw;
    }
    return g_meshes["Cube"].get();
}
const std::vector<std::string>& Assets::MeshNames() { return g_meshNames; }
std::shared_ptr<Texture> Assets::GetTexture(const std::string& path, bool pixelArt) {
    if (path.empty()) return nullptr;
    std::string key = path + (pixelArt ? "#px" : "");
    auto it = g_textures.find(key);
    if (it != g_textures.end()) return it->second;
    auto t = Texture::Load(path, pixelArt);
    g_textures[key] = t;   // cache misses too, so we don't retry every frame
    return t;
}
Texture* Assets::White() { return g_white.get(); }

} // namespace ember
