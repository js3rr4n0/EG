#include <set>
#include "ember/Graphics.h"
#include "ember/Core.h"

#include <glad/gl.h>
#include <glm/gtc/type_ptr.hpp>
#include <algorithm>
#include <cmath>
#include <cstring>

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

namespace ember {

static bool g_gpuReady = false;
bool GpuReady() { return g_gpuReady; }
void SetGpuReady(bool r) { g_gpuReady = r; }

// ---------------------------------------------------------------- Shader ----
static std::string Inject(const std::string& src, const std::vector<std::string>& defines) {
    std::string head = "#version 330 core\n";
    for (auto& d : defines) head += "#define " + d + "\n";
    std::string body = src;
    if (body.rfind("#version", 0) == 0) body = body.substr(body.find('\n') + 1);
    return head + body;
}

static uint32_t Compile(GLenum type, const std::string& src, const char* name, bool& ok) {
    uint32_t s = glCreateShader(type);
    const char* c = src.c_str();
    glShaderSource(s, 1, &c, nullptr);
    glCompileShader(s);
    int status = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &status);
    if (!status) {
        char log[4096];
        glGetShaderInfoLog(s, sizeof(log), nullptr, log);
        EMBER_ERROR("Shader '%s' (%s) failed:\n%s", name, type == GL_VERTEX_SHADER ? "vs" : "fs", log);
        ok = false;
    }
    return s;
}

