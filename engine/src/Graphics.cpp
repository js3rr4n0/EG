#include <cstdlib>
#include <set>
#include <filesystem>
#include <fstream>
#include <map>
#include "ember/Graphics.h"
#include "ember/Core.h"

#include <glad/gl.h>
#include <glm/gtc/type_ptr.hpp>
#include <algorithm>
#include <cmath>
#include <cstring>

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>
#define STB_DXT_IMPLEMENTATION
#include <stb_dxt.h>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <cstdio>
#include <sstream>

namespace ember {

static bool g_gpuReady = false;
bool GpuReady() { return g_gpuReady; }
void SetGpuReady(bool r) { g_gpuReady = r; }

// ---------------------------------------------------------------- Shader ----
static std::string Inject(const std::string& src, const std::vector<std::string>& defines) {
#ifdef EMBER_GLES
    std::string head = "#version 300 es\nprecision highp float; precision highp int; precision highp sampler2D; precision highp sampler3D; "
                       "precision highp sampler2DShadow;\n#define EMBER_ES 1\n";
#else
    std::string head = "#version 330 core\n";
#endif
    for (auto& d : defines) head += "#define " + d + "\n";
    std::string body = src;
    if (body.rfind("#version", 0) == 0) body = body.substr(body.find('\n') + 1);
    return head + body;
}

static std::string g_shaderError;
const std::string& Shader::LastError() { return g_shaderError; }
void Shader::ClearError() { g_shaderError.clear(); }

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
        g_shaderError = log;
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
    static const bool measure = std::getenv("EMBER_GPU_LIMITS") != nullptr;   // how much of a phone's room each shader takes (Adreno: 224 rows, 16 pictures)
    if (ok && measure) {
        GLint n = 0; int rows = 0, loose = 0, pictures = 0;
        glGetProgramiv(m_id, GL_ACTIVE_UNIFORMS, &n);
        for (GLint i = 0; i < n; ++i) {
            char u[128]; GLint size = 0, block = -1; GLenum type = 0;
            glGetActiveUniform(m_id, (GLuint)i, sizeof(u), nullptr, &size, &type, u);
            GLuint at = (GLuint)i;
            glGetActiveUniformsiv(m_id, 1, &at, GL_UNIFORM_BLOCK_INDEX, &block);
            if (block >= 0) continue;
            if (type == GL_FLOAT_MAT4) rows += 4 * size;
            else if (type == GL_FLOAT_MAT3) rows += 3 * size;
            else if (type == GL_FLOAT || type == GL_INT || type == GL_BOOL) { if (size > 1) rows += size; else ++loose; }
            else if (type == GL_FLOAT_VEC2 || type == GL_FLOAT_VEC3 || type == GL_FLOAT_VEC4 || type == GL_INT_VEC2 || type == GL_INT_VEC3 || type == GL_INT_VEC4) rows += size;
            else pictures += size;
        }
        EMBER_INFO("LIMITS %-24s rows %3d  pictures %2d", name, rows + (loose + 3) / 4, pictures);
    }
#ifdef EMBER_GLES
    if (uint32_t b = glGetUniformBlockIndex(m_id, "Bones"); b != GL_INVALID_INDEX) glUniformBlockBinding(m_id, b, 1);
#endif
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
void Shader::SetArray(const char* n, const glm::mat4* v, int c) {
#ifdef EMBER_GLES
    // Phones only promise 256 uniform vectors: the bones of a character go through a uniform block instead.
    if (!std::strcmp(n, "uBones")) {
        static uint32_t ring[64] = {};
        static int next = 0;
        if (!ring[0]) glGenBuffers(64, ring);
        next = (next + 1) % 64;
        glBindBuffer(GL_UNIFORM_BUFFER, ring[next]);
        glBufferData(GL_UNIFORM_BUFFER, 96 * sizeof(glm::mat4), nullptr, GL_STREAM_DRAW);
        glBufferSubData(GL_UNIFORM_BUFFER, 0, (size_t)std::min(c, 96) * sizeof(glm::mat4), glm::value_ptr(v[0]));
        glBindBufferBase(GL_UNIFORM_BUFFER, 1, ring[next]);
        return;
    }
#endif
    glUniformMatrix4fv(Loc(n), c, GL_FALSE, glm::value_ptr(v[0]));
}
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

static uint64_t g_meshUid = 0;

static void ReadBuffer(size_t bytes, void* to) {   // from the buffer bound to GL_COPY_READ_BUFFER
    if (!bytes) return;
#ifdef EMBER_GLES
    if (void* p = glMapBufferRange(GL_COPY_READ_BUFFER, 0, (GLsizeiptr)bytes, GL_MAP_READ_BIT)) {
        std::memcpy(to, p, bytes);
        glUnmapBuffer(GL_COPY_READ_BUFFER);
    }
#else
    glGetBufferSubData(GL_COPY_READ_BUFFER, 0, (GLsizeiptr)bytes, to);
#endif
}

bool Mesh::ReadBack(std::vector<Vertex>& v, std::vector<uint32_t>& idx, std::vector<glm::u16vec4>* joints,
                    std::vector<glm::vec4>* weights) const {
    if (!m_vbo || !m_ibo || m_count == 0) return false;
    GLint size = 0;
    glBindBuffer(GL_COPY_READ_BUFFER, m_vbo);
    glGetBufferParameteriv(GL_COPY_READ_BUFFER, GL_BUFFER_SIZE, &size);
    v.resize((size_t)size / sizeof(Vertex));
    ReadBuffer(v.size() * sizeof(Vertex), v.data());
    glBindBuffer(GL_COPY_READ_BUFFER, m_ibo);
    idx.resize(m_count);
    ReadBuffer(idx.size() * sizeof(uint32_t), idx.data());
    if (m_skinned && m_skinVbo && joints && weights) {
        struct SkinV { glm::u16vec4 j; glm::vec4 w; };
        std::vector<SkinV> sv(v.size());
        glBindBuffer(GL_COPY_READ_BUFFER, m_skinVbo);
        ReadBuffer(sv.size() * sizeof(SkinV), sv.data());
        joints->resize(sv.size());
        weights->resize(sv.size());
        for (size_t i = 0; i < sv.size(); ++i) { (*joints)[i] = sv[i].j; (*weights)[i] = sv[i].w; }
    }
    glBindBuffer(GL_COPY_READ_BUFFER, 0);
    for (auto& i : idx) if (i >= v.size()) i = 0;   // never index outside
    return !v.empty();
}

void Mesh::UpdateVertices(const std::vector<Vertex>& v) {
    ++m_version;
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
    : m_count((uint32_t)idx.size()), m_uid(++g_meshUid) {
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
        case TextureFormat::Depth:   internal = GL_DEPTH_COMPONENT24; format = GL_DEPTH_COMPONENT; type = GL_UNSIGNED_INT; break;
        case TextureFormat::RGBA32F: internal = GL_RGBA32F; format = GL_RGBA; type = GL_FLOAT; break;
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

static size_t g_sharedBytes = 0;
Texture::~Texture() { g_mipTextures.erase(this); g_sharedBytes -= m_bytes; glDeleteTextures(1, &m_id); }
void Texture::SetAnisotropy(int level) {
    g_aniso = std::max(1, level);
    for (Texture* t : g_mipTextures) ApplyAniso(t->m_id);
}
void Texture::Bind(int slot) const { glActiveTexture(GL_TEXTURE0 + slot); glBindTexture(GL_TEXTURE_2D, m_id); }
glm::vec4 Texture::Average() const {
    if (m_average.x >= 0.0f) return m_average;
    m_average = glm::vec4(1.0f);
    if (m_format != TextureFormat::RGBA8 || m_w <= 0 || m_h <= 0) return m_average;
    GLint prev = 0;
#ifdef EMBER_GLES
    // ES cannot read a texture directly: its smallest mip level is attached to a framebuffer and read from there
    int level = 0, w = m_w, h = m_h;
    if (g_mipTextures.count(const_cast<Texture*>(this))) for (; w > 1 || h > 1; ++level) { w = std::max(1, w / 2); h = std::max(1, h / 2); }
    GLint oldFbo = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev);
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &oldFbo);
    uint32_t fbo = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_id, level);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE && (size_t)w * h <= 4096u * 4096u) {
        std::vector<uint8_t> px((size_t)w * h * 4);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        glm::dvec4 sum(0.0);
        for (size_t i = 0; i < (size_t)w * h; ++i) sum += glm::dvec4(px[i * 4], px[i * 4 + 1], px[i * 4 + 2], px[i * 4 + 3]);
        m_average = glm::vec4(sum / (255.0 * w * h));
    }
    glBindFramebuffer(GL_FRAMEBUFFER, (uint32_t)oldFbo);
    glDeleteFramebuffers(1, &fbo);
