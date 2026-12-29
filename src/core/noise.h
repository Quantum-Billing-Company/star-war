// Gradient noise and fractal sums for terrain, clouds and textures.
#pragma once
#include "math.h"

namespace ns {

inline uint32_t hash2(int x, int y, uint32_t seed) {
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

inline float gradDot(int ix, int iy, float fx, float fy, uint32_t seed) {
    uint32_t h = hash2(ix, iy, seed);
    float a = (h & 0xFFFF) * (kTau / 65536.0f);
    return std::cos(a) * fx + std::sin(a) * fy;
}

// Perlin-style gradient noise, roughly in [-0.7, 0.7].
inline float noise2(float x, float y, uint32_t seed = 1) {
    int ix = int(std::floor(x)), iy = int(std::floor(y));
    float fx = x - ix, fy = y - iy;
    float ux = fx * fx * fx * (fx * (fx * 6 - 15) + 10);
    float uy = fy * fy * fy * (fy * (fy * 6 - 15) + 10);
    float a = gradDot(ix, iy, fx, fy, seed);
    float b = gradDot(ix + 1, iy, fx - 1, fy, seed);
    float c = gradDot(ix, iy + 1, fx, fy - 1, seed);
    float d = gradDot(ix + 1, iy + 1, fx - 1, fy - 1, seed);
    return lerpf(lerpf(a, b, ux), lerpf(c, d, ux), uy);
}

// Tileable variant: wraps every `period` cells.
inline float noise2Tiled(float x, float y, int period, uint32_t seed = 1) {
    int ix = int(std::floor(x)), iy = int(std::floor(y));
    float fx = x - ix, fy = y - iy;
    auto w = [period](int v) { return ((v % period) + period) % period; };
    float ux = fx * fx * fx * (fx * (fx * 6 - 15) + 10);
    float uy = fy * fy * fy * (fy * (fy * 6 - 15) + 10);
    float a = gradDot(w(ix), w(iy), fx, fy, seed);
    float b = gradDot(w(ix + 1), w(iy), fx - 1, fy, seed);
    float c = gradDot(w(ix), w(iy + 1), fx, fy - 1, seed);
    float d = gradDot(w(ix + 1), w(iy + 1), fx - 1, fy - 1, seed);
    return lerpf(lerpf(a, b, ux), lerpf(c, d, ux), uy);
}

inline float fbm2(float x, float y, int octaves, uint32_t seed = 1, float lac = 2.0f, float gain = 0.5f) {
    float sum = 0, amp = 1, norm = 0;
    for (int i = 0; i < octaves; ++i) {
        sum += noise2(x, y, seed + i * 17) * amp;
        norm += amp;
        x *= lac; y *= lac; amp *= gain;
    }
    return sum / norm;
}

// Ridged fractal for mountain crests.
inline float ridged2(float x, float y, int octaves, uint32_t seed = 7) {
    float sum = 0, amp = 0.5f, freq = 1, prev = 1;
    for (int i = 0; i < octaves; ++i) {
        float n = 1.0f - std::fabs(noise2(x * freq, y * freq, seed + i * 31) * 1.4f);
        n = n * n;
        sum += n * amp * prev;
        prev = n;
        freq *= 2.03f; amp *= 0.5f;
    }
    return sum;
}

}  // namespace ns
