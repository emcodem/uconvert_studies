#include "chart.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace sc {

namespace {
constexpr double kPi = 3.141592653589793;

struct Box {
    double x0, y0, x1, y1;   // [x0, x1) x [y0, y1) in pixels
};
struct Shape {
    Box a, b;                // union of two boxes (b may be empty)
    bool two = false;
    double y, cb, cr;
};

bool inside(const Box& r, double tx, double ty) {
    return tx >= r.x0 && tx < r.x1 && ty >= r.y0 && ty < r.y1;
}

// The static shapes of the chart in painting order (later ones cover earlier ones).
std::vector<Shape> shapes(double s) {
    std::vector<Shape> v;
    auto cross = [&](int cx, int cy, double half, double lev) {
        Shape sh;
        sh.a = {(cx - 125) * s, (cy - half) * s, (cx + 125) * s, (cy + half) * s};
        sh.b = {(cx - half) * s, (cy - 125) * s, (cx + half) * s, (cy + 125) * s};
        sh.two = true;
        sh.y = lev; sh.cb = 512.0; sh.cr = 512.0;
        v.push_back(sh);
    };
    // crosses: arms 250 x 18, hard edges; row 2 has a 4-unit line of the other level inside each bar
    struct C { int cx, cy; double lev; double inner; bool has_inner; };
    const C cs[] = {{225, 225, kBlack, 0, false}, {525, 225, kWhite, 0, false},
                    {225, 525, kBlack, kWhite, true}, {525, 525, kWhite, kBlack, true}};
    for (const C& c : cs) {
        cross(c.cx, c.cy, 9, c.lev);
        if (c.has_inner) cross(c.cx, c.cy, 2, c.inner);
    }
    // colour squares: big 250, small 50
    struct Rgb { double r, g, b; };
    const Rgb white{1, 1, 1}, black{0, 0, 0}, red{1, 0, 0}, green{0, 1, 0}, blue{0, 0, 1};
    struct Sq { int bx, by; Rgb big; Rgb sm[4]; };
    const Sq sqs[] = {{700, 100, white, {black, red, green, blue}},
                      {1000, 100, red, {white, black, green, blue}},
                      {700, 400, blue, {white, red, green, black}},
                      {1000, 400, green, {white, black, red, blue}}};
    for (const Sq& q : sqs) {
        Shape sh;
        sh.a = {q.bx * s, q.by * s, (q.bx + 250) * s, (q.by + 250) * s};
        ycc(q.big.r, q.big.g, q.big.b, sh.y, sh.cb, sh.cr);
        v.push_back(sh);
        for (int i = 0; i < 4; ++i) {
            const int x0 = q.bx + 50 + 100 * (i % 2), y0 = q.by + 50 + 100 * (i / 2);
            Shape sm;
            sm.a = {x0 * s, y0 * s, (x0 + 50) * s, (y0 + 50) * s};
            ycc(q.sm[i].r, q.sm[i].g, q.sm[i].b, sm.y, sm.cb, sm.cr);
            v.push_back(sm);
        }
    }
    return v;
}
} // namespace

bool parse_mode(const std::string& s, ChartMode& m) {
    if (s == "chart") { m = ChartMode::Chart; return true; }
    if (s == "zone") { m = ChartMode::Zone; return true; }
    if (s == "hyper") { m = ChartMode::Hyper; return true; }
    if (s == "edges") { m = ChartMode::Edges; return true; }
    return false;
}

const char* mode_name(ChartMode m) {
    switch (m) {
    case ChartMode::Zone: return "zone";
    case ChartMode::Hyper: return "hyper";
    case ChartMode::Edges: return "edges";
    default: return "chart";
    }
}

void ycc(double r, double g, double b, double& y, double& cb, double& cr) {
    const double yy = kKr * r + (1 - kKr - kKb) * g + kKb * b;
    y = 64 + 876 * yy;
    cb = 512 + 896 * (b - yy) / (2 * (1 - kKb));
    cr = 512 + 896 * (r - yy) / (2 * (1 - kKr));
}

