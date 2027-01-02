#pragma once
// Thin, RAII wrappers over OpenGL 3.3 objects.
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include <glm/glm.hpp>

namespace ember {

// True once an OpenGL context exists (headless tools/tests can still use scenes and physics).
bool GpuReady();
void SetGpuReady(bool ready);

class Shader {
public:
    // `defines` is a list of macro names injected after #version (shader variants).
    Shader(const std::string& vertexSrc, const std::string& fragmentSrc, const char* name = "shader",
           const std::vector<std::string>& defines = {});
    ~Shader();
    void Bind() const;
    void Set(const char* name, int v);
    void Set(const char* name, float v);
    void Set(const char* name, const glm::vec2& v);
    void Set(const char* name, const glm::vec3& v);
    void Set(const char* name, const glm::vec4& v);
    void Set(const char* name, const glm::mat4& v);
    void SetArray(const char* name, const glm::mat4* v, int count);
    void SetArray(const char* name, const glm::vec4* v, int count);
    void SetArray(const char* name, const float* v, int count);
    void SetArray(const char* name, const glm::vec2* v, int count);
    void Set(const char* name, const glm::mat2& v);
    void Set(const char* name, const glm::mat3& v);
    uint32_t Id() const { return m_id; }
    bool Valid() const { return m_ok; }
    static const std::string& LastError();   // the compiler's message for the last shader that failed
    static void ClearError();
private:
    int Loc(const char* name);
    uint32_t m_id = 0;
    bool m_ok = true;
    std::unordered_map<std::string, int> m_locs;
};

struct Vertex {
    glm::vec3 position;
    glm::vec3 normal;
    glm::vec2 uv;
};

// Per-instance data streamed to the GPU (model matrix + free tint/params).
struct InstanceData {
    glm::mat4 model{1.0f};
    glm::vec4 tint{1.0f};
};

class Mesh {
public:
    Mesh(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices,
         const std::vector<glm::u16vec4>* joints = nullptr, const std::vector<glm::vec4>* weights = nullptr);
    ~Mesh();
    // Draws `count` instances whose data was uploaded with UploadInstances().
    void DrawInstanced(int count) const;
    static void UploadInstances(const InstanceData* data, int count);
    // Dynamic meshes (cloth, hair): same vertex count as when created.
    void UpdateVertices(const std::vector<Vertex>& vertices);
    uint32_t IndexCount() const { return m_count; }
    bool Skinned() const { return m_skinned; }
    // Copies the GPU data back to the CPU (path tracer). Slow: once per mesh, not per frame.
    bool ReadBack(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices,
                  std::vector<glm::u16vec4>* joints = nullptr, std::vector<glm::vec4>* weights = nullptr) const;
    uint64_t Uid() const { return m_uid; }          // unique for the life of the program
    uint32_t Version() const { return m_version; }  // changes when UpdateVertices() is called
    glm::vec3 boundsMin{0}, boundsMax{0};
    float boundsRadius = 0.0f;     // radius around bounds center
private:
    uint32_t m_vao = 0, m_vbo = 0, m_ibo = 0, m_skinVbo = 0, m_count = 0;
    bool m_skinned = false;
    uint64_t m_uid = 0;
    uint32_t m_version = 0;
};

enum class TextureFormat { RGBA8, RGBA16F, RG16F, R32F, RG32F, Depth, RGBA32F };

class Texture {
public:
    Texture(int width, int height, const uint8_t* rgba, bool pixelArt = false, bool srgbIgnored = false);
    // Empty / float texture (render targets, data textures).
    Texture(int width, int height, TextureFormat format, bool linear = true, const void* data = nullptr);
    ~Texture();
    static std::shared_ptr<Texture> Load(const std::string& path, bool pixelArt = false);
    static std::shared_ptr<Texture> LoadFromMemory(const uint8_t* bytes, size_t size, const std::string& debugName);
    // 4.1: a model's picture from a file, shared by every model that uses the same file and compressed on the graphics
    // card (DXT, 4 to 8 times less video memory; normal maps keep full precision at half size).
    static std::shared_ptr<Texture> LoadShared(const std::string& file, bool normalMap = false);
    static std::shared_ptr<Texture> LoadPacked(const std::string& file);   // the phone version next to it ("<file>.etx"), or nullptr
    static void Pump(float waitSeconds = 0.0f);   // pictures that the threads finished go to the graphics card (one per call, or all that are ready within that time)
    static int Pending();              // pictures still on their way
    static size_t VideoMemory();       // bytes of pictures on the graphics card now (an estimate)
    static bool compress;              // new textures from LoadShared are compressed (default true)
    // Colour look-up table (3.7): a .cube file or a PNG strip of N tiles of N x N. size = N.
    static std::shared_ptr<Texture> LoadLut(const std::string& path, int& size);
    void Bind(int slot = 0) const;
    void Update(const void* data);   // same size/format
    glm::vec4 Average() const;       // mean colour (smallest mip level), cached
    static void SetAnisotropy(int level);   // all mipmapped textures, now and later
    static void SetQuality(int quality);     // 0 full, 1 half, 2 quarter size for textures loaded from now on
    uint32_t Id() const { return m_id; }
    int Width() const { return m_w; }
    int Height() const { return m_h; }
    bool hasAlpha = false;
private:
    Texture() = default;               // LoadShared fills it
    size_t m_bytes = 0;
    uint32_t m_id = 0;
    int m_w = 0, m_h = 0;
    TextureFormat m_format = TextureFormat::RGBA8;
    mutable glm::vec4 m_average{-1.0f};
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
    uint32_t Id() const { return m_fbo; }
    int Width() const { return m_w; }
    int Height() const { return m_h; }
private:
    void Create();
    void Destroy();
    uint32_t m_fbo = 0, m_color = 0, m_depth = 0;
    int m_w, m_h;
};

// Generic render target: N colour attachments of a format + optional sampleable depth texture.
class RenderTarget {
public:
    RenderTarget(int w, int h, TextureFormat color, bool depth, bool linear = true);
    ~RenderTarget();
    void Resize(int w, int h);
    void Bind() const;
    uint32_t Fbo() const { return m_fbo; }
    uint32_t Color() const { return m_color; }
    uint32_t Color(int i) const { return i == 0 || (size_t)(i - 1) >= m_extra.size() ? m_color : m_extra[i - 1]; }
    uint32_t Depth() const { return m_depth; }
    int Width() const { return m_w; }
    int Height() const { return m_h; }
    // Extra colour attachments (G-buffer style MRT). Recreates the target.
    void SetExtraColors(const std::vector<TextureFormat>& formats);
    void DrawBuffers(int count) const;     // enable attachments 0..count-1 (target must be bound)
private:
    void Create();
    void Destroy();
    uint32_t m_fbo = 0, m_color = 0, m_depth = 0;
    std::vector<TextureFormat> m_extraFormats;
    std::vector<uint32_t> m_extra;
    int m_w, m_h;
    TextureFormat m_format;
    bool m_hasDepth, m_linear;
};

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

} // namespace ember
