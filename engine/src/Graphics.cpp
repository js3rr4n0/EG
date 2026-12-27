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
#include <cstdio>
#include <sstream>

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

static uint64_t g_meshUid = 0;

bool Mesh::ReadBack(std::vector<Vertex>& v, std::vector<uint32_t>& idx, std::vector<glm::u16vec4>* joints,
                    std::vector<glm::vec4>* weights) const {
    if (!m_vbo || !m_ibo || m_count == 0) return false;
    GLint size = 0;
    glBindBuffer(GL_COPY_READ_BUFFER, m_vbo);
    glGetBufferParameteriv(GL_COPY_READ_BUFFER, GL_BUFFER_SIZE, &size);
    v.resize((size_t)size / sizeof(Vertex));
    if (!v.empty()) glGetBufferSubData(GL_COPY_READ_BUFFER, 0, v.size() * sizeof(Vertex), v.data());
    glBindBuffer(GL_COPY_READ_BUFFER, m_ibo);
    idx.resize(m_count);
    glGetBufferSubData(GL_COPY_READ_BUFFER, 0, idx.size() * sizeof(uint32_t), idx.data());
    if (m_skinned && m_skinVbo && joints && weights) {
        struct SkinV { glm::u16vec4 j; glm::vec4 w; };
        std::vector<SkinV> sv(v.size());
        glBindBuffer(GL_COPY_READ_BUFFER, m_skinVbo);
        if (!sv.empty()) glGetBufferSubData(GL_COPY_READ_BUFFER, 0, sv.size() * sizeof(SkinV), sv.data());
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
        case TextureFormat::Depth:   internal = GL_DEPTH_COMPONENT24; format = GL_DEPTH_COMPONENT; type = GL_FLOAT; break;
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

std::shared_ptr<Texture> Texture::LoadShared(const std::string& file, bool normalMap) {
    static std::map<std::string, std::weak_ptr<Texture>> cache;
    std::error_code ec;
    std::string key = std::filesystem::weakly_canonical(std::filesystem::u8path(file), ec).string() + (normalMap ? "|n" : "") +
                      "|" + std::to_string(g_texQuality);
    if (auto it = cache.find(key); it != cache.end())
        if (auto t = it->second.lock()) return t;
    std::ifstream f(std::filesystem::u8path(file), std::ios::binary);
    if (!f) { EMBER_WARN("Missing texture '%s'", file.c_str()); return nullptr; }
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    int w, h, c;
    stbi_set_flip_vertically_on_load(0);
    uint8_t* data = stbi_load_from_memory(bytes.data(), (int)bytes.size(), &w, &h, &c, 4);
    if (!data) { EMBER_WARN("Could not decode texture '%s'", file.c_str()); return nullptr; }
    std::vector<uint8_t> px(data, data + (size_t)w * h * 4);
    stbi_image_free(data);
    for (int q = 0; q < g_texQuality && w > 64 && h > 64; ++q) px = Halve(px, w, h);
    bool dxt = compress && HasS3tc() && w >= 128 && h >= 128;
    if (dxt && normalMap && w >= 1024 && h >= 1024) px = Halve(px, w, h);
    std::shared_ptr<Texture> t(new Texture());
    t->m_w = w; t->m_h = h;
    for (size_t i = 3; i < px.size(); i += 4) if (px[i] < 250) { t->hasAlpha = true; break; }
    GLenum internal = !dxt || normalMap ? GL_RGBA8 : t->hasAlpha ? 0x83F3 /* DXT5 */ : 0x83F0 /* DXT1 */;
    glGenTextures(1, &t->m_id);
    glBindTexture(GL_TEXTURE_2D, t->m_id);
    glHint(GL_TEXTURE_COMPRESSION_HINT, GL_FASTEST);
    int level = 0, lw = w, lh = h;
    for (;;) {
        glTexImage2D(GL_TEXTURE_2D, level, (GLint)internal, lw, lh, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        size_t texels = (size_t)std::max(lw, 4) * std::max(lh, 4);
        t->m_bytes += internal == GL_RGBA8 ? (size_t)lw * lh * 4 : internal == 0x83F3 ? texels : texels / 2;
        if (lw == 1 && lh == 1) break;
        px = Halve(px, lw, lh);
        ++level;
    }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, level);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    ApplyAniso(t->m_id);
    g_mipTextures.insert(t.get());
    g_sharedBytes += t->m_bytes;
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