#else
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev);
    glBindTexture(GL_TEXTURE_2D, m_id);
    int level = 0;
    for (int l = 1; l < 16; ++l) {   // smallest mip level that exists
        GLint w = 0;
        glGetTexLevelParameteriv(GL_TEXTURE_2D, l, GL_TEXTURE_WIDTH, &w);
        if (w <= 0) break;
        level = l;
    }
    GLint w = 0, h = 0;
    glGetTexLevelParameteriv(GL_TEXTURE_2D, level, GL_TEXTURE_WIDTH, &w);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, level, GL_TEXTURE_HEIGHT, &h);
    if (w > 0 && h > 0 && (size_t)w * h <= 4096u * 4096u) {
        std::vector<uint8_t> px((size_t)w * h * 4);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glGetTexImage(GL_TEXTURE_2D, level, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        glm::dvec4 sum(0.0);
        for (size_t i = 0; i < (size_t)w * h; ++i)
            sum += glm::dvec4(px[i * 4], px[i * 4 + 1], px[i * 4 + 2], px[i * 4 + 3]);
        m_average = glm::vec4(sum / (255.0 * w * h));
    }
#endif
    glBindTexture(GL_TEXTURE_2D, prev);
    glGetError();
    return m_average;
}

void Texture::Update(const void* data) {
    GLint internal; GLenum format, type;
    FormatInfo(m_format, internal, format, type);
    glBindTexture(GL_TEXTURE_2D, m_id);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, m_w, m_h, format, type, data);
}

