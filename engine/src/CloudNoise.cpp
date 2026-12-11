// Tileable Perlin / Worley noise for the volumetric clouds. Built once (well under a second).
#include "CloudNoise.h"

#include <glad/gl.h>
#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace ember::clouds {

static uint32_t Hash(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
    return x;
}
static float Rand(int x, int y, int z, int seed) {
    return (Hash((uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ (uint32_t)z * 83492791u ^ (uint32_t)seed * 2654435761u) & 0xffffff) / 16777216.0f;
}
static int Wrap(int v, int p) { return ((v % p) + p) % p; }

// Worley (cellular) noise with period `cells`; returns 1 near feature points, 0 far away.
static float Worley(const glm::vec3& p, int cells, int seed) {
    glm::vec3 q = p * (float)cells;
    glm::ivec3 c = glm::ivec3(glm::floor(q));
    float best = 10.0f;
    for (int z = -1; z <= 1; ++z)
        for (int y = -1; y <= 1; ++y)
            for (int x = -1; x <= 1; ++x) {
                glm::ivec3 n = c + glm::ivec3(x, y, z);
                glm::ivec3 w(Wrap(n.x, cells), Wrap(n.y, cells), Wrap(n.z, cells));
                glm::vec3 f = glm::vec3(n) + glm::vec3(Rand(w.x, w.y, w.z, seed), Rand(w.x, w.y, w.z, seed + 1), Rand(w.x, w.y, w.z, seed + 2));
                glm::vec3 d = f - q;
                best = std::min(best, glm::dot(d, d));
            }
    return 1.0f - std::min(std::sqrt(best), 1.0f);
}

static glm::vec3 Grad(int x, int y, int z, int seed) {
    float a = Rand(x, y, z, seed) * 6.2831853f, b = Rand(x, y, z, seed + 7) * 2.0f - 1.0f;
    float r = std::sqrt(1.0f - b * b);
    return {r * std::cos(a), b, r * std::sin(a)};
}
static float Fade(float t) { return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f); }

// Gradient noise with period `cells`, about -1..1.
static float Perlin(const glm::vec3& p, int cells, int seed) {
    glm::vec3 q = p * (float)cells;
    glm::ivec3 c = glm::ivec3(glm::floor(q));
    glm::vec3 f = q - glm::vec3(c);
    float v[8];
    for (int i = 0; i < 8; ++i) {
        glm::ivec3 o(i & 1, (i >> 1) & 1, (i >> 2) & 1);
        glm::ivec3 n = c + o;
        v[i] = glm::dot(Grad(Wrap(n.x, cells), Wrap(n.y, cells), Wrap(n.z, cells), seed), f - glm::vec3(o));
    }
    float u = Fade(f.x), w = Fade(f.y), t = Fade(f.z);
    float x0 = glm::mix(v[0], v[1], u), x1 = glm::mix(v[2], v[3], u), x2 = glm::mix(v[4], v[5], u), x3 = glm::mix(v[6], v[7], u);
    return glm::mix(glm::mix(x0, x1, w), glm::mix(x2, x3, w), t) * 1.6f;
}

static float Remap(float v, float a, float b, float c, float d) { return c + (v - a) / std::max(b - a, 1e-4f) * (d - c); }

uint32_t CreateShapeNoise(int n) {
    std::vector<uint8_t> px((size_t)n * n * n * 4);
    for (int z = 0; z < n; ++z)
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                glm::vec3 p = (glm::vec3(x, y, z) + 0.5f) / (float)n;
                float perlin = (Perlin(p, 4, 1) * 0.625f + Perlin(p, 8, 2) * 0.25f + Perlin(p, 16, 3) * 0.125f) * 0.5f + 0.5f;
                float wf = Worley(p, 4, 11) * 0.625f + Worley(p, 8, 12) * 0.25f + Worley(p, 16, 13) * 0.125f;
                float pw = glm::clamp(Remap(perlin, wf - 1.0f, 1.0f, 0.0f, 1.0f), 0.0f, 1.0f);
                float w1 = Worley(p, 6, 21), w2 = Worley(p, 12, 22), w3 = Worley(p, 24, 23);
                size_t i = (((size_t)z * n + y) * n + x) * 4;
                px[i] = (uint8_t)(pw * 255.0f);
                px[i + 1] = (uint8_t)(w1 * 255.0f);
                px[i + 2] = (uint8_t)(w2 * 255.0f);
                px[i + 3] = (uint8_t)(w3 * 255.0f);
            }
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_3D, tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage3D(GL_TEXTURE_3D, 0, GL_RGBA8, n, n, n, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    glGenerateMipmap(GL_TEXTURE_3D);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    for (GLenum w : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R}) glTexParameteri(GL_TEXTURE_3D, w, GL_REPEAT);
    glBindTexture(GL_TEXTURE_3D, 0);
    return tex;
}

uint32_t CreateWeatherMap(int n) {
    std::vector<uint8_t> px((size_t)n * n * 4);
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x) {
            glm::vec3 p((x + 0.5f) / n, (y + 0.5f) / n, 0.37f);
            float cov = Perlin(p, 3, 31) * 0.5f + Perlin(p, 6, 32) * 0.3f + Perlin(p, 12, 33) * 0.2f;
            cov = glm::clamp(cov * 0.5f + 0.5f, 0.0f, 1.0f);
            cov = glm::clamp(Remap(cov, 0.2f, 0.85f, 0.0f, 1.0f), 0.0f, 1.0f);
            float wor = Worley(p, 8, 34) * 0.7f + Worley(p, 16, 35) * 0.3f;
            cov = glm::clamp(cov * 0.75f + wor * 0.35f - 0.05f, 0.0f, 1.0f);
            float type = glm::clamp(Perlin(p, 2, 36) * 0.5f + 0.5f, 0.0f, 1.0f);
            float dens = glm::clamp(Perlin(p, 5, 37) * 0.5f + 0.6f, 0.0f, 1.0f);
            size_t i = ((size_t)y * n + x) * 4;
            px[i] = (uint8_t)(cov * 255.0f);
            px[i + 1] = (uint8_t)(type * 255.0f);
            px[i + 2] = (uint8_t)(dens * 255.0f);
            px[i + 3] = 255;
        }
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, n, n, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glBindTexture(GL_TEXTURE_2D, 0);
    return tex;
}

} // namespace ember::clouds
