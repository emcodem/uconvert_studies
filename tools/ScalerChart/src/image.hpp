// Planar picture in 10-bit code units (double), shared by the chart generator and the analyzer.
#pragma once
#include <cstddef>
#include <vector>

namespace sc {

// Chroma subsampling: horizontal and vertical shift (0 = full, 1 = half).
struct Subsampling {
    int sx = 0, sy = 0;
};

struct Plane {
    int w = 0, h = 0;
    std::vector<double> px;
    Plane() = default;
    Plane(int w_, int h_, double fill = 0.0) : w(w_), h(h_), px(static_cast<size_t>(w_) * h_, fill) {}
    double& at(int x, int y) { return px[static_cast<size_t>(y) * w + x]; }
    double at(int x, int y) const { return px[static_cast<size_t>(y) * w + x]; }
    double* row(int y) { return px.data() + static_cast<size_t>(y) * w; }
    const double* row(int y) const { return px.data() + static_cast<size_t>(y) * w; }
};

// Y, Cb, Cr in 10-bit codes. Chroma planes may be subsampled (see ss); an empty chroma plane means luma only.
struct Image {
    Plane y, cb, cr;
    Subsampling ss;
    bool has_chroma() const { return !cb.px.empty(); }
};

// Sample formats the plugins exchange with the hosts.
enum class Host { Avs, Vs };

// 10-bit code <-> stored sample. Integer: code * 2^(bits-10). Float follows the host's convention for
// limited range: AviSynth+ scales by 1/1020 (chroma centred on 0), VapourSynth normalises black..white to 0..1
// and the chroma span to -0.5..0.5.
inline double code_to_float(double c, bool chroma, Host host) {
    if (host == Host::Avs) return chroma ? (c - 512.0) / 1020.0 : c / 1020.0;
    return chroma ? (c - 512.0) / 896.0 : (c - 64.0) / 876.0;
}
inline double float_to_code(double f, bool chroma, Host host) {
    if (host == Host::Avs) return chroma ? f * 1020.0 + 512.0 : f * 1020.0;
    return chroma ? f * 896.0 + 512.0 : f * 876.0 + 64.0;
}

} // namespace sc
