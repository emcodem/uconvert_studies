// Test chart generator: the elements of EBU Tech 3384 (https://tech.ebu.ch/publications/tech3384) plus two
// full-frame zone plates. All values are computed in double precision in 10-bit code units; nothing is rounded
// before the final conversion to the output sample format.
#pragma once
#include <string>
#include "image.hpp"

namespace sc {

enum class ChartMode { Chart, Zone, Hyper, Edges };

bool parse_mode(const std::string& s, ChartMode& m);
const char* mode_name(ChartMode m);

struct ChartSpec {
    ChartMode mode = ChartMode::Chart;
    int w = 3840, h = 2160;
    int period = 100;          // zone / hyper: frames per cycle of the start phase
};

// Levels (10-bit codes) and the BT.709 luma coefficients used by the chart.
constexpr double kBlack = 64.0, kGrey = 512.0, kWhite = 940.0;
constexpr double kKr = 0.2126, kKb = 0.0722;

// BT.709 R'G'B' (0..1) -> unrounded 10-bit limited-range Y, Cb, Cr.
void ycc(double r, double g, double b, double& y, double& cb, double& cr);

// Layout constants (in layout units, 1 unit = width / 1920).
namespace layout {
constexpr int kGratBands = 12;
constexpr double kGratStep = 0.0673;     // band k (1..12) carries k * 6.73 % of the source limit
constexpr int kGratY0 = 50, kGratBandH = 75;
constexpr int kGratHX0 = 1300, kGratHX1 = 1450, kGratVX0 = 1500, kGratVX1 = 1650;
constexpr double kGratMid = 500.0, kGratAmp = 360.0;
constexpr int kZoneX0 = 100, kZoneX1 = 1250, kZoneY0 = 700, kZoneY1 = 1000;
constexpr double kZoneMid = 502.0, kZoneAmp = 438.0;
constexpr double kZoneVmax = 0.5;        // cycles per 1080 line at the top of the VT plate
constexpr double kZoneTmax = 25.0;       // Hz at the right end, at 50 frames/s
// edges mode: a bright bar and a line one unit wide in 16 blocks; block k is shifted by k/16 unit. Left half: 16 rows of
// blocks with vertical edges (H filter); right half: 16 columns with horizontal edges (V filter).
constexpr int kEdgeN = 16, kEdgeBlkH = 64, kEdgeBlkV = 60, kEdgeSplit = 960;
constexpr int kEdgeH0 = 160, kEdgeH1 = 520, kEdgeHL = 720;     // bar from, to, line (x units)
constexpr int kEdgeV0 = 200, kEdgeV1 = 560, kEdgeVL = 800;     // the same down (y units)
constexpr double kEdgeLo = 283.0, kEdgeHi = 721.0;             // 25 % and 75 % of black..white: no lobe reaches the ends
} // namespace layout

class Chart {
public:
    explicit Chart(const ChartSpec& spec);
    const ChartSpec& spec() const { return spec_; }

    // Frame t as 4:4:4 in 10-bit codes (exact doubles).
    void render444(int t, Image& out) const;
    // Frame t with chroma at the standard sample positions for the given subsampling (left sited; 4:2:0 between lines).
    void render(int t, const Subsampling& ss, Image& out) const;

private:
    ChartSpec spec_;
    Image static_;       // chart mode: everything but the VT zone plate, 4:4:4
    void build_static();
    void static_chroma(const Subsampling& ss, Plane& cb, Plane& cr) const;
    void paint_vt_zone(int t, Plane& y) const;
    void paint_full_zone(int t, Plane& y) const;
    void paint_edges(Plane& y) const;
};

} // namespace sc
