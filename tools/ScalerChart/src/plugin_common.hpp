// Parameter handling shared by the AviSynth+ and VapourSynth bindings.
#pragma once
#include <string>
#include "chart.hpp"

namespace sc {

struct ChartOptions {
    ChartSpec spec;
    int length = 50;
    int fps_num = 50, fps_den = 1;
    int bits = 16;
    Subsampling ss;
};

inline bool parse_subsampling(const std::string& s, Subsampling& ss) {
    if (s == "444") { ss = {0, 0}; return true; }
    if (s == "422") { ss = {1, 0}; return true; }
    if (s == "420") { ss = {1, 1}; return true; }
    return false;
}

// Returns an error message, or an empty string.
inline std::string finish_chart_options(ChartOptions& o, const std::string& mode, const std::string& sub) {
    if (!parse_mode(mode, o.spec.mode)) return "mode must be \"chart\", \"zone\" or \"hyper\"";
    if (!parse_subsampling(sub, o.ss)) return "subsampling must be \"444\", \"422\" or \"420\"";
    if (o.bits != 10 && o.bits != 12 && o.bits != 14 && o.bits != 16 && o.bits != 32) return "bits must be 10, 12, 14, 16 or 32 (float)";
    if (o.spec.w < 16 || o.spec.h < 16) return "width and height must be at least 16";
    if ((o.spec.w & o.ss.sx) || (o.spec.h & o.ss.sy)) return "width / height must be even for this subsampling";
    if (o.length < 1) return "length must be at least 1";
    if (o.fps_num < 1 || o.fps_den < 1) return "fps_num and fps_den must be positive";
    if (o.spec.period < 1) return "period must be at least 1";
    return {};
}

} // namespace sc
