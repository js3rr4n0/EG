#pragma once
// Thin, RAII wrappers over OpenGL 3.3 objects.
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include <glm/glm.hpp>

namespace ember {

class Shader {
public:
    Shader(const char* vertexSrc, const char* fragmentSrc, const char* name = "shader");
    ~Shader();
    void Bind() const;
    void Set(const char* name, int v);
    void Set(const char* name, float v);
    void Set(const char* name, const glm::vec2& v);
    void Set(const char* name, const glm::vec3& v);
    void Set(const char* name, const glm::vec4& v);
    void Set(const char* name, const glm::mat4& v);
    uint32_t Id() const { return m_id; }
private:
    int Loc(const char* name);
    uint32_t m_id = 0;
    std::unordered_map<std::string, int> m_locs;
};

struct Vertex {
    glm::vec3 position;
    glm::vec3 normal;
    glm::vec2 uv;
};

class Mesh {
public:
    Mesh(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices);
    ~Mesh();
    void Draw() const;
    uint32_t IndexCount() const { return m_count; }
    glm::vec3 boundsMin{0}, boundsMax{0};
private:
    uint32_t m_vao = 0, m_vbo = 0, m_ibo = 0, m_count = 0;
};

class Texture {
public:
    Texture(int width, int height, const uint8_t* rgba, bool pixelArt = false);
    ~Texture();
    static std::shared_ptr<Texture> Load(const std::string& path, bool pixelArt = false);
    void Bind(int slot = 0) const;
    uint32_t Id() const { return m_id; }
    int Width() const { return m_w; }
    int Height() const { return m_h; }
private:
    uint32_t m_id = 0;
    int m_w = 0, m_h = 0;
};

// Off-screen render target (colour + depth). Used by the editor viewport.
class Framebuffer {
public:
    Framebuffer(int width, int height);
    ~Framebuffer();
    void Resize(int width, int height);
    void Bind() const;
    static void BindDefault(int width, int height);
    uint32_t ColorTexture() const { return m_color; }
    int Width() const { return m_w; }
    int Height() const { return m_h; }
private:
    void Create();
    void Destroy();
    uint32_t m_fbo = 0, m_color = 0, m_depth = 0;
    int m_w, m_h;
};

// Depth-only target for the directional light's shadow map.
class ShadowMap {
public:
    explicit ShadowMap(int size);
    ~ShadowMap();
    void Bind() const;
    uint32_t DepthTexture() const { return m_depth; }
    int Size() const { return m_size; }
private:
    uint32_t m_fbo = 0, m_depth = 0;
    int m_size;
};

// Built-in assets (primitive meshes, white texture) and caches.
class Assets {
public:
    static void Init();
    static void Shutdown();
    static Mesh* GetMesh(const std::string& name);   // "Cube", "Sphere", "Plane", "Quad", "Cylinder"
    static const std::vector<std::string>& MeshNames();
    static std::shared_ptr<Texture> GetTexture(const std::string& path, bool pixelArt = false);
    static Texture* White();
};

} // namespace ember