// Texture quality setting: big textures are halved (box filter) once or twice when loaded, saving video
// memory on small GPUs. Pixel art and small pictures always keep their size.
static int g_texQuality = 0;
void Texture::SetQuality(int q) { g_texQuality = std::clamp(q, 0, 2); }
static std::shared_ptr<Texture> MakeScaled(int w, int h, uint8_t* data, bool pixelArt) {
    std::vector<uint8_t> scaled;
    const uint8_t* px = data;
    for (int q = 0; q < g_texQuality && !pixelArt && w >= 512 && h >= 512; ++q) {
        int nw = w / 2, nh = h / 2;
        std::vector<uint8_t> out((size_t)nw * nh * 4);
        for (int y = 0; y < nh; ++y)
            for (int x = 0; x < nw; ++x)
                for (int c = 0; c < 4; ++c) {
                    auto at = [&](int xx, int yy) { return (int)px[((size_t)yy * w + xx) * 4 + c]; };
                    out[((size_t)y * nw + x) * 4 + c] = (uint8_t)((at(x * 2, y * 2) + at(x * 2 + 1, y * 2) + at(x * 2, y * 2 + 1) + at(x * 2 + 1, y * 2 + 1) + 2) / 4);
                }
        scaled.swap(out);
        px = scaled.data();
        w = nw; h = nh;
    }
    return std::make_shared<Texture>(w, h, px, pixelArt);
}

std::shared_ptr<Texture> Texture::Load(const std::string& path, bool pixelArt) {
    int w, h, c;
    stbi_set_flip_vertically_on_load(1);
    uint8_t* data = stbi_load(AssetPath(path).c_str(), &w, &h, &c, 4);
    if (!data) { EMBER_WARN("Could not load texture '%s'", path.c_str()); return nullptr; }
    auto tex = MakeScaled(w, h, data, pixelArt);
    stbi_image_free(data);
    return tex;
}