Chart::Chart(const ChartSpec& spec) : spec_(spec) {
    if (spec_.w < 16 || spec_.h < 16) throw std::runtime_error("chart size too small");
    if (spec_.period < 1) throw std::runtime_error("period must be at least 1");
    if (spec_.mode == ChartMode::Chart) build_static();
}

void Chart::build_static() {
    const int w = spec_.w, h = spec_.h;
    const double s = w / 1920.0;
    static_.y = Plane(w, h, kGrey);
    static_.cb = Plane(w, h, 512.0);
    static_.cr = Plane(w, h, 512.0);
    for (const Shape& sh : shapes(s)) {
        for (int yi = 0; yi < h; ++yi) {
            const double ty = yi + 0.5;
            double* py = static_.y.row(yi);
            double* pb = static_.cb.row(yi);
            double* pr = static_.cr.row(yi);
            for (int xi = 0; xi < w; ++xi) {
                const double tx = xi + 0.5;
                if (inside(sh.a, tx, ty) || (sh.two && inside(sh.b, tx, ty))) {
                    py[xi] = sh.y; pb[xi] = sh.cb; pr[xi] = sh.cr;
                }
            }
        }
    }
    // gratings: band k carries (k+1) * 6.73 % of the source limit, phase 0 at each band's own origin.
    // Pixel coordinates are integers here (not centres), as in the reference generator.
    using namespace layout;
    for (int k = 0; k < kGratBands; ++k) {
        const double f = (k + 1) * kGratStep * 0.5;               // cycles per source pixel
        const double y0 = (kGratY0 + kGratBandH * k) * s, y1 = (kGratY0 + kGratBandH + kGratBandH * k) * s;
        const double hx0 = kGratHX0 * s, hx1 = kGratHX1 * s, vx0 = kGratVX0 * s, vx1 = kGratVX1 * s;
        const double w2 = 2 * kPi * f;
        for (int yi = 0; yi < h; ++yi) {
            const double yy = yi;
            if (!(yy >= y0 && yy < y1)) continue;
            double* py = static_.y.row(yi);
            for (int xi = 0; xi < w; ++xi) {
                const double xx = xi;
                if (xx >= hx0 && xx < hx1) py[xi] = kGratMid + kGratAmp * std::cos(w2 * (xx - hx0));
                else if (xx >= vx0 && xx < vx1) py[xi] = kGratMid + kGratAmp * std::cos(w2 * (yy - y0));
            }
        }
    }
}

void Chart::paint_vt_zone(int t, Plane& Y) const {
    using namespace layout;
    const double s = spec_.w / 1920.0;
    const double x0 = kZoneX0 * s, x1 = kZoneX1 * s, y0 = kZoneY0 * s, y1 = kZoneY1 * s;
    const int r0 = static_cast<int>(y0), r1 = static_cast<int>(y1);
    const int c0 = static_cast<int>(x0), c1 = static_cast<int>(x1);
    const double hgt = y1 - y0;
    const double den = 2 * hgt / s;
    std::vector<double> T(static_cast<size_t>(c1 - c0));
    for (int c = c0; c < c1; ++c) {
        const double xs = c + 0.5;
        T[c - c0] = kZoneTmax * (xs - x0) / (x1 - x0);           // Hz
    }
    for (int r = r0; r < r1 && r < Y.h; ++r) {
        const double ys = r + 0.5;
        const double d = (y1 - ys) / s;                          // distance from the bottom in 1080 lines
        const double ph_v = kZoneVmax * (d * d) / den;           // integral of the linear frequency ramp
        double* py = Y.row(r);
        for (int c = c0; c < c1 && c < Y.w; ++c) {
            const double ph = ph_v - T[c - c0] * t / 50.0;
            py[c] = kZoneMid + kZoneAmp * std::cos(2 * kPi * ph);
        }
    }
}