Shader::Shader(const std::string& vs, const std::string& fs, const char* name, const std::vector<std::string>& defines) {
    uint32_t v = Compile(GL_VERTEX_SHADER, Inject(vs, defines), name, m_ok);
    uint32_t f = Compile(GL_FRAGMENT_SHADER, Inject(fs, defines), name, m_ok);
    m_id = glCreateProgram();
    glAttachShader(m_id, v);
    glAttachShader(m_id, f);
    glLinkProgram(m_id);
    int ok = 0;
    glGetProgramiv(m_id, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[4096];
        glGetProgramInfoLog(m_id, sizeof(log), nullptr, log);
        EMBER_ERROR("Shader '%s' link failed:\n%s", name, log);
        m_ok = false;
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
void Shader::SetArray(const char* n, const glm::mat4* v, int c) { glUniformMatrix4fv(Loc(n), c, GL_FALSE, glm::value_ptr(v[0])); }
void Shader::SetArray(const char* n, const glm::vec4* v, int c) { glUniform4fv(Loc(n), c, glm::value_ptr(v[0])); }
void Shader::SetArray(const char* n, const float* v, int c) { glUniform1fv(Loc(n), c, v); }
void Shader::SetArray(const char* n, const glm::vec2* v, int c) { glUniform2fv(Loc(n), c, glm::value_ptr(v[0])); }
void Shader::Set(const char* n, const glm::mat2& v) { glUniformMatrix2fv(Loc(n), 1, GL_FALSE, glm::value_ptr(v)); }
void Shader::Set(const char* n, const glm::mat3& v) { glUniformMatrix3fv(Loc(n), 1, GL_FALSE, glm::value_ptr(v)); }

// ------------------------------------------------------------------ Mesh ----
static uint32_t g_instanceVbo = 0;
static size_t g_instanceCapacity = 0;

static void EnsureInstanceBuffer() {
    if (g_instanceVbo) return;
    glGenBuffers(1, &g_instanceVbo);
    glBindBuffer(GL_ARRAY_BUFFER, g_instanceVbo);
    g_instanceCapacity = 4096;
    glBufferData(GL_ARRAY_BUFFER, g_instanceCapacity * sizeof(InstanceData), nullptr, GL_STREAM_DRAW);
}

void Mesh::UploadInstances(const InstanceData* data, int count) {
    EnsureInstanceBuffer();
    glBindBuffer(GL_ARRAY_BUFFER, g_instanceVbo);
    while (g_instanceCapacity < (size_t)count) g_instanceCapacity *= 2;
    glBufferData(GL_ARRAY_BUFFER, g_instanceCapacity * sizeof(InstanceData), nullptr, GL_STREAM_DRAW);  // orphan
    glBufferSubData(GL_ARRAY_BUFFER, 0, (size_t)count * sizeof(InstanceData), data);
}

void Mesh::UpdateVertices(const std::vector<Vertex>& v) {
    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    glBufferData(GL_ARRAY_BUFFER, v.size() * sizeof(Vertex), v.data(), GL_DYNAMIC_DRAW);   // orphan + refill
    if (!v.empty()) {
        boundsMin = boundsMax = v[0].position;
        for (auto& p : v) { boundsMin = glm::min(boundsMin, p.position); boundsMax = glm::max(boundsMax, p.position); }
        boundsRadius = glm::length(boundsMax - boundsMin) * 0.5f;
    }
}

Mesh::Mesh(const std::vector<Vertex>& v, const std::vector<uint32_t>& idx,
           const std::vector<glm::u16vec4>* joints, const std::vector<glm::vec4>* weights)
    : m_count((uint32_t)idx.size()) {
    if (!v.empty()) {
        boundsMin = boundsMax = v[0].position;
        for (auto& p : v) { boundsMin = glm::min(boundsMin, p.position); boundsMax = glm::max(boundsMax, p.position); }
        boundsRadius = glm::length(boundsMax - boundsMin) * 0.5f;
    }
    EnsureInstanceBuffer();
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
    if (joints && weights && joints->size() == v.size() && weights->size() == v.size()) {
        m_skinned = true;
        struct SkinV { glm::u16vec4 j; glm::vec4 w; };
        std::vector<SkinV> sv(v.size());
        for (size_t i = 0; i < v.size(); ++i) sv[i] = {(*joints)[i], (*weights)[i]};
        glGenBuffers(1, &m_skinVbo);
        glBindBuffer(GL_ARRAY_BUFFER, m_skinVbo);
        glBufferData(GL_ARRAY_BUFFER, sv.size() * sizeof(SkinV), sv.data(), GL_STATIC_DRAW);
        glEnableVertexAttribArray(3);
        glVertexAttribIPointer(3, 4, GL_UNSIGNED_SHORT, sizeof(SkinV), (void*)offsetof(SkinV, j));
        glEnableVertexAttribArray(4);
        glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, sizeof(SkinV), (void*)offsetof(SkinV, w));
    }
    // Per-instance attributes: model matrix (5..8) + tint (9)
    glBindBuffer(GL_ARRAY_BUFFER, g_instanceVbo);
    for (int c = 0; c < 4; ++c) {
        glEnableVertexAttribArray(5 + c);
        glVertexAttribPointer(5 + c, 4, GL_FLOAT, GL_FALSE, sizeof(InstanceData), (void*)(sizeof(glm::vec4) * c));
        glVertexAttribDivisor(5 + c, 1);
    }
    glEnableVertexAttribArray(9);
    glVertexAttribPointer(9, 4, GL_FLOAT, GL_FALSE, sizeof(InstanceData), (void*)offsetof(InstanceData, tint));
    glVertexAttribDivisor(9, 1);
    glBindVertexArray(0);
}

Mesh::~Mesh() {
    glDeleteBuffers(1, &m_vbo);
    glDeleteBuffers(1, &m_ibo);
    if (m_skinVbo) glDeleteBuffers(1, &m_skinVbo);
    glDeleteVertexArrays(1, &m_vao);
}

void Mesh::DrawInstanced(int count) const {
    if (count <= 0) return;
    glBindVertexArray(m_vao);
    glDrawElementsInstanced(GL_TRIANGLES, m_count, GL_UNSIGNED_INT, nullptr, count);
    Stats().drawCalls++;
    Stats().triangles += m_count / 3 * count;
}

// --------------------------------------------------------------- Texture ----
static void FormatInfo(TextureFormat f, GLint& internal, GLenum& format, GLenum& type) {
    switch (f) {
        case TextureFormat::RGBA8:   internal = GL_RGBA8;   format = GL_RGBA; type = GL_UNSIGNED_BYTE; break;
        case TextureFormat::RGBA16F: internal = GL_RGBA16F; format = GL_RGBA; type = GL_FLOAT; break;
        case TextureFormat::RG16F:   internal = GL_RG16F;   format = GL_RG;   type = GL_FLOAT; break;
        case TextureFormat::R32F:    internal = GL_R32F;    format = GL_RED;  type = GL_FLOAT; break;
        case TextureFormat::RG32F:   internal = GL_RG32F;   format = GL_RG;   type = GL_FLOAT; break;
        case TextureFormat::Depth:   internal = GL_DEPTH_COMPONENT24; format = GL_DEPTH_COMPONENT; type = GL_FLOAT; break;
    }
}

static std::set<Texture*> g_mipTextures;
static int g_aniso = 8;
static void ApplyAniso(uint32_t id) {
    static float maxAniso = -1.0f;
    if (maxAniso < 0.0f) { maxAniso = 0.0f; glGetFloatv(0x84FF, &maxAniso); if (glGetError() != GL_NO_ERROR) maxAniso = 0.0f; }
    if (maxAniso <= 1.0f) return;
    GLint prev = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev);
    glBindTexture(GL_TEXTURE_2D, id);
    glTexParameterf(GL_TEXTURE_2D, 0x84FE, std::min((float)g_aniso, maxAniso));
    glBindTexture(GL_TEXTURE_2D, prev);
    glGetError();
}

Texture::Texture(int w, int h, const uint8_t* rgba, bool pixelArt, bool) : m_w(w), m_h(h) {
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
        // Anisotropic filtering (GL 4.6 core / EXT_texture_filter_anisotropic); changeable at runtime
        ApplyAniso(m_id);
        g_mipTextures.insert(this);
    }
    if (rgba) for (int i = 3; i < w * h * 4; i += 4) if (rgba[i] < 250) { hasAlpha = true; break; }
}