// ------------------------------------------------------------ shared, compressed pictures (4.1) ---
bool Texture::compress = true;
size_t Texture::VideoMemory() { return g_sharedBytes; }

static bool HasS3tc() {
#ifdef EMBER_GLES
    return false;   // ES drivers do not compress pictures by themselves
#endif
    static int has = -1;
    if (has < 0) {
        has = 0;
        GLint n = 0;
        glGetIntegerv(GL_NUM_EXTENSIONS, &n);
        for (GLint i = 0; i < n; ++i) {
            auto* e = (const char*)glGetStringi(GL_EXTENSIONS, (GLuint)i);
            if (e && !std::strcmp(e, "GL_EXT_texture_compression_s3tc")) { has = 1; break; }
        }
    }
    return has == 1;
}

static std::vector<uint8_t> Halve(const std::vector<uint8_t>& px, int& w, int& h) {
    int nw = std::max(1, w / 2), nh = std::max(1, h / 2);
    std::vector<uint8_t> out((size_t)nw * nh * 4);
    for (int y = 0; y < nh; ++y) {
        int y0 = std::min(y * 2, h - 1), y1 = std::min(y * 2 + 1, h - 1);
        for (int x = 0; x < nw; ++x) {
            int x0 = std::min(x * 2, w - 1), x1 = std::min(x * 2 + 1, w - 1);
            for (int c = 0; c < 4; ++c)
                out[((size_t)y * nw + x) * 4 + c] = (uint8_t)((px[((size_t)y0 * w + x0) * 4 + c] + px[((size_t)y0 * w + x1) * 4 + c] +
                                                               px[((size_t)y1 * w + x0) * 4 + c] + px[((size_t)y1 * w + x1) * 4 + c] + 2) / 4);
        }
    }
    w = nw; h = nh;
    return out;
}

static bool HasAstc() {
    static int has = -1;
    if (has < 0) {
        has = 0;
        GLint n = 0;
        glGetIntegerv(GL_NUM_EXTENSIONS, &n);
        for (GLint i = 0; i < n; ++i)
            if (auto* e = (const char*)glGetStringi(GL_EXTENSIONS, (GLuint)i); e && std::strstr(e, "texture_compression_astc_ldr")) has = 1;
    }
    return has == 1;
}

// "<picture>.etx" (tools/make_apk.py writes them): the picture with its mip levels, already compressed for phones (ASTC).
// "ETX1", width, height, levels, has alpha, block size, then every level: bytes, data.
std::shared_ptr<Texture> Texture::LoadPacked(const std::string& file) {
    std::ifstream f(std::filesystem::u8path(file + ".etx"), std::ios::binary);
    if (!f) return nullptr;
    char magic[4];
    uint32_t head[5] = {};
    f.read(magic, 4);
    f.read((char*)head, sizeof(head));
    if (!f || std::memcmp(magic, "ETX1", 4) || head[2] == 0 || head[2] > 16) return nullptr;
    GLenum internal = head[4] == 4 ? 0x93B0 : head[4] == 5 ? 0x93B2 : head[4] == 6 ? 0x93B4 : 0x93B7;   // ASTC 4x4, 5x5, 6x6, 8x8
    if (!HasAstc()) { static bool told = false; if (!told) EMBER_WARN("This GPU has no ASTC pictures"); told = true; return nullptr; }
    std::shared_ptr<Texture> t(new Texture());
    t->m_w = (int)head[0]; t->m_h = (int)head[1];
    t->hasAlpha = head[3] != 0;
    glGenTextures(1, &t->m_id);
    glBindTexture(GL_TEXTURE_2D, t->m_id);
    std::vector<uint8_t> px;
    for (uint32_t l = 0; l < head[2]; ++l) {
        uint32_t n = 0;
        f.read((char*)&n, 4);
        if (!f || n > 64u << 20) break;
        px.resize(n);
        f.read((char*)px.data(), n);
        glCompressedTexImage2D(GL_TEXTURE_2D, (GLint)l, internal, std::max(1, t->m_w >> l), std::max(1, t->m_h >> l), 0, (GLsizei)n, px.data());
        t->m_bytes += n;
    }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, (GLint)head[2] - 1);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    ApplyAniso(t->m_id);
    g_mipTextures.insert(t.get());
    g_sharedBytes += t->m_bytes;
    return t;
}

