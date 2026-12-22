// ScalerAnalyze core: measures a scaler's / interlacer's output of the chart and builds the report.
// Frames are Image objects in 10-bit code units. Positions follow the chart layout (1 unit = width / 1920),
// scaled to the output size.
#pragma once
#include <string>
#include <vector>
#include "chart.hpp"
#include "report.hpp"

namespace sc {

// Pass / fail thresholds. Where the document gives no number these are proposed defaults (see the README).
struct Thresholds {
    double passband_lo = 90, passband_hi = 110;   // R3, M1: response in %
    double alias_from = 115;                      // G2: bands at or above this % of the output limit ...
    double alias_max = 2;                         // ... keep at most this % of band 1
    double up_min = 95, up_image_max = 2;         // G3
    double kell_lo = 0.55, kell_hi = 0.7;          // G4
    double h_min = 95;                            // G6: horizontal response, every band
    int vroll_lo = 3, vroll_hi = 5;               // G6: first Table-1 grating below 90 % (grating number)
    double twitter_max = 25;                      // G8 (interlaced): V response at the 80.8 % band
    double ring_max = 5;                          // C2, C4, C6: % of the step
    double ring_len_max = 4;                      // C4: output pixels
    double thin_lo = 80, thin_hi = 115;           // C5
    double flicker_max = 25;                      // C7
    double vt_dv_max = 0.02;                      // Z3: cycles per frame line
    double chroma_offset_max = 0.25;              // K2a: output pixels
    double chroma_mismatch_max = 5;               // K2b: % of black..white
    double chroma_ring_max = 10;                  // K3: % of the chroma step
    double level_tol = 1;                         // U3: codes (10-bit)
    double colour_tol = 1;                        // U6: % of R'G'B' full scale
    double zp_alias_max = 2, zp_alias2_max = 2, zp_twit_max = 40;   // M2, M3
    double match_grat = 2, match_ring = 1, match_px = 0.1, match_zone = 0.03, match_other = 1;   // X1
};

struct AnalyzeSpec {
    ChartSpec chart;               // the source chart the output was made from
    int out_w = 1920, out_h = 1080;
    bool interlaced = false;       // output frames are woven fields
    bool tff = true;
    bool temporal = false;         // Z3: temporal filtering expected
    std::string source_desc = "generated";
    int source_bits = 0;           // 0 = generated in double precision
    std::string match_json;        // a previous report to compare with (X1), may be empty
    Thresholds th;
};

// out: the measured output frames (progressive: one per source frame; interlaced: one per two source frames).
// src: the source chart frames (4:4:4 or subsampled), at least as many as the output covers.
Report analyze(const AnalyzeSpec& spec, const std::vector<Image>& out, const std::vector<Image>& src);

// Frames needed: source frames covered by default, and the output frames that come from them.
int default_source_frames(ChartMode m);
inline int output_frames_for(int src_frames, bool interlaced) { return interlaced ? src_frames / 2 : src_frames; }

// Thresholds as a JSON object (for the report).
std::string thresholds_json(const Thresholds& t);

} // namespace sc
