// Conversion between Image (10-bit codes, double) and host plane memory.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include "image.hpp"

namespace sc {

// Integer: rint(code * 2^(bits-10)), half to even, clipped. Float: the host's limited-range convention.
inline void store_plane(const Plane& p, uint8_t* dst, ptrdiff_t stride, int bits, bool chroma, Host host) {
    if (bits == 32) {
        for (int y = 0; y < p.h; ++y) {
            float* d = reinterpret_cast<float*>(dst + y * stride);
            const double* s = p.row(y);
            for (int x = 0; x < p.w; ++x) d[x] = static_cast<float>(code_to_float(s[x], chroma, host));
        }
        return;
    }
    const double scale = std::ldexp(1.0, bits - 10);
    const double maxv = static_cast<double>((1 << bits) - 1);
    for (int y = 0; y < p.h; ++y) {
        const double* s = p.row(y);
        if (bits <= 8) {
            uint8_t* d = dst + y * stride;
            for (int x = 0; x < p.w; ++x) d[x] = static_cast<uint8_t>(std::fmin(std::fmax(std::nearbyint(s[x] * scale), 0.0), maxv));
        } else {
            uint16_t* d = reinterpret_cast<uint16_t*>(dst + y * stride);
            for (int x = 0; x < p.w; ++x) d[x] = static_cast<uint16_t>(std::fmin(std::fmax(std::nearbyint(s[x] * scale), 0.0), maxv));
        }
    }
}

inline void load_plane(Plane& p, int w, int h, const uint8_t* src, ptrdiff_t stride, int bits, bool chroma, Host host) {
    p = Plane(w, h);
    if (bits == 32) {
        for (int y = 0; y < h; ++y) {
            const float* s = reinterpret_cast<const float*>(src + y * stride);
            double* d = p.row(y);
            for (int x = 0; x < w; ++x) d[x] = float_to_code(s[x], chroma, host);
        }
        return;
    }
    const double scale = std::ldexp(1.0, 10 - bits);
    for (int y = 0; y < h; ++y) {
        double* d = p.row(y);
        if (bits <= 8) {
            const uint8_t* s = src + y * stride;
            for (int x = 0; x < w; ++x) d[x] = s[x] * scale;
        } else {
            const uint16_t* s = reinterpret_cast<const uint16_t*>(src + y * stride);
            for (int x = 0; x < w; ++x) d[x] = s[x] * scale;
        }
    }
}

} // namespace sc