// Pictures are read, shrunk and compressed (BC1 / BC3, normal maps BC5) by a few threads; the graphics card gets them in Pump().
struct PictureJob {
    std::weak_ptr<Texture> to;
    std::string file;
    bool normal = false, alpha = false, ok = false, s3tc = true, rgtc = true;
    int quality = 0, w = 0, h = 0;
    GLenum internal = GL_RGBA8;
    std::vector<std::vector<uint8_t>> levels;
};

static void CompressLevel(const std::vector<uint8_t>& px, int w, int h, GLenum kind, std::vector<uint8_t>& out) {
    int bytes = kind == 0x83F0 ? 8 : 16, bw = (w + 3) / 4, bh = (h + 3) / 4;
    out.resize((size_t)bw * bh * bytes);
    uint8_t block[64], rg[32];
    for (int by = 0; by < bh; ++by)
        for (int bx = 0; bx < bw; ++bx) {
            for (int y = 0; y < 4; ++y)
                for (int x = 0; x < 4; ++x)
                    std::memcpy(block + (y * 4 + x) * 4, &px[((size_t)std::min(by * 4 + y, h - 1) * w + std::min(bx * 4 + x, w - 1)) * 4], 4);
            uint8_t* to = &out[((size_t)by * bw + bx) * bytes];
            if (kind == 0x8DBD) {
                for (int i = 0; i < 16; ++i) { rg[i * 2] = block[i * 4]; rg[i * 2 + 1] = block[i * 4 + 1]; }
                stb_compress_bc5_block(to, rg);
            } else stb_compress_dxt_block(to, block, kind == 0x83F3 ? 1 : 0, STB_DXT_HIGHQUAL);
        }
}

static void Prepare(PictureJob& j) {   // on a thread: no OpenGL here
    std::ifstream f(std::filesystem::u8path(j.file), std::ios::binary);
    if (!f) return;
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    int w, h, c;
    stbi_set_flip_vertically_on_load_thread(0);
    uint8_t* data = stbi_load_from_memory(bytes.data(), (int)bytes.size(), &w, &h, &c, 4);
    if (!data) return;
    std::vector<uint8_t> px(data, data + (size_t)w * h * 4);
    stbi_image_free(data);
    for (int q = 0; q < j.quality && w > 64 && h > 64; ++q) px = Halve(px, w, h);
    for (size_t i = 3; i < px.size(); i += 4) if (px[i] < 250) { j.alpha = true; break; }
    j.w = w; j.h = h;
    if (w >= 128 && h >= 128) {
        if (j.normal && j.rgtc) j.internal = 0x8DBD;                                  // BC5: two channels, the third comes from them
        else if (!j.normal && j.s3tc) j.internal = j.alpha ? 0x83F3 : 0x83F0;          // BC3 : BC1
    }
    for (;;) {
        if (j.internal == GL_RGBA8) j.levels.push_back(px);
        else { j.levels.emplace_back(); CompressLevel(px, w, h, j.internal, j.levels.back()); }
        if (w == 1 && h == 1) break;
        px = Halve(px, w, h);
    }
    j.ok = true;
}

namespace {
struct PicturePool {
    std::mutex mutex;
    std::condition_variable work, ready;
    std::deque<std::shared_ptr<PictureJob>> todo, done;
    std::vector<std::thread> threads;
    int busy = 0;
    bool quit = false;
    void Add(std::shared_ptr<PictureJob> j) {
        if (threads.empty()) {
            unsigned n = std::clamp(std::thread::hardware_concurrency(), 2u, 9u) - 1;
            for (unsigned i = 0; i < n; ++i) threads.emplace_back([this] { Run(); });
        }
        { std::lock_guard<std::mutex> l(mutex); todo.push_back(std::move(j)); }
        work.notify_one();
    }
    void Run() {
        std::unique_lock<std::mutex> l(mutex);
        for (;;) {
            work.wait(l, [&] { return quit || (!todo.empty() && done.size() < 24); });   // bounded memory: not far ahead of the uploads
            if (quit) return;
            auto j = todo.front(); todo.pop_front(); ++busy;
            l.unlock();
            if (!j->to.expired()) Prepare(*j);
            l.lock();
            --busy; done.push_back(std::move(j));
            ready.notify_one();
        }
    }
    ~PicturePool() {
        { std::lock_guard<std::mutex> l(mutex); quit = true; }
        work.notify_all();
        for (auto& t : threads) t.join();
    }
};
PicturePool& Pool() { static PicturePool p; return p; }
}   // namespace