void Chart::paint_full_zone(int t, Plane& Y) const {
    using namespace layout;
    const int w = spec_.w, h = spec_.h;
    const double p0 = static_cast<double>(t) / spec_.period;
    const bool hyper = spec_.mode == ChartMode::Hyper;
    // hyper: cos(2 pi k x y), local frequency (k y, k x); the longer half side reaches 0.5 cycles per pixel.
    // zone: cos(2 pi a r^2), local frequency 2 a r; 0.5 cycles per pixel in the corners.
    const double k = 0.5 / (std::max(w, h) / 2.0);
    const double a = 0.5 / (2 * std::hypot(w / 2.0, h / 2.0));
    for (int yi = 0; yi < h; ++yi) {
        const double y = (yi + 0.5) - h / 2.0;
        double* py = Y.row(yi);
        for (int xi = 0; xi < w; ++xi) {
            const double x = (xi + 0.5) - w / 2.0;
            const double ph = hyper ? k * x * y : a * (x * x + y * y);
            py[xi] = kZoneMid + kZoneAmp * std::cos(2 * kPi * (ph + p0));
        }
    }
}

// Each pixel is the average of the pattern over its area, so an edge between two pixels is one intermediate value.
void Chart::paint_edges(Plane& Y) const {
    using namespace layout;
    const int w = spec_.w, h = spec_.h;
    const double sx = w / 1920.0, sy = h / 1080.0;
    auto cover = [](double a, double b, int p) { return std::max(0.0, std::min(b, p + 1.0) - std::max(a, static_cast<double>(p))); };
    auto level = [&](int p, double s, int from, int to, int line, int k) {
        const double d = static_cast<double>(k) / kEdgeN;
        return kEdgeLo + (kEdgeHi - kEdgeLo) * (cover((from + d) * s, (to + d) * s, p) + cover((line + d) * s, (line + 1 + d) * s, p));
    };
    const int split = static_cast<int>(std::lround(kEdgeSplit * sx));
    for (int y = 0; y < h; ++y) {
        const int kh = std::min(kEdgeN - 1, static_cast<int>((y + 0.5) / sy / kEdgeBlkH));
        double* py = Y.row(y);
        for (int x = 0; x < split; ++x) py[x] = level(x, sx, kEdgeH0, kEdgeH1, kEdgeHL, kh);
        for (int x = split; x < w; ++x) {
            const int kv = std::min(kEdgeN - 1, std::max(0, static_cast<int>(((x + 0.5) / sx - kEdgeSplit) / kEdgeBlkV)));
            py[x] = level(y, sy, kEdgeV0, kEdgeV1, kEdgeVL, kv);
        }
    }
}

void Chart::render444(int t, Image& out) const {
    render(t, Subsampling{}, out);
}

void Chart::static_chroma(const Subsampling& ss, Plane& cb, Plane& cr) const {
    const int w = spec_.w, h = spec_.h;
    const int cw = w >> ss.sx, ch = h >> ss.sy;
    cb = Plane(cw, ch, 512.0);
    cr = Plane(cw, ch, 512.0);
    if (spec_.mode != ChartMode::Chart) return;
    if (ss.sx == 0 && ss.sy == 0) { cb = static_.cb; cr = static_.cr; return; }
    const double s = w / 1920.0;
    // chroma sample centres in luma pixel coordinates: left sited horizontally, between lines for 4:2:0
    for (const Shape& sh : shapes(s)) {
        for (int j = 0; j < ch; ++j) {
            const double ty = (j << ss.sy) + 0.5 * (1 << ss.sy);
            for (int i = 0; i < cw; ++i) {
                const double tx = (i << ss.sx) + 0.5;
                if (inside(sh.a, tx, ty) || (sh.two && inside(sh.b, tx, ty))) {
                    cb.at(i, j) = sh.cb; cr.at(i, j) = sh.cr;
                }
            }
        }
    }
}

void Chart::render(int t, const Subsampling& ss, Image& out) const {
    out.ss = ss;
    if (spec_.mode == ChartMode::Chart) {
        out.y = static_.y;
        paint_vt_zone(t, out.y);
    } else {
        out.y = Plane(spec_.w, spec_.h);
        if (spec_.mode == ChartMode::Edges) paint_edges(out.y);
        else paint_full_zone(t, out.y);
    }
    static_chroma(ss, out.cb, out.cr);
}

} // namespace sc
