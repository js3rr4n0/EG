#pragma once
// Fast deterministic noise for procedural content (terrain, rocks, scattering).
#include <cstdint>
#include <cmath>
#include <glm/glm.hpp>

namespace ember::noise {

inline uint32_t Hash(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
    return x;
}
inline uint32_t Hash2(int x, int y, uint32_t seed = 0) { return Hash((uint32_t)x * 0x8da6b343U ^ Hash((uint32_t)y * 0xd8163841U ^ seed)); }
inline uint32_t Hash3(int x, int y, int z, uint32_t seed = 0) { return Hash2(x, y, Hash((uint32_t)z * 0xcb1ab31fU ^ seed)); }
inline float Rand01(uint32_t h) { return (h & 0xffffff) / 16777216.0f; }

// Gradient (Perlin-style) noise, range ~[-1, 1]
inline float Grad2(uint32_t h, float x, float y) {
    switch (h & 7) {
        case 0: return x + y; case 1: return -x + y; case 2: return x - y; case 3: return -x - y;
        case 4: return x; case 5: return -x; case 6: return y; default: return -y;
    }
}
inline float Fade(float t) { return t * t * t * (t * (t * 6 - 15) + 10); }

inline float Perlin(float x, float y, uint32_t seed = 0) {
    int xi = (int)std::floor(x), yi = (int)std::floor(y);
    float xf = x - xi, yf = y - yi;
    float u = Fade(xf), v = Fade(yf);
    float a = Grad2(Hash2(xi, yi, seed), xf, yf);
    float b = Grad2(Hash2(xi + 1, yi, seed), xf - 1, yf);
    float c = Grad2(Hash2(xi, yi + 1, seed), xf, yf - 1);
    float d = Grad2(Hash2(xi + 1, yi + 1, seed), xf - 1, yf - 1);
    return (a + u * (b - a) + v * ((c + u * (d - c)) - (a + u * (b - a)))) * 0.7071f;
}

inline float Grad3(uint32_t h, float x, float y, float z) {
    switch (h % 12) {
        case 0: return x + y; case 1: return -x + y; case 2: return x - y; case 3: return -x - y;
        case 4: return x + z; case 5: return -x + z; case 6: return x - z; case 7: return -x - z;
        case 8: return y + z; case 9: return -y + z; case 10: return y - z; default: return -y - z;
    }
}

inline float Perlin3(float x, float y, float z, uint32_t seed = 0) {
    int xi = (int)std::floor(x), yi = (int)std::floor(y), zi = (int)std::floor(z);
    float xf = x - xi, yf = y - yi, zf = z - zi;
    float u = Fade(xf), v = Fade(yf), w = Fade(zf);
    auto g = [&](int dx, int dy, int dz) { return Grad3(Hash3(xi + dx, yi + dy, zi + dz, seed), xf - dx, yf - dy, zf - dz); };
    auto lerp = [](float a, float b, float t) { return a + (b - a) * t; };
    float x00 = lerp(g(0,0,0), g(1,0,0), u), x10 = lerp(g(0,1,0), g(1,1,0), u);
    float x01 = lerp(g(0,0,1), g(1,0,1), u), x11 = lerp(g(0,1,1), g(1,1,1), u);
    return lerp(lerp(x00, x10, v), lerp(x01, x11, v), w) * 0.7f;
}

inline float Fbm(float x, float y, int octaves, uint32_t seed = 0, float lacunarity = 2.0f, float gain = 0.5f) {
    float sum = 0.0f, amp = 0.5f, freq = 1.0f;
    for (int i = 0; i < octaves; ++i) {
        sum += Perlin(x * freq, y * freq, seed + i * 131) * amp;
        freq *= lacunarity; amp *= gain;
    }
    return sum;
}

inline float Ridged(float x, float y, int octaves, uint32_t seed = 0) {
    float sum = 0.0f, amp = 0.5f, freq = 1.0f, prev = 1.0f;
    for (int i = 0; i < octaves; ++i) {
        float n = 1.0f - std::abs(Perlin(x * freq, y * freq, seed + i * 71));
        n *= n;
        sum += n * amp * prev;
        prev = n;
        freq *= 2.0f; amp *= 0.5f;
    }
    return sum;
}

inline float Fbm3(const glm::vec3& p, int octaves, uint32_t seed = 0) {
    float sum = 0.0f, amp = 0.5f, freq = 1.0f;
    for (int i = 0; i < octaves; ++i) {
        sum += Perlin3(p.x * freq, p.y * freq, p.z * freq, seed + i * 97) * amp;
        freq *= 2.0f; amp *= 0.5f;
    }
    return sum;
}

} // namespace ember::noise