int Texture::Pending() { auto& p = Pool(); std::lock_guard<std::mutex> l(p.mutex); return (int)(p.todo.size() + p.done.size()) + p.busy; }

void Texture::Pump(float waitSeconds) {
    auto& pool = Pool();
    auto until = std::chrono::steady_clock::now() + std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<float>(waitSeconds));
    for (;;) {
        std::shared_ptr<PictureJob> j;
        {
            std::unique_lock<std::mutex> l(pool.mutex);
            if (pool.done.empty() && waitSeconds > 0.0f && (!pool.todo.empty() || pool.busy)) pool.ready.wait_until(l, until, [&] { return !pool.done.empty(); });
            if (pool.done.empty()) return;
            j = pool.done.front(); pool.done.pop_front();
        }
        pool.work.notify_one();
        auto t = j->to.lock();
        if (!t) continue;
        if (!j->ok) { EMBER_WARN("Could not load texture '%s'", j->file.c_str()); continue; }
        glBindTexture(GL_TEXTURE_2D, t->m_id);
        t->m_w = j->w; t->m_h = j->h; t->hasAlpha = j->alpha;
        size_t bytes = 0;
        for (size_t l = 0; l < j->levels.size(); ++l) {
            int lw = std::max(1, j->w >> l), lh = std::max(1, j->h >> l);
            if (j->internal == GL_RGBA8) glTexImage2D(GL_TEXTURE_2D, (GLint)l, GL_RGBA8, lw, lh, 0, GL_RGBA, GL_UNSIGNED_BYTE, j->levels[l].data());
            else glCompressedTexImage2D(GL_TEXTURE_2D, (GLint)l, j->internal, lw, lh, 0, (GLsizei)j->levels[l].size(), j->levels[l].data());
            bytes += j->levels[l].size();
        }
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, (GLint)j->levels.size() - 1);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        ApplyAniso(t->m_id);
        g_mipTextures.insert(t.get());
        g_sharedBytes += bytes - t->m_bytes;
        t->m_bytes = bytes;
        t->m_average.x = -1.0f;
        if (waitSeconds <= 0.0f || std::chrono::steady_clock::now() > until) return;   // while playing: one each frame
    }
}

std::shared_ptr<Texture> Texture::LoadShared(const std::string& file, bool normalMap) {
    static std::map<std::string, std::weak_ptr<Texture>> cache;
    std::error_code ec;
    std::string key = std::filesystem::weakly_canonical(std::filesystem::u8path(file), ec).string() + (normalMap ? "|n" : "") +
                      "|" + std::to_string(g_texQuality);
    if (auto it = cache.find(key); it != cache.end())
        if (auto t = it->second.lock()) return t;
    if (auto t = LoadPacked(file)) { cache[key] = t; return t; }
    if (!std::filesystem::exists(std::filesystem::u8path(file), ec)) { EMBER_WARN("Missing texture '%s'", file.c_str()); return nullptr; }
    std::shared_ptr<Texture> t(new Texture());
    t->m_w = t->m_h = 1;
    const uint8_t grey[4] = {128, 128, normalMap ? (uint8_t)255 : (uint8_t)128, 255};
    glGenTextures(1, &t->m_id);
    glBindTexture(GL_TEXTURE_2D, t->m_id);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, grey);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    auto j = std::make_shared<PictureJob>();
    j->to = t; j->file = file; j->normal = normalMap; j->quality = g_texQuality;
    j->s3tc = compress && HasS3tc();
#ifdef EMBER_GLES
    j->rgtc = false;