Texture::Texture(int w, int h, TextureFormat f, bool linear, const void* data) : m_w(w), m_h(h), m_format(f) {
    GLint internal; GLenum format, type;
    FormatInfo(f, internal, format, type);
    glGenTextures(1, &m_id);
    glBindTexture(GL_TEXTURE_2D, m_id);
    glTexImage2D(GL_TEXTURE_2D, 0, internal, w, h, 0, format, type, data);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, linear ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, linear ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

Texture::~Texture() { g_mipTextures.erase(this); glDeleteTextures(1, &m_id); }
void Texture::SetAnisotropy(int level) {
    g_aniso = std::max(1, level);
    for (Texture* t : g_mipTextures) ApplyAniso(t->m_id);
}
void Texture::Bind(int slot) const { glActiveTexture(GL_TEXTURE0 + slot); glBindTexture(GL_TEXTURE_2D, m_id); }
void Texture::Update(const void* data) {
    GLint internal; GLenum format, type;
    FormatInfo(m_format, internal, format, type);
    glBindTexture(GL_TEXTURE_2D, m_id);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, m_w, m_h, format, type, data);
}

std::shared_ptr<Texture> Texture::Load(const std::string& path, bool pixelArt) {
    int w, h, c;
    stbi_set_flip_vertically_on_load(1);
    uint8_t* data = stbi_load(AssetPath(path).c_str(), &w, &h, &c, 4);
    if (!data) { EMBER_WARN("Could not load texture '%s'", path.c_str()); return nullptr; }
    auto tex = std::make_shared<Texture>(w, h, data, pixelArt);
    stbi_image_free(data);
    return tex;
}

std::shared_ptr<Texture> Texture::LoadFromMemory(const uint8_t* bytes, size_t size, const std::string& name) {
    int w, h, c;
    stbi_set_flip_vertically_on_load(0);   // glTF/FBX already use top-left UVs (we flip v at import)
    uint8_t* data = stbi_load_from_memory(bytes, (int)size, &w, &h, &c, 4);
    if (!data) { EMBER_WARN("Could not decode texture '%s'", name.c_str()); return nullptr; }
    auto tex = std::make_shared<Texture>(w, h, data, false);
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

// ---------------------------------------------------------- RenderTarget ----
RenderTarget::RenderTarget(int w, int h, TextureFormat color, bool depth, bool linear)
    : m_w(std::max(w, 1)), m_h(std::max(h, 1)), m_format(color), m_hasDepth(depth), m_linear(linear) { Create(); }
RenderTarget::~RenderTarget() { Destroy(); }
void RenderTarget::Create() {
    glGenFramebuffers(1, &m_fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, m_fbo);
    GLint internal; GLenum format, type;
    FormatInfo(m_format, internal, format, type);
    glGenTextures(1, &m_color);
    glBindTexture(GL_TEXTURE_2D, m_color);
    glTexImage2D(GL_TEXTURE_2D, 0, internal, m_w, m_h, 0, format, type, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, m_linear ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, m_linear ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_color, 0);
    m_extra.clear();
    for (size_t i = 0; i < m_extraFormats.size(); ++i) {
        GLint ei; GLenum ef, et;
        FormatInfo(m_extraFormats[i], ei, ef, et);
        uint32_t t = 0;
        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D, t);
        glTexImage2D(GL_TEXTURE_2D, 0, ei, m_w, m_h, 0, ef, et, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1 + (GLenum)i, GL_TEXTURE_2D, t, 0);
        m_extra.push_back(t);
    }
    {
        GLenum bufs[1] = {GL_COLOR_ATTACHMENT0};
        glDrawBuffers(1, bufs);
    }
    if (m_hasDepth) {
        glGenTextures(1, &m_depth);
        glBindTexture(GL_TEXTURE_2D, m_depth);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH24_STENCIL8, m_w, m_h, 0, GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D, m_depth, 0);
    }
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) EMBER_ERROR("RenderTarget incomplete");
}
void RenderTarget::Destroy() {
    glDeleteFramebuffers(1, &m_fbo);
    glDeleteTextures(1, &m_color);
    for (uint32_t t : m_extra) glDeleteTextures(1, &t);
    m_extra.clear();
    if (m_depth) glDeleteTextures(1, &m_depth);
    m_depth = 0;
}
void RenderTarget::Resize(int w, int h) {
    w = std::max(w, 1); h = std::max(h, 1);
    if (w == m_w && h == m_h) return;
    m_w = w; m_h = h;
    Destroy();
    Create();
}
void RenderTarget::Bind() const { glBindFramebuffer(GL_FRAMEBUFFER, m_fbo); glViewport(0, 0, m_w, m_h); }
void RenderTarget::SetExtraColors(const std::vector<TextureFormat>& formats) {
    if (formats == m_extraFormats) return;
    m_extraFormats = formats;
    Destroy();
    Create();
}
void RenderTarget::DrawBuffers(int count) const {
    GLenum bufs[4] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1, GL_COLOR_ATTACHMENT2, GL_COLOR_ATTACHMENT3};
    count = std::max(1, std::min(count, 1 + (int)m_extra.size()));
    glDrawBuffers(count, bufs);
}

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

} // namespace ember