#else
    j->rgtc = compress;
#endif
    Pool().Add(j);
    cache[key] = t;
    return t;
}

std::shared_ptr<Texture> Texture::LoadLut(const std::string& path, int& size) {
    size = 0;
    std::string ext = path.size() > 5 ? path.substr(path.size() - 5) : path;
    std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
    std::vector<uint8_t> px;
    int n = 0;
    if (ext == ".cube") {   // Adobe / Resolve text format: LUT_3D_SIZE n, then n^3 lines "r g b" (red fastest)
        std::string text;
        if (!ReadTextFile(AssetPath(path), text)) { EMBER_WARN("Could not read LUT '%s'", path.c_str()); return nullptr; }
        std::istringstream in(text);
        std::string line;
        std::vector<float> v;
        while (std::getline(in, line)) {
            if (line.empty() || line[0] == '#') continue;
            if (line.rfind("LUT_3D_SIZE", 0) == 0) { n = std::atoi(line.c_str() + 11); continue; }
            if (!std::isdigit((unsigned char)line[0]) && line[0] != '-' && line[0] != '.') continue;
            float r, g, b;
            if (std::sscanf(line.c_str(), "%f %f %f", &r, &g, &b) == 3) { v.push_back(r); v.push_back(g); v.push_back(b); }
        }
        if (n < 2 || n > 128 || (int)v.size() < n * n * n * 3) { EMBER_WARN("LUT '%s' is not a 3D .cube table", path.c_str()); return nullptr; }
        px.assign((size_t)n * n * n * 4, 255);
        for (int b = 0; b < n; ++b)
            for (int g = 0; g < n; ++g)
                for (int r = 0; r < n; ++r) {
                    const float* c = &v[((size_t)b * n * n + g * n + r) * 3];
                    uint8_t* o = &px[((size_t)g * n * n + b * n + r) * 4];
                    for (int k = 0; k < 3; ++k) o[k] = (uint8_t)std::clamp((int)std::lround(c[k] * 255.0f), 0, 255);
                }
    } else {   // a picture: N*N wide, N tall (the common "neutral LUT" strips, 256 x 16 or 1024 x 32)
        int w, h, c;
        stbi_set_flip_vertically_on_load(0);
        uint8_t* data = stbi_load(AssetPath(path).c_str(), &w, &h, &c, 4);
        if (!data) { EMBER_WARN("Could not load LUT '%s'", path.c_str()); return nullptr; }
        if (w != h * h) { stbi_image_free(data); EMBER_WARN("LUT '%s' must be N*N x N pixels (256 x 16, 1024 x 32...)", path.c_str()); return nullptr; }
        n = h;
        px.assign(data, data + (size_t)w * h * 4);
        stbi_image_free(data);
    }
    size = n;
    return std::make_shared<Texture>(n * n, n, TextureFormat::RGBA8, true, px.data());
}

std::shared_ptr<Texture> Texture::LoadFromMemory(const uint8_t* bytes, size_t size, const std::string& name) {
    int w, h, c;
    stbi_set_flip_vertically_on_load(0);   // glTF/FBX already use top-left UVs (we flip v at import)
    uint8_t* data = stbi_load_from_memory(bytes, (int)size, &w, &h, &c, 4);
    if (!data) { EMBER_WARN("Could not decode texture '%s'", name.c_str()); return nullptr; }
    auto tex = MakeScaled(w, h, data, false);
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
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, size, size, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
#ifdef EMBER_GLES   // the shaders never read outside their tile
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
#else
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    float border[] = {1, 1, 1, 1};
    glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, border);
#endif
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glBindFramebuffer(GL_FRAMEBUFFER, m_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, m_depth, 0);
    { GLenum none = GL_NONE; glDrawBuffers(1, &none); }
    glReadBuffer(GL_NONE);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}
ShadowMap::~ShadowMap() { glDeleteFramebuffers(1, &m_fbo); glDeleteTextures(1, &m_depth); }
void ShadowMap::Bind() const { glBindFramebuffer(GL_FRAMEBUFFER, m_fbo); glViewport(0, 0, m_size, m_size); }

} // namespace ember
