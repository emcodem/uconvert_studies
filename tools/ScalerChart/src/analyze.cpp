#include "analyze.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <functional>
#include <map>
#include <stdexcept>
#include <string>

#include "numeric.hpp"

namespace sc {
namespace {

// ================================================================================================================
// geometry and slicing (Python slice semantics: [a, b), clamped to the plane)
// ================================================================================================================

struct Geo {
    double ux, uy;
    int X(double v) const { return static_cast<int>(std::lround(v * ux)); }
    int Y(double v) const { return static_cast<int>(std::lround(v * uy)); }
    int sx(double v) const { return std::max(1, static_cast<int>(std::lround(v * ux))); }
    int sy(double v) const { return std::max(1, static_cast<int>(std::lround(v * uy))); }
};

int clampi(int v, int lo, int hi) { return std::min(std::max(v, lo), hi); }

std::vector<double> block(const Plane& p, int y0, int y1, int x0, int x1) {
    y0 = clampi(y0, 0, p.h); y1 = clampi(y1, 0, p.h); x0 = clampi(x0, 0, p.w); x1 = clampi(x1, 0, p.w);
    std::vector<double> v;
    for (int y = y0; y < y1; ++y) for (int x = x0; x < x1; ++x) v.push_back(p.at(x, y));
    return v;
}
std::vector<double> row_vec(const Plane& p, int y, int x0, int x1) {
    std::vector<double> v;
    if (y < 0 || y >= p.h) return v;
    for (int x = clampi(x0, 0, p.w); x < clampi(x1, 0, p.w); ++x) v.push_back(p.at(x, y));
    return v;
}
std::vector<double> col_vec(const Plane& p, int x, int y0, int y1) {
    std::vector<double> v;
    if (x < 0 || x >= p.w) return v;
    for (int y = clampi(y0, 0, p.h); y < clampi(y1, 0, p.h); ++y) v.push_back(p.at(x, y));
    return v;
}
// median along x for each row y0..y1-1 (numpy median axis=1)
std::vector<double> med_rows(const Plane& p, int y0, int y1, int x0, int x1) {
    std::vector<double> v;
    for (int y = y0; y < y1; ++y) v.push_back(median(row_vec(p, y, x0, x1)));
    return v;
}
// median along y for each column x0..x1-1 (numpy median axis=0)
std::vector<double> med_cols(const Plane& p, int y0, int y1, int x0, int x1) {
    std::vector<double> v;
    for (int x = x0; x < x1; ++x) v.push_back(median(col_vec(p, x, y0, y1)));
    return v;
}
std::vector<double> slice(const std::vector<double>& v, int a, int b) {
    a = clampi(a, 0, static_cast<int>(v.size())); b = clampi(b, 0, static_cast<int>(v.size()));
    return a < b ? std::vector<double>(v.begin() + a, v.begin() + b) : std::vector<double>();
}

// Chroma of an image at every luma position (linear interpolation; left sited, 4:2:0 between lines).
void chroma444(const Image& im, Plane& cb, Plane& cr) {
    if (!im.has_chroma()) { cb = Plane(im.y.w, im.y.h, 512.0); cr = cb; return; }
    if (im.ss.sx == 0 && im.ss.sy == 0) { cb = im.cb; cr = im.cr; return; }
    const int w = im.y.w, h = im.y.h;
    cb = Plane(w, h); cr = Plane(w, h);
    const Plane* in[2] = {&im.cb, &im.cr};
    Plane* outp[2] = {&cb, &cr};
    for (int k = 0; k < 2; ++k) {
        const Plane& c = *in[k];
        for (int y = 0; y < h; ++y) {
            const double cy = im.ss.sy ? (y - 0.5) / 2.0 : y;
            const int j0 = clampi(static_cast<int>(std::floor(cy)), 0, c.h - 1), j1 = clampi(j0 + 1, 0, c.h - 1);
            const double fy = std::min(std::max(cy - j0, 0.0), 1.0);
            for (int x = 0; x < w; ++x) {
                const double cx = im.ss.sx ? x / 2.0 : x;
                const int i0 = clampi(static_cast<int>(std::floor(cx)), 0, c.w - 1), i1 = clampi(i0 + 1, 0, c.w - 1);
                const double fx = std::min(std::max(cx - i0, 0.0), 1.0);
                const double a = c.at(i0, j0) * (1 - fx) + c.at(i1, j0) * fx;
                const double b = c.at(i0, j1) * (1 - fx) + c.at(i1, j1) * fx;
                outp[k]->at(x, y) = a * (1 - fy) + b * fy;
            }
        }
    }
}

// windowed-sinc resampling for chroma timing: a band-limited edge keeps its 50 % point wherever it falls between
// samples (linear interpolation moves it by up to a tenth of a pixel)
double lanczos3(double x) {
    if (x == 0) return 1.0;
    if (std::fabs(x) >= 3) return 0.0;
    const double px = kPiD * x;
    return 3 * std::sin(px) * std::sin(px / 3) / (px * px);
}
// out[o] = sum in[n] K((n - p(o)) / s), p(o) = a * o + b, normalised; horizontal or vertical
Plane resample(const Plane& in, int ow, int oh, bool horiz, double a, double b, double s) {
    Plane o(ow, oh);
    const int n_in = horiz ? in.w : in.h, n_out = horiz ? ow : oh;
    const int r = static_cast<int>(std::ceil(3 * s));
    for (int k = 0; k < n_out; ++k) {
        const double p = a * k + b;
        const int c = static_cast<int>(std::floor(p));
        std::vector<std::pair<int, double>> taps;
        double sum = 0;
        for (int n = c - r; n <= c + r + 1; ++n) {
            const double wgt = lanczos3((n - p) / s);
            if (wgt == 0) continue;
            taps.emplace_back(clampi(n, 0, n_in - 1), wgt);
            sum += wgt;
        }
        if (horiz) {
            for (int y = 0; y < oh; ++y) { double v = 0; for (auto& t : taps) v += in.at(t.first, y) * t.second; o.at(k, y) = v / sum; }
        } else {
            for (int x = 0; x < ow; ++x) { double v = 0; for (auto& t : taps) v += in.at(x, t.first) * t.second; o.at(x, k) = v / sum; }
        }
    }
    return o;
}
// chroma plane (left sited; 4:2:0 between lines) to the luma grid
Plane chroma_up_sinc(const Plane& c, const Subsampling& ss, int w, int h) {
    Plane t = ss.sx ? resample(c, w, c.h, true, 0.5, 0.0, 1.0) : c;
    return ss.sy ? resample(t, w, h, false, 0.5, -0.25, 1.0) : t;
}

double py_round(double x) { return std::nearbyint(x); }   // Python round() to an integer: half to even

// ================================================================================================================
// gratings
// ================================================================================================================

struct GratResult {
    std::vector<double> h, v;          // % of band 1 (least squares at the folded frequency)
    std::vector<double> h_pp, v_pp;    // % of band 1 (peak to peak, the document's method)
    std::vector<double> h_img, v_img;  // upscaling: image at (0.5 - f), % of band 1
    std::vector<double> h_abs, v_abs;  // amplitudes in codes
};

double fold(double f) { return std::fabs(f - py_round(f)); }

GratResult gratings(const Plane& f, const Geo& g, double fstep_h, double fstep_v, int n, bool images) {
    GratResult r;
    const int b = static_cast<int>(900 * g.uy) / n;
    const int m = static_cast<int>(std::lround(22 * g.uy));
    const int y50 = g.Y(50);
    const int hx0 = g.X(1325), hx1 = g.X(1425), vx0 = g.X(1525), vx1 = g.X(1625);
    std::vector<double> h, v, hpp, vpp, hi, vi;
    for (int k = 0; k < n; ++k) {
        const double foh_raw = fstep_h * (k + 1), fov_raw = fstep_v * (k + 1);
        const double foh = fold(foh_raw), fov = fold(fov_raw);
        const int r0 = y50 + b * k + m, r1 = y50 + b * (k + 1) - m;
        std::vector<double> ah, av, aih, aiv;
        for (int y = r0; y < r1; y += g.sy(3)) {
            const std::vector<double> sig = row_vec(f, y, hx0, hx1);
            ah.push_back(sine_amp(sig, foh));
            if (images) aih.push_back(sine_amp(sig, 0.5 - foh));
        }
        for (int x = vx0; x < vx1; x += g.sx(5)) {
            const std::vector<double> sig = col_vec(f, x, r0, r1);
            av.push_back(sine_amp(sig, fov));
            if (images) aiv.push_back(sine_amp(sig, 0.5 - fov));
        }
        h.push_back(median(ah));
        v.push_back(median(av));
        if (images) { hi.push_back(median(aih)); vi.push_back(median(aiv)); }
        const std::vector<double> bh = block(f, r0, r1, hx0, hx1), bv = block(f, r0, r1, vx0, vx1);
        hpp.push_back(vmax(bh) - vmin(bh));
        vpp.push_back(vmax(bv) - vmin(bv));
    }
    auto pct = [](const std::vector<double>& x, double ref) {
        std::vector<double> o;
        for (double a : x) o.push_back(100 * a / ref);
        return o;
    };
    r.h_abs = h; r.v_abs = v;
    r.h = pct(h, h[0]); r.v = pct(v, v[0]);
    r.h_pp = pct(hpp, hpp[0]); r.v_pp = pct(vpp, vpp[0]);
    if (images) { r.h_img = pct(hi, h[0]); r.v_img = pct(vi, v[0]); }
    return r;
}

// frequency (in the units of f) where the response falls below 50 %, linear between bands; NaN if it does not
double x50(const std::vector<double>& v, const std::vector<double>& f) {
    for (size_t i = 0; i + 1 < v.size(); ++i)
        if (v[i] >= 50 && 50 > v[i + 1]) return f[i] + (v[i] - 50) / (v[i] - v[i + 1]) * (f[i + 1] - f[i]);
    return kNaN;
}

// ================================================================================================================
// crosses
// ================================================================================================================

std::array<double, 3> ring(const std::vector<double>& p, int lo, int hi, double gr, double b, int m2, int m3) {
    const double s = std::fabs(b - gr);
    const double sg = (gr - b) > 0 ? 1.0 : ((gr - b) < 0 ? -1.0 : 0.0);
    const int n = static_cast<int>(p.size());
    double before = 0, after = 0, inside = 0;
    bool any_b = false, any_a = false, any_i = false;
    double mb = -1e300, ma = -1e300, mi = -1e300;
    for (int i = 0; i < lo - m2 && i < n; ++i) { mb = std::max(mb, sg * (p[i] - gr)); any_b = true; }
    for (int i = std::max(hi + m3, 0); i < n; ++i) { ma = std::max(ma, sg * (p[i] - gr)); any_a = true; }
    for (int i = std::max(lo + m3, 0); i < hi - m2 && i < n; ++i) { mi = std::max(mi, sg * (b - p[i])); any_i = true; }
    if (any_b) before = std::max(0.0, mb);
    if (any_a) after = std::max(0.0, ma);
    if (any_i) inside = std::max(0.0, mi);
    return {100 * before / s, 100 * after / s, 100 * inside / s};
}

struct CrossProfiles {
    std::vector<double> pv, ph;    // vertical profile across the horizontal arm, horizontal profile across the vertical arm
    double grey = 0, bar = 0;
    int half = 40, lo = 32, hi = 48, m2 = 2, m3 = 3;
};

CrossProfiles cross_profiles(const Plane& f, const Geo& g, int cx, int cy, double bar_level_known, bool measure_bar) {
    CrossProfiles c;
    const int X = g.X(cx), Y = g.Y(cy);
    c.grey = median(block(f, g.Y(cy - 100), g.Y(cy - 60), g.X(cx - 110), g.X(cx - 70)));
    const int hv = static_cast<int>(std::lround(40 * g.uy)), hh = static_cast<int>(std::lround(40 * g.ux));
    c.pv = med_rows(f, Y - hv, Y + hv + 1, g.X(cx - 100), g.X(cx - 50));
    c.ph = med_cols(f, g.Y(cy - 100), g.Y(cy - 50), X - hh, X + hh + 1);
    c.half = hv;
    const int e = static_cast<int>(std::lround(8 * g.uy));
    c.lo = hv - e; c.hi = hv + e;
    c.m2 = std::max(1, static_cast<int>(std::lround(2 * g.uy)));
    c.m3 = std::max(1, static_cast<int>(std::lround(3 * g.uy)));
    const int q = static_cast<int>(std::lround(4 * g.uy));
    c.bar = measure_bar ? median(slice(c.pv, hv - q, hv + q + 1)) : bar_level_known;
    return c;
}

// ring() on both profiles; the horizontal profile uses the horizontal scale
void cross_ring(const CrossProfiles& c, const Geo& g, std::array<double, 3>& V, std::array<double, 3>& H) {
    V = ring(c.pv, c.lo, c.hi, c.grey, c.bar, c.m2, c.m3);
    const int hh = static_cast<int>(std::lround(40 * g.ux)), e = static_cast<int>(std::lround(8 * g.ux));
    const int m2 = std::max(1, static_cast<int>(std::lround(2 * g.ux))), m3 = std::max(1, static_cast<int>(std::lround(3 * g.ux)));
    H = ring(c.ph, hh - e, hh + e, c.grey, c.bar, m2, m3);
}

double cross50(const std::vector<double>& p, double lo, double hi) {
    const double m = (lo + hi) / 2;
    for (size_t i = 0; i + 1 < p.size(); ++i) {
        const double d0 = p[i] - m, d1 = p[i + 1] - m;
        if (d0 == 0 || d0 * d1 < 0) return i + d0 / (d0 - d1);
    }
    return kNaN;
}

// Halo split of one side of an edge (x ascending away from the edge, err > 0 = beyond the stable level):
// overshoot = first lobe, ringing = largest error after the first return, length = last x with |err| > 1 %.
void halo_side(const std::vector<double>& x, const std::vector<double>& err, double& ov, double& ring_v, double& len) {
    const size_t n = err.size();
    size_t i = n;
    for (size_t k = 0; k < n; ++k) if (err[k] > 0) { i = k; break; }
    size_t j = n;
    for (size_t k = i; k < n; ++k) if (err[k] <= 0) { j = k; break; }
    ov = 0;
    for (size_t k = i; k < j; ++k) ov = std::max(ov, err[k]);
    ring_v = 0;
    for (size_t k = j; k < n; ++k) ring_v = std::max(ring_v, std::fabs(err[k]));
    len = 0;
    for (size_t k = 0; k < n; ++k) if (std::fabs(err[k]) > 0.01) len = x[k];
}

// Overshoot / ringing / length (max over both outer sides of the bar) for one profile, in % and output pixels.
// step = distance of two samples in output pixels; samples closer than skip to the 50 % point are left out.
std::array<double, 3> halo_split(const std::vector<double>& p, double gr, double b, double step = 1.0, double skip = 0.75) {
    const double s = std::fabs(b - gr), sg = gr > b ? 1.0 : -1.0;
    const int n = static_cast<int>(p.size());
    // 50 % crossings: first from the start, first from the end
    const double xa = cross50(p, gr, b);
    std::vector<double> rp(p.rbegin(), p.rend());
    const double xb_r = cross50(rp, gr, b);
    std::array<double, 3> out{0, 0, 0};
    if (!std::isfinite(xa) || !std::isfinite(xb_r)) return {kNaN, kNaN, kNaN};
    const double xb = (n - 1) - xb_r;
    for (int side = 0; side < 2; ++side) {
        std::vector<double> xs, es;
        if (side == 0) {
            for (int i = static_cast<int>(std::floor(xa)); i >= 0; --i) {
                const double d = (xa - i) * step;
                if (d > skip) { xs.push_back(d); es.push_back(sg * (p[i] - gr) / s); }
            }
        } else {
            for (int i = static_cast<int>(std::ceil(xb)); i < n; ++i) {
                const double d = (i - xb) * step;
                if (d > skip) { xs.push_back(d); es.push_back(sg * (p[i] - gr) / s); }
            }
        }
        double ov, rg, len;
        halo_side(xs, es, ov, rg, len);
        out[0] = std::max(out[0], 100 * ov);
        out[1] = std::max(out[1], 100 * rg);
        out[2] = std::max(out[2], len);
    }
    return out;
}

// The signal between the samples: ideal sinc reconstruction at n points per sample. Beyond its ends the profile stays at
// the level base, so the sum over its samples is exact.
std::vector<double> sinc_up(const std::vector<double>& p, double base, int n) {
    std::vector<double> o;
    if (p.empty()) return o;
    o.reserve((p.size() - 1) * n + 1);
    for (size_t k = 0; k <= (p.size() - 1) * n; ++k) {
        if (k % n == 0) { o.push_back(p[k / n]); continue; }
        const double x = static_cast<double>(k) / n;
        double v = 0;
        for (size_t i = 0; i < p.size(); ++i) {
            const double t = kPiD * (x - static_cast<double>(i));
            v += (p[i] - base) * std::sin(t) / t;
        }
        o.push_back(base + v);
    }
    return o;
}

// halo_split() on the reconstructed signal. fields: the profile is woven, each field is reconstructed on its own (the
// worse one counts, length in field lines).
std::array<double, 3> halo_recon(const std::vector<double>& p, double gr, double b, bool fields) {
    const int n = 16, nf = fields ? 2 : 1;
    std::array<double, 3> out{0, 0, 0};
    for (int f = 0; f < nf; ++f) {
        std::vector<double> q;
        for (size_t i = f; i < p.size(); i += nf) q.push_back(p[i]);
        const std::array<double, 3> h = halo_split(sinc_up(q, gr, n), gr, b, 1.0 / n, 0.0);
        for (int k = 0; k < 3; ++k) out[k] = std::isfinite(h[k]) ? std::max(out[k], h[k]) : kNaN;
    }
    return out;
}

// ================================================================================================================
// VT zone plate
// ================================================================================================================

using Mat = std::vector<std::vector<double>>;   // [row][column]

// rolling amplitude per field: sqrt(2) * std over 16 field lines; 8 columns; mean over frames
Mat envelope(const std::vector<const Plane*>& frames, int parity, const Geo& g) {
    const int y0 = g.Y(700), y1 = g.Y(1000);
    const int win = static_cast<int>(std::lround(16 * g.uy));
    const int hw = static_cast<int>(std::lround(4 * g.ux));
    Mat acc;
    for (const Plane* f : frames) {
        std::vector<std::vector<double>> cols(8);
        for (int i = 0; i < 8; ++i) {
            const int x = g.X(110 + 160 * i);
            for (int y = y0 + parity; y < y1; y += 2) cols[i].push_back(median(row_vec(*f, y, x - hw, x + hw + 1)));
        }
        const int nl = static_cast<int>(cols[0].size()), nr = nl - win + 1;
        if (acc.empty()) acc.assign(static_cast<size_t>(std::max(nr, 0)), std::vector<double>(8, 0.0));
        for (int r = 0; r < nr; ++r)
            for (int i = 0; i < 8; ++i) acc[r][i] += std::sqrt(2.0) * stdev(cols[i].data() + r, static_cast<size_t>(win));
    }
    for (auto& row : acc) for (double& v : row) v /= frames.size();
    return acc;
}

// progressive output: rolling amplitude over 32 frame lines (no field split), 8 columns, mean over frames; rows are
// sampled every second line so that they line up with the field envelope's rows
Mat envelope_frames(const std::vector<const Plane*>& frames, const Geo& g, size_t rows) {
    const int y0 = g.Y(700), y1 = g.Y(1000);
    const int win = static_cast<int>(std::lround(32 * g.uy));
    const int hw = static_cast<int>(std::lround(4 * g.ux));
    Mat acc(rows, std::vector<double>(8, 0.0));
    for (const Plane* f : frames) {
        for (int i = 0; i < 8; ++i) {
            const int x = g.X(110 + 160 * i);
            std::vector<double> col;
            for (int y = y0; y < y1; ++y) col.push_back(median(row_vec(*f, y, x - hw, x + hw + 1)));
            for (size_t r = 0; r < rows; ++r) {
                const size_t a = 2 * r;
                if (a + win <= col.size()) acc[r][i] += std::sqrt(2.0) * stdev(col.data() + a, static_cast<size_t>(win));
            }
        }
    }
    for (auto& row : acc) for (double& v : row) v /= frames.size();
    return acc;
}

// local vertical frequency per envelope row (cycles per 1080 frame line) and the source plate amplitude per column
void zone_ref(const Plane& src, int out_h, int n_rows, std::vector<double>& vf, std::vector<double>& amp) {
    const double k = src.w / 1920.0;                 // source pixels per layout unit
    const double r = static_cast<double>(src.h) / out_h;   // source lines per output line
    const int x = static_cast<int>(std::lround(110 * k));
    const int y0 = static_cast<int>(std::lround(700 * k)), y1 = static_cast<int>(std::lround(1000 * k));
    const std::vector<double> col = col_vec(src, x, y0, y1);
    const int len = static_cast<int>(std::lround(32 * r));
    vf.clear();
    for (int i = 0; i < n_rows; ++i) {
        const int a = static_cast<int>(std::lround(2 * r * i));
        const std::vector<double> w = slice(col, a, a + len);
        vf.push_back(k * padded_fft_peak(w, 4096) / 4096.0);
    }
    amp.clear();
    for (int i = 0; i < 8; ++i) {
        const int xi = static_cast<int>(std::lround((110 + 160 * i) * k));
        const std::vector<double> c = col_vec(src, xi, y0, static_cast<int>(std::lround(940 * k)));
        amp.push_back(std::sqrt(2.0) * stdev(c));
    }
}

const double kZV[] = {0.10, 0.17, 0.23, 0.30, 0.40, 0.45};

struct ZoneResult {
    std::vector<double> v, still, fast;
    double spread = kNaN;
    std::vector<double> onset;     // per column: V frequency where the gain first drops below 0.9 (from the bottom)
    Mat gain;                      // [row][column]
    std::vector<double> vf;
};

ZoneResult zone_measure(const Mat& env, const Mat& env_onset, const std::vector<double>& ref, const std::vector<double>& vf) {
    ZoneResult z;
    z.vf = vf;
    const size_t nr = std::min(env.size(), vf.size());
    z.gain.assign(nr, std::vector<double>(8));
    for (size_t r = 0; r < nr; ++r) for (int i = 0; i < 8; ++i) z.gain[r][i] = env[r][i] / ref[i];
    const double vmx = vmax(std::vector<double>(vf.begin(), vf.begin() + nr));
    for (double v : kZV) {
        if (!(v <= vmx + 0.01)) continue;
        size_t best = 0;
        double bd = 1e300;
        for (size_t r = 0; r < nr; ++r) { const double d = std::fabs(vf[r] - v); if (d < bd) { bd = d; best = r; } }
        z.v.push_back(vf[best]);
        z.still.push_back(z.gain[best][0]);
        z.fast.push_back(z.gain[best][7]);
    }
    double sp = -1e300;
    for (size_t r = 0; r < nr; ++r) {
        if (!(vf[r] >= 0.08)) continue;
        const double d = *std::max_element(z.gain[r].begin(), z.gain[r].end()) - *std::min_element(z.gain[r].begin(), z.gain[r].end());
        sp = std::max(sp, d);
    }
    z.spread = sp > -1e300 ? sp : kNaN;
    // onset of the amplitude reduction per column: rows run top (high V) to bottom (low V)
    for (int i = 0; i < 8; ++i) {
        double on = vmx;
        for (size_t rr = std::min(nr, env_onset.size()); rr-- > 0;) {
            if (vf[rr] < 0.08) continue;
            if (env_onset[rr][i] / ref[i] < 0.9) { on = vf[rr]; break; }
        }
        z.onset.push_back(on);
    }
    return z;
}

// analytic VT plate value at an output pixel (layout coordinates), source frame t
double vt_plate_at(double lx, double ly, double t) {
    using namespace layout;
    const double d = kZoneY1 - ly;                       // 1080 lines from the bottom
    const double ph_v = kZoneVmax * d * d / (2.0 * (kZoneY1 - kZoneY0));
    const double T = kZoneTmax * (lx - kZoneX0) / (kZoneX1 - kZoneX0);
    return kZoneMid + kZoneAmp * std::cos(2 * kPiD * (ph_v - T * t / 50.0));
}

// ================================================================================================================
// chroma timing and ringing
// ================================================================================================================

struct ChromaResult { double dx = kNaN, dy = kNaN, ring = kNaN; };

// levels: grey and red-square luma / Cr; the defaults are the design values (as the reference measurement)
ChromaResult chroma_proto(const Plane& fy, const Plane& fv, const Geo& g, double yl = 512.0, double yh = 64 + 876 * 0.2126,
                          double cl = 512.0, double ch = 960.0) {
    const std::vector<double> hy = row_vec(fy, g.Y(125), g.X(980), g.X(1020)), hc = row_vec(fv, g.Y(125), g.X(980), g.X(1020));
    const std::vector<double> vy = col_vec(fy, g.X(1125), g.Y(80), g.Y(120)), vc = col_vec(fv, g.X(1125), g.Y(80), g.Y(120));
    ChromaResult r;
    r.dx = cross50(hy, yl, yh) - cross50(hc, cl, ch);
    r.dy = cross50(vy, yl, yh) - cross50(vc, cl, ch);
    const double ring = std::max({vmax(hc) - ch, cl - vmin(hc), vmax(vc) - ch, cl - vmin(vc), 0.0});
    r.ring = ring / (ch - cl) * 100;
    return r;
}

struct SquareDef { int bx, by; std::array<double, 3> big; std::array<std::array<double, 3>, 4> sm; };
std::vector<SquareDef> square_defs() {
    const std::array<double, 3> W{1, 1, 1}, K{0, 0, 0}, R{1, 0, 0}, G{0, 1, 0}, B{0, 0, 1};
    return {{700, 100, W, {K, R, G, B}}, {1000, 100, R, {W, K, G, B}}, {700, 400, B, {W, R, G, K}}, {1000, 400, G, {W, K, R, B}}};
}
std::array<double, 3> ycc_of(const std::array<double, 3>& rgb) {
    std::array<double, 3> o;
    ycc(rgb[0], rgb[1], rgb[2], o[0], o[1], o[2]);
    return o;
}
bool is_primary(const std::array<double, 3>& c) {
    return c[0] + c[1] + c[2] == 1.0;
}
// R'G'B' (0..1) from 10-bit Y, Cb, Cr (BT.709)
std::array<double, 3> rgb_of(double y, double cb, double cr) {
    const double Y = (y - 64) / 876, Pb = (cb - 512) / 896, Pr = (cr - 512) / 896;
    const double R = Y + 2 * (1 - kKr) * Pr, B = Y + 2 * (1 - kKb) * Pb;
    const double G = (Y - kKr * R - kKb * B) / (1 - kKr - kKb);
    return {R, G, B};
}

// ================================================================================================================
// estimation helpers for the chart self-checks
// ================================================================================================================

// frequency (cycles per sample) of a clean sinusoid in [lo, hi]: grid, then golden section on the fit residual
double est_freq(const std::vector<double>& sig, double lo, double hi) {
    auto cost = [&](double f) { double r; sine_amp(sig, f, &r); return r; };
    const int N = 400;
    double best = lo, bc = 1e300;
    for (int i = 0; i <= N; ++i) {
        const double f = lo + (hi - lo) * i / N;
        const double c = cost(f);
        if (c < bc) { bc = c; best = f; }
    }
    double a = std::max(lo, best - (hi - lo) / N), b = std::min(hi, best + (hi - lo) / N);
    const double gr = (std::sqrt(5.0) - 1) / 2;
    double c = b - gr * (b - a), d = a + gr * (b - a);
    for (int it = 0; it < 80; ++it) {
        if (cost(c) < cost(d)) b = d; else a = c;
        c = b - gr * (b - a); d = a + gr * (b - a);
    }
    return (a + b) / 2;
}

// least-squares line y = a + b x; returns value at x0
double line_at(const std::vector<double>& x, const std::vector<double>& y, double x0) {
    const double mx = mean(x), my = mean(y);
    double sxy = 0, sxx = 0;
    for (size_t i = 0; i < x.size(); ++i) { sxy += (x[i] - mx) * (y[i] - my); sxx += (x[i] - mx) * (x[i] - mx); }
    const double b = sxx > 0 ? sxy / sxx : 0;
    return my + b * (x0 - mx);
}

// local V frequency (cycles per 1080 line) of the VT plate of a source frame at several layout heights
std::vector<double> vt_local_freqs(const Plane& src, const std::vector<double>& ly_centres, double col_lx) {
    const double k = src.w / 1920.0;
    const int x = static_cast<int>(std::lround(col_lx * k));
    std::vector<double> out;
    for (double ly : ly_centres) {
        const int len = static_cast<int>(std::lround(32 * k));
        const int a = static_cast<int>(std::lround(ly * k)) - len / 2;
        const std::vector<double> w = col_vec(src, x, a, a + len);
        const double expect = layout::kZoneVmax * (layout::kZoneY1 - ly) / (layout::kZoneY1 - layout::kZoneY0) / k;
        const double f = est_freq(w, std::max(0.001, expect - 0.03 / k), std::min(0.5, expect + 0.03 / k));
        out.push_back(f * k);
    }
    return out;
}

std::string fmt(double x, int d = 2) { return fmt_num(x, d); }

} // namespace

// ================================================================================================================
// public
// ================================================================================================================

int default_source_frames(ChartMode m) { return m == ChartMode::Chart ? 8 : 2; }

std::string thresholds_json(const Thresholds& t) {
    JsonWriter w;
    w.begin_object();
    w.num("passband_lo", t.passband_lo); w.num("passband_hi", t.passband_hi);
    w.num("alias_from", t.alias_from); w.num("alias_max", t.alias_max);
    w.num("up_min", t.up_min); w.num("up_image_max", t.up_image_max);
    w.num("kell_lo", t.kell_lo); w.num("kell_hi", t.kell_hi);
    w.num("h_min", t.h_min); w.num("vroll_lo", t.vroll_lo); w.num("vroll_hi", t.vroll_hi);
    w.num("twitter_max", t.twitter_max);
    w.num("ring_max", t.ring_max); w.num("ring_len_max", t.ring_len_max);
    w.num("thin_lo", t.thin_lo); w.num("thin_hi", t.thin_hi);
    w.num("flicker_max", t.flicker_max); w.num("vt_dv_max", t.vt_dv_max);
    w.num("chroma_offset_max", t.chroma_offset_max); w.num("chroma_mismatch_max", t.chroma_mismatch_max);
    w.num("chroma_ring_max", t.chroma_ring_max);
    w.num("level_tol", t.level_tol); w.num("colour_tol", t.colour_tol);
    w.num("zp_alias_max", t.zp_alias_max); w.num("zp_alias2_max", t.zp_alias2_max); w.num("zp_twit_max", t.zp_twit_max);
    w.num("match_grat", t.match_grat); w.num("match_ring", t.match_ring); w.num("match_px", t.match_px);
    w.num("match_zone", t.match_zone); w.num("match_other", t.match_other);
    w.end_object();
    std::string s = w.text();
    // re-indent as a nested object
    std::string o;
    for (char c : s) { o += c; if (c == '\n') o += "  "; }
    return o;
}

namespace {

struct RowDef { const char* id; const char* sec; const char* title; };
const RowDef kRows[] = {
    {"R1", "1, Fig. 1", "UHD-originated HD has more energy near the HD limit"},
    {"R2", "1.1 (1)", "trade-off: filter complexity"},
    {"R3", "1.1 (2)", "trade-off: sharpness (passband)"},
    {"R4", "1.1 (3)", "trade-off: luma and chroma ringing"},
    {"R5", "1.1 (4)", "trade-off: visible aliasing"},
    {"R6", "1.1 (5)", "trade-off: static and dynamic resolution"},
    {"R7", "1.1 (6)", "trade-off: temporal effects"},
    {"R8", "1.1", "1080p-originated vs 2160p-originated input"},
    {"R9", "1.1", "aliasing already present may be made worse"},
    {"R10", "1.1", "genres differ"},
    {"R11", "1.1", "one formal description of a filter's output"},
    {"R12", "1.1", "use with complex videos of the genre"},
    {"X1", "1.1", "second device tuned to match the first"},
    {"X2", "1.1", "two parameter profiles (HD and UHD content)"},
    {"N1", "1.1 Note 1", "no settings recommended"},
    {"N2", "1.1 Note 2", "aliasing in the document's own pictures"},
    {"U1", "2", "conversion under test"},
    {"U2", "2.2 (1)", "chart format: 10-bit or more, no 8-bit steps"},
    {"U3", "2.2 (1)", "levels kept (EBU R 103)"},
    {"U4", "2.2 (1)", "frames mapped directly (no temporal interpolation)"},
    {"U5", "2.2 (2)", "no channel filtering of the chart"},
    {"U6", "2.2 (3)", "no colour conversion (BT.709, nominal range)"},
    {"G1", "2.2.1, Table 1", "grating frequencies"},
    {"G2", "2.2.1", "2160p to 1080p: bands above the limit removed"},
    {"G3", "2.2.1", "1080p to 2160p: no reduction, no images"},
    {"G4", "2.2.1", "interlacing: Kell factor about 0.7"},
    {"G5", "2.2.1", "2160p to 1080i: H as progressive, V roll-off lower"},
    {"G6", "2.2.1", "1080p to 1080i: minimal H roll-off, V from about the 4th grating"},
    {"G7", "2.2.1", "grating amplitudes in % of the lowest grating"},
    {"G8", "2.2.1", "high top gratings mean visible aliasing"},
    {"G9", "2.2.1", "max - min code values per grating"},
    {"Z1", "2.2.2", "VT plate axes"},
    {"Z2", "2.2.2, Fig. 4", "VT aliasing at the moving end"},
    {"Z3", "2.2.2", "temporal filtering: onset height left vs right"},
    {"Z4", "2.2.2", "VT plate frequencies equal at 2160p and 1080p"},
    {"Z5", "2.2.2", "rolling vertical amplitude at fixed horizontal intervals"},
    {"C1", "2.2.3", "steps grey to black and white"},
    {"C2", "2.2.3", "ringing before and after each step"},
    {"C3", "2.2.3", "vertical vs horizontal arms"},
    {"C4", "2.2.3", "overshoot, ringing and ring length"},
    {"C5", "Fig. 5", "double-line crosses: inner line contrast"},
    {"C6", "2.2.3", "double-line crosses: ringing"},
    {"C7", "1.1 (6), 2.2.3", "interlaced line flicker at horizontal edges"},
    {"C8", "2.2.3", "overshoot, ringing and ring length between the pixels"},
    {"K1", "2.2.4", "colour squares: exact BT.709 colours"},
    {"K2", "2.2.4", "no white or black pixels at the small squares (luma / chroma timing)"},
    {"K3", "2.2.4", "chroma ringing at the colour steps"},
    {"K4", "2.2.4", "viewed from directly in front"},
    {"M1", "1.1 (2)", "zone plate: passband kept"},
    {"M2", "1.1 (4), 2.2.1", "zone plate: aliasing (moire)"},
    {"M3", "1.1 (6), 2.2.1", "zone plate: twitter (interlaced)"},
    {"E1", "2.2.3", "edges at 16 positions: pixel values"},
    {"E2", "2.2.3", "edges at 16 positions: between the pixels"},
    {"E3", "2.2.3", "edges at 16 positions: between the pixels, linear light"},
    {"E4", "2.2.3", "edges at 16 positions: same width and brightness everywhere"},
    {"B1", "3", "bibliography"},
};

Result pf(bool ok) { return ok ? Result::Pass : Result::Fail; }

bool all_finite(const std::vector<double>& v) {
    for (double x : v) if (!std::isfinite(x)) return false;
    return !v.empty();
}

// K2 on one picture (output or source): chroma timing of the red square's edges against luma, and the luma error
// against luma predicted from chroma around the R / G / B small squares. Chroma is upsampled with a windowed sinc;
// for subsampled chroma luma goes through the same decimation and upsampling, so that the subsampling itself is
// no mismatch. Flat colours are measured, so that colour accuracy (U3 / U6) does not count here.
struct K2Measure { double dx = 0, dy = 0, white = 0, black = 0; };
// bw_x, bw_y: chroma sample step in pixels of this picture, the coarser of source and output chroma; luma and chroma
// are compared at that bandwidth (luma detail chroma never carried is no mismatch)
K2Measure k2_measure(const Image& im, const Geo& g, double bw_x, double bw_y) {
    K2Measure m;
    const Plane& fy = im.y;
    Plane cb, cr;
    if (im.has_chroma() && (im.ss.sx || im.ss.sy)) {
        cb = chroma_up_sinc(im.cb, im.ss, fy.w, fy.h);
        cr = chroma_up_sinc(im.cr, im.ss, fy.w, fy.h);
    } else {
        chroma444(im, cb, cr);
    }
    Plane ly = fy;
    if (bw_x > 1 + 1e-9)
        for (Plane* p : {&ly, &cb, &cr}) *p = resample(*p, p->w, p->h, true, 1.0, 0.0, bw_x);
    if (bw_y > 1 + 1e-9)
        for (Plane* p : {&ly, &cb, &cr}) *p = resample(*p, p->w, p->h, false, 1.0, 0.0, bw_y);
    // timing on luma and the unfiltered chroma
    Plane cr_raw;
    if (im.has_chroma() && (im.ss.sx || im.ss.sy)) cr_raw = chroma_up_sinc(im.cr, im.ss, fy.w, fy.h);
    else { Plane t; chroma444(im, t, cr_raw); }
    auto flat_of = [&](const Plane& yp, double lx, double lyy) {
        auto md = [&](const Plane& p) {
            return median(block(p, g.Y(lyy) - g.sy(5), g.Y(lyy) + g.sy(5), g.X(lx) - g.sx(5), g.X(lx) + g.sx(5)));
        };
        return std::array<double, 3>{md(yp), md(cb), md(cr)};
    };
    auto flat = [&](double lx, double lyy) { return flat_of(ly, lx, lyy); };
    const auto grey0 = flat_of(fy, 50, 50), red0 = flat_of(fy, 1125, 225);
    auto cr_flat = [&](double lx, double lyy) {
        return median(block(cr_raw, g.Y(lyy) - g.sy(5), g.Y(lyy) + g.sy(5), g.X(lx) - g.sx(5), g.X(lx) + g.sx(5)));
    };
    const std::array<double, 3> grey{grey0[0], 0, cr_flat(50, 50)}, red{red0[0], 0, cr_flat(1125, 225)};
    const ChromaResult cp = chroma_proto(fy, cr_raw, g, grey[0], red[0], grey[2], red[2]);
    m.dx = cp.dx; m.dy = cp.dy;
    // the mismatch judges the shape only (timing is dx / dy): chroma moved onto luma first
    if (std::isfinite(m.dx) && std::isfinite(m.dy) && (m.dx != 0 || m.dy != 0)) {
        for (Plane* p : {&cb, &cr}) {
            if (m.dx != 0) *p = resample(*p, p->w, p->h, true, 1.0, -m.dx, 1.0);
            if (m.dy != 0) *p = resample(*p, p->w, p->h, false, 1.0, -m.dy, 1.0);
        }
    }
    for (const auto& q : square_defs()) {
        const auto big = flat(q.bx + 125, q.by + 125);
        for (int i = 0; i < 4; ++i) {
            if (!is_primary(q.sm[i])) continue;
            const auto sm = flat(q.bx + 75 + 100 * (i % 2), q.by + 75 + 100 * (i / 2));
            const double dcb = sm[1] - big[1], dcr = sm[2] - big[2], n2 = dcb * dcb + dcr * dcr;
            if (n2 < 1) continue;
            const int x0 = q.bx + 50 + 100 * (i % 2), y0 = q.by + 50 + 100 * (i / 2);
            const int X0 = g.X(x0), X1 = g.X(x0 + 50), Y0 = g.Y(y0), Y1 = g.Y(y0 + 50);
            const int bw = g.sx(3), bh = g.sy(3);
            auto visit = [&](int x, int y) {
                const double a = ((cb.at(x, y) - big[1]) * dcb + (cr.at(x, y) - big[2]) * dcr) / n2;
                const double ac = std::min(std::max(a, -0.5), 1.5);
                const double pred = big[0] + ac * (sm[0] - big[0]);
                const double e = 100 * (ly.at(x, y) - pred) / 876;
                m.white = std::max(m.white, e);
                m.black = std::max(m.black, -e);
            };
            const int inx = g.X(4), iny = g.Y(4);
            for (int y = Y0 + iny; y < Y1 - iny; ++y) {           // left and right edges
                for (int x = X0 - bw; x < X0 + bw; ++x) visit(x, y);
                for (int x = X1 - bw; x < X1 + bw; ++x) visit(x, y);
            }
            for (int x = X0 + inx; x < X1 - inx; ++x) {           // top and bottom edges
                for (int y = Y0 - bh; y < Y0 + bh; ++y) visit(x, y);
                for (int y = Y1 - bh; y < Y1 + bh; ++y) visit(x, y);
            }
        }
    }
    return m;
}

struct Ctx {
    const AnalyzeSpec& spec;
    const std::vector<Image>& out;
    const std::vector<Image>& src;
    Report& rep;
    Geo g;
    bool inter;
    std::string conv;        // "2160p to 1080p", ...
    std::string proto;       // compatibility JSON
};

std::string conversion_name(const AnalyzeSpec& s) {
    const int sh = s.chart.h, oh = s.out_h;
    const char* o = s.interlaced ? "i" : "p";
    if (sh == 2160 && oh == 1080) return std::string("2160p to 1080") + o;
    if (sh == 1080 && oh == 1080 && s.interlaced) return "1080p to 1080i";
    if (sh == 1080 && oh == 2160 && !s.interlaced) return "1080p to 2160p";
    char b[96];
    std::snprintf(b, sizeof b, "other (%dx%dp to %dx%d%s)", s.chart.w, s.chart.h, s.out_w, s.out_h, o);
    return b;
}

// ---------------------------------------------------------------------------------------------------------------
// chart mode
// ---------------------------------------------------------------------------------------------------------------

// Vertical response from the still (left) end of the VT plate, which sweeps 0 to 0.5 cycles per 1080 line and so
// reaches past the top grating (80.8 % of the limit). Per window of 16 lines (layout units): least-squares fit of
// cos and sin of the plate's known phase plus a constant, over all output frames and the columns at layout x
// 106..126 (temporal frequency below 0.6 Hz, phase included in the model); gain = fitted amplitude / plate
// amplitude. v50: the frequency (% of the output line limit) where the gain first falls below 0.5 coming from
// low frequencies, linear between windows; NaN if it never does up to the limit.
struct ZoneV { std::vector<double> f_pct, gain; double v50 = kNaN; };

ZoneV zone_still_v(const Ctx& c) {
    using namespace layout;
    const Geo& g = c.g;
    const AnalyzeSpec& sp = c.spec;
    ZoneV z;
    const int x0 = g.X(106), x1 = std::max(g.X(126), x0 + 1);
    const int ya = g.Y(kZoneY0), yb = g.Y(kZoneY1);
    const int win = std::max(8, g.sy(16)), step = g.sy(2);
    const double lim = 0.5 * sp.out_h / 1080.0;              // output line limit, cycles per 1080 line
    const int first = sp.tff ? 0 : 1;
    std::vector<std::pair<double, double>> pts;
    for (int y = ya; y + win <= yb; y += step) {
        double A[3][4] = {{0}};
        for (size_t n = 0; n < c.out.size(); ++n) {
            for (int yy = y; yy < y + win; ++yy) {
                const double t = c.inter ? 2.0 * n + ((yy & 1) == first ? 0 : 1) : static_cast<double>(n);
                const double ly = (yy + 0.5) / g.uy, d = kZoneY1 - ly;
                const double ph_v = kZoneVmax * d * d / (2.0 * (kZoneY1 - kZoneY0));
                for (int x = x0; x < x1; ++x) {
                    const double T = kZoneTmax * ((x + 0.5) / g.ux - kZoneX0) / (kZoneX1 - kZoneX0);
                    const double ph = 2 * kPiD * (ph_v - T * t / 50.0);
                    const double v[3] = {std::cos(ph), std::sin(ph), 1.0};
                    const double o = c.out[n].y.at(x, yy);
                    for (int i = 0; i < 3; ++i) {
                        for (int j = 0; j < 3; ++j) A[i][j] += v[i] * v[j];
                        A[i][3] += v[i] * o;
                    }
                }
            }
        }
        // Gaussian elimination with partial pivoting
        bool ok = true;
        for (int i = 0; i < 3 && ok; ++i) {
            int pv = i;
            for (int k = i + 1; k < 3; ++k) if (std::fabs(A[k][i]) > std::fabs(A[pv][i])) pv = k;
            for (int j = 0; j < 4; ++j) std::swap(A[i][j], A[pv][j]);
            if (std::fabs(A[i][i]) < 1e-9) { ok = false; break; }
            for (int k = 0; k < 3; ++k) {
                if (k == i) continue;
                const double m = A[k][i] / A[i][i];
                for (int j = i; j < 4; ++j) A[k][j] -= m * A[i][j];
            }
        }
        if (!ok) continue;
        const double a = A[0][3] / A[0][0], b = A[1][3] / A[1][1];
        const double lc = (y + win / 2.0) / g.uy;
        const double f = kZoneVmax * (kZoneY1 - lc) / (kZoneY1 - kZoneY0);
        const double fp = 100 * f / lim;
        if (fp > 100.0) continue;
        pts.emplace_back(fp, std::hypot(a, b) / kZoneAmp);
    }
    std::sort(pts.begin(), pts.end());
    for (const auto& p : pts) { z.f_pct.push_back(p.first); z.gain.push_back(p.second); }
    for (size_t i = 0; i + 1 < pts.size(); ++i) {
        if (pts[i].first < 5) continue;
        if (pts[i].second >= 0.5 && pts[i + 1].second < 0.5) {
            z.v50 = pts[i].first + (pts[i].second - 0.5) / (pts[i].second - pts[i + 1].second) * (pts[i + 1].first - pts[i].first);
            break;
        }
    }
    return z;
}

void chart_rows(Ctx& c) {
    const AnalyzeSpec& sp = c.spec;
    const Thresholds& th = sp.th;
    Report& rep = c.rep;
    const Geo& g = c.g;
    const Plane& f0 = c.out[0].y;
    const Plane& s0 = c.src[0].y;
    const bool down2 = c.conv == "2160p to 1080p" || c.conv == "2160p to 1080i";
    const bool up = c.conv == "1080p to 2160p";

    // ---- gratings ----------------------------------------------------------------------------------------------
    const double fh = layout::kGratStep * 0.5 * sp.chart.w / sp.out_w;       // cycles per output pixel, band 1
    const double fv = layout::kGratStep * 0.5 * sp.chart.h / sp.out_h;
    const GratResult gr = gratings(f0, g, fh, fv, layout::kGratBands, up);
    std::vector<double> F;                                                    // band frequency, % of output limit
    for (int k = 0; k < layout::kGratBands; ++k) F.push_back(100 * 2 * fh * (k + 1));

    {   // G7: the numbers (and the prototype field)
        Row& r = *rep.find("G7");
        r.arr("h", gr.h).arr("v", gr.v).arr("freq_pct_of_output_limit", F);
        r.rule = "reported; judged by G2-G6, G8";
        r.result = (all_finite(gr.h) && all_finite(gr.v)) ? Result::Info : Result::Fail;
    }
    {   // G9: peak-to-peak
        Row& r = *rep.find("G9");
        r.arr("h_pp", gr.h_pp).arr("v_pp", gr.v_pp);
        r.rule = "reported only (G2-G8 use the least-squares values)";
        r.result = Result::Info;
    }
    {   // R1
        Row& r = *rep.find("R1");
        std::vector<double> nf, nh, nv;
        for (int k = 0; k < layout::kGratBands; ++k)
            if (F[k] >= 75 && F[k] <= 110) { nf.push_back(F[k]); nh.push_back(gr.h[k]); nv.push_back(gr.v[k]); }
        r.arr("freq_pct", nf).arr("h", nh).arr("v", nv);
        r.rule = "describes the input; judged by G2 and G8";
        r.result = Result::Info;
    }
    {   // R3 passband
        Row& r = *rep.find("R3");
        double lo = 1e300, hi = -1e300;
        for (int k = 0; k < layout::kGratBands; ++k) {
            if (F[k] >= 50) continue;
            lo = std::min({lo, gr.h[k], gr.v[k]});
            hi = std::max({hi, gr.h[k], gr.v[k]});
        }
        r.num("min", lo).num("max", hi);
        r.rule = "bands below 0.5x the output limit within " + fmt(th.passband_lo, 0) + "-" + fmt(th.passband_hi, 0) + " %";
        if (c.inter) {   // the field filter may legitimately roll off vertically below 0.5: judge H only
            lo = 1e300; hi = -1e300;
            for (int k = 0; k < layout::kGratBands; ++k) if (F[k] < 50) { lo = std::min(lo, gr.h[k]); hi = std::max(hi, gr.h[k]); }
            r.num("h_min", lo).num("h_max", hi);
            r.rule += " (interlaced: horizontal only, vertical is judged by G4-G6)";
        }
        r.result = pf(lo >= th.passband_lo && hi <= th.passband_hi);
    }
    // G2
    auto alias_check = [&](const std::vector<double>& v, double& worst) {
        worst = 0;
        bool any = false;
        for (int k = 0; k < layout::kGratBands; ++k) if (F[k] >= th.alias_from) { worst = std::max(worst, v[k]); any = true; }
        return any;
    };
    {
        Row& r = *rep.find("G2");
        r.rule = "bands at >= " + fmt(th.alias_from, 0) + " % of the output limit <= " + fmt(th.alias_max, 1) + " %; passband as R3";
        const bool other_down = c.conv.rfind("other", 0) == 0 && !c.inter && sp.out_w < sp.chart.w && sp.out_h < sp.chart.h;
        if (c.conv == "2160p to 1080p" || other_down) {
            double wh, wv;
            alias_check(gr.h, wh); alias_check(gr.v, wv);
            r.num("alias_h", wh).num("alias_v", wv);
            r.result = pf(wh <= th.alias_max && wv <= th.alias_max && rep.find("R3")->result == Result::Pass);
            if (other_down) r.note = "other progressive downscale: judged by the 2160p to 1080p rule";
        } else r.note = "applies to 2160p to 1080p and other progressive downscales";
    }
    {   // G3 upscaling
        Row& r = *rep.find("G3");
        r.rule = "every band >= " + fmt(th.up_min, 0) + " %, every image <= " + fmt(th.up_image_max, 1) + " %";
        if (up) {
            const double mn = std::min(vmin(gr.h), vmin(gr.v));
            const double im = std::max(vmax(gr.h_img), vmax(gr.v_img));
            r.num("min_band", mn).num("max_image", im).arr("h_image", gr.h_img).arr("v_image", gr.v_img);
            r.result = pf(mn >= th.up_min && im <= th.up_image_max);
        } else r.note = "applies to 1080p to 2160p";
    }
    // 50 % points
    const double h50 = x50(gr.h, F), v50 = x50(gr.v, F);
    const ZoneV zv = c.inter ? zone_still_v(c) : ZoneV();
    {   // G4 Kell
        Row& r = *rep.find("G4");
        r.rule = "V / H 50 % point ratio within " + fmt(th.kell_lo, 2) + "-" + fmt(th.kell_hi, 2);
        if (c.inter) {
            // H never falling to 50 %: the output limit (100 %). V beyond the top grating: the zone plate's still end
            const double hb = std::isfinite(h50) ? h50 : 100.0;
            const double vb = std::isfinite(v50) ? v50 : (std::isfinite(zv.v50) ? zv.v50 : 100.0);
            const double k = vb / hb;
            const double kr = std::nearbyint(k * 1000.0) / 1000.0;   // judged at 3 decimals: no flips on float noise
            r.num("h50_pct", h50).num("v50_pct", v50).num("v50_zone_pct", zv.v50).num("ratio", k);
            r.set("v50_from", Value::str(std::isfinite(v50) ? "gratings" : (std::isfinite(zv.v50) ? "zone plate" : "none")));
            std::string n;
            if (!std::isfinite(h50)) n = "horizontal stays above 50 % in every band: the output limit (100 %) is used";
            if (!std::isfinite(v50)) {
                n += std::string(n.empty() ? "" : "; ");
                n += std::isfinite(zv.v50)
                    ? "vertical stays above 50 % up to the top grating: the 50 % point is taken from the zone plate's still end"
                    : "vertical stays above 50 % up to the line limit (no vertical filtering): 100 % is used";
            }
            r.note = n;
            r.result = pf(kr >= th.kell_lo && kr <= th.kell_hi);
        } else r.note = "applies to interlaced output";
    }
    {   // G5
        Row& r = *rep.find("G5");
        r.rule = "H passes the G2 alias rule; V 50 % point at most " + fmt(th.kell_hi, 2) + " x the H 50 % point (the G4 upper Kell limit)";
        if (c.conv == "2160p to 1080i") {
            double wh;
            alias_check(gr.h, wh);
            r.num("alias_h", wh).num("h50_pct", h50).num("v50_pct", v50);
            const double hb = std::isfinite(h50) ? h50 : 100.0;
            const double vb = std::isfinite(v50) ? v50 : (std::isfinite(zv.v50) ? zv.v50 : 100.0);
            r.num("v50_zone_pct", zv.v50).num("ratio", vb / hb);
            if (!std::isfinite(v50)) r.note = std::isfinite(zv.v50) ? "V 50 % point from the zone plate's still end (above the top grating)"
                                                                    : "vertical stays above 50 % up to the line limit (no vertical filtering)";
            r.result = pf(wh <= th.alias_max && std::nearbyint(vb / hb * 1000.0) / 1000.0 <= th.kell_hi);   // as G4: 3 decimals
        } else r.note = "applies to 2160p to 1080i";
    }
    {   // G6
        Row& r = *rep.find("G6");
        r.rule = "H >= " + fmt(th.h_min, 0) + " % in every band; first Table-1 V grating below 90 % is number " +
                 std::to_string(th.vroll_lo) + "-" + std::to_string(th.vroll_hi);
        if (c.conv == "1080p to 1080i") {
            const double hmin = vmin(gr.h);
            int first = 0;      // grating number 1..6 of Table 1 (bands 2, 4, ... 12)
            for (int t = 1; t <= 6; ++t) if (gr.v[2 * t - 1] < 90) { first = t; break; }
            double first_any = kNaN;
            for (int k = 0; k < layout::kGratBands; ++k) if (gr.v[k] < 90) { first_any = F[k]; break; }
            r.num("h_min", hmin).num("first_table1_grating_below_90", first).num("first_band_below_90_pct", first_any)
             .num("v50_pct", v50);
            r.result = pf(hmin >= th.h_min && first >= th.vroll_lo && first <= th.vroll_hi);
        } else r.note = "applies to 1080p to 1080i";
    }
    {   // G8
        Row& r = *rep.find("G8");
        if (c.inter) {
            int kb = 0;
            for (int k = 1; k < layout::kGratBands; ++k) if (std::fabs(F[k] - 80.8) < std::fabs(F[kb] - 80.8)) kb = k;
            r.num("band_pct", F[kb]).num("v", gr.v[kb]);
            r.rule = "interlaced: V response at the 80.8 % band <= " + fmt(th.twitter_max, 0) + " %";
            r.result = pf(gr.v[kb] <= th.twitter_max);
        } else if (down2) {
            double wh = 0, wv = 0;
            for (int k = 0; k < layout::kGratBands; ++k) if (F[k] > 100) { wh = std::max(wh, gr.h[k]); wv = std::max(wv, gr.v[k]); }
            r.num("max_above_limit_h", wh).num("max_above_limit_v", wv);
            r.rule = "progressive: as G2";
            r.result = rep.find("G2")->result;
        } else r.note = "applies to interlacing and to scaling from 2160p";
    }
    {   // G1 (chart self-check): band frequencies of the source
        Row& r = *rep.find("G1");
        const double k = sp.chart.w / 1920.0;
        std::vector<double> mh, mv;
        double worst = 0;
        for (int b = 0; b < layout::kGratBands; ++b) {
            const double fexp = (b + 1) * layout::kGratStep * 0.5;
            const int y0 = static_cast<int>(std::ceil((layout::kGratY0 + layout::kGratBandH * b) * k));
            const int y1 = static_cast<int>(std::ceil((layout::kGratY0 + layout::kGratBandH * (b + 1)) * k));
            const int yc = (y0 + y1) / 2;
            const std::vector<double> hs = row_vec(s0, yc, static_cast<int>(std::ceil(layout::kGratHX0 * k)), static_cast<int>(std::ceil(layout::kGratHX1 * k)));
            const std::vector<double> vs = col_vec(s0, static_cast<int>(std::lround((layout::kGratVX0 + 75) * k)), y0, y1);
            const double a = 200 * est_freq(hs, fexp - 0.01, fexp + 0.01), bv = 200 * est_freq(vs, fexp - 0.01, fexp + 0.01);
            mh.push_back(a); mv.push_back(bv);
            worst = std::max({worst, std::fabs(a - 200 * fexp), std::fabs(bv - 200 * fexp)});
        }
        r.arr("h_pct_of_source_limit", mh).arr("v_pct_of_source_limit", mv).num("max_error_pct", worst);
        r.rule = "every band within 0.05 % of k x 6.73 % of the source limit (bands 2, 4 ... 12 = Table 1)";
        r.result = pf(worst <= 0.05);
    }
    {   // U2: format of the chart, no 8-bit steps (sine-fit residual of the source gratings)
        Row& r = *rep.find("U2");
        const double k = sp.chart.w / 1920.0;
        double worst = 0;
        for (int b = 0; b < layout::kGratBands; ++b) {
            const double fexp = (b + 1) * layout::kGratStep * 0.5;
            const int y0 = static_cast<int>(std::ceil((layout::kGratY0 + layout::kGratBandH * b) * k));
            const int y1 = static_cast<int>(std::ceil((layout::kGratY0 + layout::kGratBandH * (b + 1)) * k));
            double res;
            sine_amp(row_vec(s0, (y0 + y1) / 2, static_cast<int>(std::ceil(layout::kGratHX0 * k)), static_cast<int>(std::ceil(layout::kGratHX1 * k))), fexp, &res);
            worst = std::max(worst, res);
        }
        r.set("source", Value::str(sp.source_desc)).num("bits", sp.source_bits).num("grating_fit_residual_rms", worst);
        r.rule = "10 bits or more and grating fit residual <= 0.5 code rms (8-bit content gives about 1.2)";
        r.result = pf((sp.source_bits == 0 || sp.source_bits >= 10) && worst <= 0.5);
    }

    // ---- crosses -----------------------------------------------------------------------------------------------
    std::array<double, 3> bV, bH, wV, wH;
    const CrossProfiles cb = cross_profiles(f0, g, 225, 225, 0, true), cw = cross_profiles(f0, g, 525, 225, 0, true);
    cross_ring(cb, g, bV, bH);
    cross_ring(cw, g, wV, wH);
    auto v3 = [](const std::array<double, 3>& a) { return std::vector<double>(a.begin(), a.end()); };
    {
        Row& r = *rep.find("C2");
        r.arr("black_V", v3(bV)).arr("black_H", v3(bH)).arr("white_V", v3(wV)).arr("white_H", v3(wH));
        r.rule = "before / after / inside each <= " + fmt(th.ring_max, 1) + " % of the step";
        double mx = 0;
        for (const auto* a : {&bV, &bH, &wV, &wH}) for (double x : *a) mx = std::max(mx, x);
        r.num("max", mx);
        r.result = pf(mx <= th.ring_max);
    }
    {
        Row& r = *rep.find("C3");
        std::vector<double> d;
        for (int i = 0; i < 3; ++i) d.push_back(bV[i] - bH[i]);
        for (int i = 0; i < 3; ++i) d.push_back(wV[i] - wH[i]);
        r.arr("black_V_minus_H", slice(d, 0, 3)).arr("white_V_minus_H", slice(d, 3, 6));
        r.rule = "reported; each value judged by C2";
        r.result = rep.find("C2")->result == Result::Fail ? Result::Fail : Result::Pass;
    }
    {
        Row& r = *rep.find("C4");
        double ov = 0, rg = 0, ln = 0;
        auto add = [&](const char* name, const std::vector<double>& p, double grey, double bar) {
            const std::array<double, 3> h = halo_split(p, grey, bar);
            r.arr(name, v3(h));
            ov = std::max(ov, h[0]); rg = std::max(rg, h[1]); ln = std::max(ln, h[2]);
        };
        add("black_V", cb.pv, cb.grey, cb.bar); add("black_H", cb.ph, cb.grey, cb.bar);
        add("white_V", cw.pv, cw.grey, cw.bar); add("white_H", cw.ph, cw.grey, cw.bar);
        r.num("overshoot_max", ov).num("ringing_max", rg).num("length_max_px", ln);
        r.rule = "overshoot and ringing <= " + fmt(th.ring_max, 1) + " %, ring length <= " + fmt(th.ring_len_max, 1) + " output pixels";
        r.result = pf(std::isfinite(ov) && ov <= th.ring_max && rg <= th.ring_max && ln <= th.ring_len_max);
        r.note = "pixel values at one edge position; another position can overshoot more, see C8 and the edges chart";
    }
    {   // C8: C4 on the reconstructed signal
        Row& r = *rep.find("C8");
        double ov = 0, rg = 0, ln = 0;
        bool ok = true;
        auto add = [&](const char* name, const std::vector<double>& p, double grey, double bar, bool fields) {
            const std::array<double, 3> h = halo_recon(p, grey, bar, fields);
            r.arr(name, v3(h));
            ok = ok && std::isfinite(h[0]) && std::isfinite(h[1]) && std::isfinite(h[2]);
            ov = std::max(ov, h[0]); rg = std::max(rg, h[1]); ln = std::max(ln, h[2]);
        };
        add("black_V", cb.pv, cb.grey, cb.bar, c.inter); add("black_H", cb.ph, cb.grey, cb.bar, false);
        add("white_V", cw.pv, cw.grey, cw.bar, c.inter); add("white_H", cw.ph, cw.grey, cw.bar, false);
        r.num("overshoot_max", ov).num("ringing_max", rg).num("length_max_px", ln);
        r.rule = "reported: C4 after an ideal (sinc) reconstruction, 16 points per pixel; interlaced V per field, length in field lines";
        r.result = ok ? Result::Info : Result::Fail;
    }
    // thin double-line crosses
    std::map<std::string, std::array<double, 2>> thin;
    {
        Row& r = *rep.find("C5");
        bool ok = true;
        struct T { const char* name; int cx, cy; bool inner_hi; };
        for (const T& t : {T{"white in black", 225, 525, true}, T{"black in white", 525, 525, false}}) {
            const int hv = static_cast<int>(std::lround(12 * g.uy)), hh = static_cast<int>(std::lround(12 * g.ux));
            const std::vector<double> pv = med_rows(f0, g.Y(t.cy) - hv, g.Y(t.cy) + hv + 1, g.X(t.cx - 70), g.X(t.cx - 40));
            const std::vector<double> ph = med_cols(f0, g.Y(t.cy - 70), g.Y(t.cy - 40), g.X(t.cx) - hh, g.X(t.cx) + hh + 1);
            auto val = [&](const std::vector<double>& p, double u) {
                const std::vector<double> s = slice(p, static_cast<int>(std::lround(6 * u)), static_cast<int>(std::lround(19 * u)));
                return t.inner_hi ? (vmax(s) - 64) / 876 : (940 - vmin(s)) / 876;
            };
            const double V = 100 * val(pv, g.uy), H = 100 * val(ph, g.ux);
            thin[t.name] = {V, H};
            r.arr(t.inner_hi ? "white_in_black" : "black_in_white", {V, H});
            ok = ok && V >= th.thin_lo && V <= th.thin_hi && H >= th.thin_lo && H <= th.thin_hi;
        }
        r.rule = "inner line contrast (V, H) within " + fmt(th.thin_lo, 0) + "-" + fmt(th.thin_hi, 0) + " % of the source contrast";
        r.result = pf(ok);
    }
    {
        Row& r = *rep.find("C6");
        double mx = 0;
        struct T { const char* name; int cx; double bar; };
        for (const T& t : {T{"black_white", 225, kBlack}, T{"white_black", 525, kWhite}}) {
            const CrossProfiles cp = cross_profiles(f0, g, t.cx, 525, t.bar, false);
            std::array<double, 3> V, H;
            cross_ring(cp, g, V, H);
            r.arr(std::string(t.name) + "_V", {V[0], V[1]}).arr(std::string(t.name) + "_H", {H[0], H[1]});
            mx = std::max({mx, V[0], V[1], H[0], H[1]});
        }
        r.num("max", mx);
        r.rule = "grey-side ringing before / after <= " + fmt(th.ring_max, 1) + " %";
        r.result = pf(mx <= th.ring_max);
    }
    {   // C7 interlaced line flicker
        Row& r = *rep.find("C7");
        r.rule = "largest field 0 / field 1 difference at the horizontal arm edges <= " + fmt(th.flicker_max, 0) + " % of the step";
        if (c.inter) {
            double mx = 0;
            for (const auto& im : c.out) {
                for (const CrossProfiles* cp : {&cb, &cw}) {
                    const int cx = cp == &cb ? 225 : 525;
                    const double step = std::fabs(cp->bar - cp->grey);
                    int y0 = g.Y(225 - 20); y0 -= y0 & 1;
                    const int y1 = g.Y(225 + 20);
                    for (int x = g.X(cx - 100); x < g.X(cx - 50); ++x) {
                        std::vector<double> a, b;
                        for (int y = y0; y < y1; y += 2) { a.push_back(im.y.at(x, y)); b.push_back(im.y.at(x, y + 1)); }
                        // field 1 interpolated to field 0's lines (np.interp clamps at the ends)
                        for (size_t i = 2; i + 2 < a.size(); ++i) {
                            const double pos = 2.0 * i;            // field 0 line i at frame row 2i, field 1 line j at 2j+1
                            const double jj = (pos - 1) / 2.0;
                            const size_t j0 = static_cast<size_t>(std::floor(jj));
                            const double fr = jj - j0;
                            const double bi = b[j0] * (1 - fr) + b[std::min(j0 + 1, b.size() - 1)] * fr;
                            mx = std::max(mx, 100 * std::fabs(a[i] - bi) / step);
                        }
                    }
                }
            }
            r.num("max", mx);
            r.result = pf(mx <= th.flicker_max);
        } else r.note = "applies to interlaced output";
    }
    {   // C1 (chart self-check): exact levels and single-sample steps
        Row& r = *rep.find("C1");
        const double k = sp.chart.w / 1920.0;
        const double tol = sp.source_bits ? std::ldexp(0.5, 10 - sp.source_bits) + 1e-9 : 1e-9;
        int odd = 0;
        double bl = kNaN, wh = kNaN, gy = kNaN;
        for (int i = 0; i < 2; ++i) {
            const int cx = i ? 525 : 225;
            const std::vector<double> p = col_vec(s0, static_cast<int>(std::lround((cx - 75) * k)), static_cast<int>(std::lround(185 * k)), static_cast<int>(std::lround(265 * k)));
            const double lev = i ? kWhite : kBlack;
            for (double v : p) if (std::fabs(v - kGrey) > tol && std::fabs(v - lev) > tol) ++odd;
            const double mid = p[p.size() / 2];
            (i ? wh : bl) = mid;
            gy = p.front();
        }
        r.num("black", bl).num("white", wh).num("grey", gy).num("intermediate_samples", odd);
        r.rule = "grey 512, black 64, white 940 exactly; no intermediate sample at the steps";
        r.result = pf(odd == 0 && std::fabs(bl - kBlack) <= tol && std::fabs(wh - kWhite) <= tol && std::fabs(gy - kGrey) <= tol);
    }
    {   // U5 (chart self-check): flat areas and edges of the static elements hold only designed values
        Row& r = *rep.find("U5");
        const double k = sp.chart.w / 1920.0;
        const double tol = sp.source_bits ? std::ldexp(0.5, 10 - sp.source_bits) + 1e-9 : 1e-9;
        std::vector<double> allowed = {kGrey, kBlack, kWhite};
        std::vector<double> allowed_c = {512.0};
        for (const auto& q : square_defs()) {
            auto add = [&](const std::array<double, 3>& rgb) {
                const auto v = ycc_of(rgb);
                allowed.push_back(v[0]); allowed_c.push_back(v[1]); allowed_c.push_back(v[2]);
            };
            add(q.big);
            for (const auto& s : q.sm) add(s);
        }
        auto ok_val = [&](double v, const std::vector<double>& set) {
            for (double a : set) if (std::fabs(v - a) <= tol) return true;
            return false;
        };
        long bad = 0, n = 0;
        const int xg = static_cast<int>(std::floor(1290 * k)), yz = static_cast<int>(std::floor(690 * k));
        for (int y = 0; y < s0.h; ++y)
            for (int x = 0; x < s0.w; ++x) {
                if (x >= xg) continue;                         // gratings
                if (y >= yz) continue;                         // VT plate and below
                ++n;
                if (!ok_val(s0.at(x, y), allowed)) ++bad;
            }
        const Image& si = c.src[0];
        long badc = 0;
        if (si.has_chroma()) {
            for (const Plane* p : {&si.cb, &si.cr})
                for (int y = 0; y < p->h; ++y)
                    for (int x = 0; x < p->w; ++x)
                        if (!ok_val(p->at(x, y), allowed_c)) ++badc;
        }
        r.num("luma_samples_checked", static_cast<double>(n)).num("luma_other_values", static_cast<double>(bad))
         .num("chroma_other_values", static_cast<double>(badc));
        r.rule = "every sample of the crosses / squares area and every chroma sample is one of the designed levels";
        r.result = pf(bad == 0 && badc == 0);
    }
    {   // K1 (chart self-check)
        Row& r = *rep.find("K1");
        const double k = sp.chart.w / 1920.0;
        const double tol = sp.source_bits ? std::ldexp(0.5, 10 - sp.source_bits) + 1e-9 : 1e-9;
        Plane scb, scr;
        chroma444(c.src[0], scb, scr);
        double worst = 0;
        for (const auto& q : square_defs()) {
            auto chk = [&](int x0, int y0, int size, const std::array<double, 3>& rgb) {
                const auto e = ycc_of(rgb);
                const int x = static_cast<int>(std::lround((x0 + size / 2.0) * k)), y = static_cast<int>(std::lround((y0 + size / 2.0) * k));
                worst = std::max({worst, std::fabs(s0.at(x, y) - e[0]), std::fabs(scb.at(x, y) - e[1]), std::fabs(scr.at(x, y) - e[2])});
            };
            chk(q.bx + 115, q.by + 115, 20, q.big);
            for (int i = 0; i < 4; ++i) chk(q.bx + 50 + 100 * (i % 2), q.by + 50 + 100 * (i / 2), 50, q.sm[i]);
        }
        r.num("max_error_codes", worst);
        r.rule = "Y, Cb, Cr of every square = BT.709 of its R'G'B' (unrounded; integer source: within half a step)";
        r.result = pf(worst <= tol);
    }

    // ---- chroma ------------------------------------------------------------------------------------------------
    Plane ocb, ocr;
    chroma444(c.out[0], ocb, ocr);
    const ChromaResult chp = chroma_proto(f0, ocr, g);
    // measured flat colours (Y, Cb, Cr) of the output: square centres and the background, so that K2 / K3 judge
    // timing and ringing only (colour accuracy is U3 / U6)
    auto flat = [&](double lx, double ly) {
        auto m = [&](const Plane& p) {
            return median(block(p, g.Y(ly) - g.sy(5), g.Y(ly) + g.sy(5), g.X(lx) - g.sx(5), g.X(lx) + g.sx(5)));
        };
        return std::array<double, 3>{m(f0), m(ocb), m(ocr)};
    };
    const std::array<double, 3> grey_m = flat(50, 50);
    auto big_m = [&](const SquareDef& q) { return flat(q.bx + 125, q.by + 125); };
    auto small_m = [&](const SquareDef& q, int i) { return flat(q.bx + 75 + 100 * (i % 2), q.by + 75 + 100 * (i / 2)); };
    {
        Row& r = *rep.find("K2");
        // what the conversion adds: the source's own offsets (subsampled chart chroma reconstructs half a chroma step
        // early) and mismatch are subtracted
        // chroma sample step in chart units: the coarser of source and output chroma
        const Image& oi = c.out[0];
        const Image& si = c.src[0];
        const double ox = oi.has_chroma() ? (1 << oi.ss.sx) : 1, oy = oi.has_chroma() ? (1 << oi.ss.sy) : 1;
        const double sx = si.has_chroma() ? (1 << si.ss.sx) : 1, sy = si.has_chroma() ? (1 << si.ss.sy) : 1;
        const double ux = std::max(ox * 1920.0 / sp.out_w, sx * 1920.0 / sp.chart.w);
        const double uy = std::max(oy * 1080.0 / sp.out_h, sy * 1080.0 / sp.chart.h);
        const K2Measure mo = k2_measure(oi, g, ux * sp.out_w / 1920.0, uy * sp.out_h / 1080.0);
        const Geo gs{sp.chart.w / 1920.0, sp.chart.h / 1080.0};
        const K2Measure ms = k2_measure(si, gs, ux * sp.chart.w / 1920.0, uy * sp.chart.h / 1080.0);
        const double dx = mo.dx - ms.dx * sp.out_w / sp.chart.w, dy = mo.dy - ms.dy * sp.out_h / sp.chart.h;
        const double wp = mo.white - ms.white, bp = mo.black - ms.black;
        r.num("dx", dx).num("dy", dy).num("white_pixels_pct", wp).num("black_pixels_pct", bp)
         .num("output_dx", mo.dx).num("output_dy", mo.dy).num("source_dx", ms.dx).num("source_dy", ms.dy)
         .num("output_white_pct", mo.white).num("output_black_pct", mo.black)
         .num("source_white_pct", ms.white).num("source_black_pct", ms.black)
         .arr("compared_bandwidth_px", std::vector<double>{ux * sp.out_w / 1920.0, uy * sp.out_h / 1080.0});
        r.rule = "chroma timing vs luma, minus the source's own: |dx|, |dy| <= " + fmt(th.chroma_offset_max, 2) +
                 " output pixel; luma error vs luma predicted from chroma (chroma aligned by dx / dy), minus the source's: <= " +
                 fmt(th.chroma_mismatch_max, 1) + " % of black..white";
        r.result = pf(std::fabs(dx) <= th.chroma_offset_max && std::fabs(dy) <= th.chroma_offset_max &&
                      wp <= th.chroma_mismatch_max && bp <= th.chroma_mismatch_max);
    }
    {
        Row& r = *rep.find("K3");
        r.num("ring_red_cr", chp.ring);
        // every big square edge on grey and every small square edge, Cb and Cr
        double worst = 0;
        const int ext = static_cast<int>(std::lround(12 * g.ux)), exty = static_cast<int>(std::lround(12 * g.uy));
        auto edge = [&](const Plane& p, bool vertical_edge, int pos, int a0, int a1, double l1, double l2) {
            const double step = std::fabs(l1 - l2);
            if (step < 30) return;
            std::vector<double> prof;
            if (vertical_edge) prof = med_cols(p, a0, a1, pos - ext, pos + ext);
            else prof = med_rows(p, pos - exty, pos + exty, a0, a1);
            const double hi = std::max(l1, l2), lo = std::min(l1, l2);
            const double o = std::max({vmax(prof) - hi, lo - vmin(prof), 0.0});
            worst = std::max(worst, 100 * o / step);
        };
        for (const auto& q : square_defs()) {
            const auto big = big_m(q);
            const int X0 = g.X(q.bx), X1 = g.X(q.bx + 250), Y0 = g.Y(q.by), Y1 = g.Y(q.by + 250);
            const int a0 = g.Y(q.by + 110), a1 = g.Y(q.by + 140), b0 = g.X(q.bx + 110), b1 = g.X(q.bx + 140);
            for (int ch = 1; ch <= 2; ++ch) {
                const Plane& p = ch == 1 ? ocb : ocr;
                edge(p, true, X0, a0, a1, grey_m[ch], big[ch]); edge(p, true, X1, a0, a1, big[ch], grey_m[ch]);
                edge(p, false, Y0, b0, b1, grey_m[ch], big[ch]); edge(p, false, Y1, b0, b1, big[ch], grey_m[ch]);
                for (int i = 0; i < 4; ++i) {
                    const auto sm = small_m(q, i);
                    const int x0 = q.bx + 50 + 100 * (i % 2), y0 = q.by + 50 + 100 * (i / 2);
                    const int s0x = g.X(x0), s1x = g.X(x0 + 50), s0y = g.Y(y0), s1y = g.Y(y0 + 50);
                    const int ma0 = g.Y(y0 + 15), ma1 = g.Y(y0 + 35), mb0 = g.X(x0 + 15), mb1 = g.X(x0 + 35);
                    edge(p, true, s0x, ma0, ma1, big[ch], sm[ch]); edge(p, true, s1x, ma0, ma1, sm[ch], big[ch]);
                    edge(p, false, s0y, mb0, mb1, big[ch], sm[ch]); edge(p, false, s1y, mb0, mb1, sm[ch], big[ch]);
                }
            }
        }
        r.num("max_all_edges", worst);
        r.rule = "chroma overshoot <= " + fmt(th.chroma_ring_max, 0) + " % of the chroma step (red square profiles and every square edge)";
        r.result = pf(chp.ring <= th.chroma_ring_max && worst <= th.chroma_ring_max);
    }
    {   // U3 levels and U6 colours
        Row& r3 = *rep.find("U3");
        Row& r6 = *rep.find("U6");
        double worst = 0, worst_rgb = 0;
        auto patch = [&](const Plane& p, int lx, int ly, int half) {
            return median(block(p, g.Y(ly) - g.sy(half), g.Y(ly) + g.sy(half), g.X(lx) - g.sx(half), g.X(lx) + g.sx(half)));
        };
        const double bg[3] = {patch(f0, 50, 50, 20), patch(ocb, 50, 50, 20), patch(ocr, 50, 50, 20)};
        r3.arr("background", {bg[0], bg[1], bg[2]});
        worst = std::max({std::fabs(bg[0] - 512), std::fabs(bg[1] - 512), std::fabs(bg[2] - 512)});
        std::vector<double> sq;
        for (const auto& q : square_defs()) {
            const auto e = ycc_of(q.big);
            const double m[3] = {patch(f0, q.bx + 125, q.by + 125, 5), patch(ocb, q.bx + 125, q.by + 125, 5), patch(ocr, q.bx + 125, q.by + 125, 5)};
            for (int i = 0; i < 3; ++i) { sq.push_back(m[i]); worst = std::max(worst, std::fabs(m[i] - e[i])); }
            const auto rgb = rgb_of(m[0], m[1], m[2]);
            for (int i = 0; i < 3; ++i) worst_rgb = std::max(worst_rgb, 100 * std::fabs(rgb[i] - q.big[i]));
        }
        const double blk = median(block(f0, g.Y(223), g.Y(228), g.X(120), g.X(180)));
        const double wht = median(block(f0, g.Y(223), g.Y(228), g.X(420), g.X(480)));
        r3.arr("big_squares_ycbcr", sq).num("black_bar", blk).num("white_bar", wht).num("max_error_codes", worst);
        r3.rule = "background and big-square centres within " + fmt(th.level_tol, 1) + " code of the chart (bars reported only)";
        r3.result = pf(worst <= th.level_tol);
        r6.num("max_rgb_error_pct", worst_rgb);
        r6.rule = "big squares back to R'G'B' (BT.709) within " + fmt(th.colour_tol, 1) + " %";
        r6.result = pf(worst_rgb <= th.colour_tol);
    }

    // ---- VT zone plate ------------------------------------------------------------------------------------------
    std::vector<const Plane*> fr_all, fr_even, fr_odd;
    for (size_t i = 0; i < c.out.size(); ++i) {
        fr_all.push_back(&c.out[i].y);
        (i % 2 ? fr_odd : fr_even).push_back(&c.out[i].y);
    }
    Mat env;
    if (c.inter) {
        const Mat e0 = envelope(fr_all, 0, g), e1 = envelope(fr_all, 1, g);
        env = e0;
        for (size_t r = 0; r < env.size(); ++r) for (int i = 0; i < 8; ++i) env[r][i] = (e0[r][i] + e1[r][i]) / 2;
    } else {
        const Mat e0 = envelope(fr_even, 0, g), e1 = envelope(fr_odd.empty() ? fr_even : fr_odd, 1, g);
        env = e0;
        for (size_t r = 0; r < env.size(); ++r) for (int i = 0; i < 8; ++i) env[r][i] = (e0[r][i] + e1[r][i]) / 2;
    }
    std::vector<double> vf, ref;
    zone_ref(s0, sp.out_h, static_cast<int>(env.size()), vf, ref);
    // onset: interlaced output on the field envelope (what one field carries); progressive on whole frames
    const Mat env_on = c.inter ? env : envelope_frames(fr_all, g, env.size());
    const ZoneResult z = zone_measure(env, env_on, ref, vf);
    {
        Row& r = *rep.find("Z2");
        r.arr("v", z.v).arr("fast", z.fast);
        r.rule = "reported; judged with Z3";
        r.result = Result::Info;
    }
    {
        Row& r = *rep.find("Z3");
        const double dv = z.onset.front() - z.onset.back();
        r.arr("v", z.v).arr("still", z.still).arr("fast", z.fast).num("spread", z.spread).arr("onset_v", z.onset).num("onset_left_minus_right", dv);
        r.num("temporal_expected", sp.temporal ? 1 : 0);
        r.rule = sp.temporal ? "temporal filtering expected: onset left - right > " + fmt(th.vt_dv_max, 3)
                             : "no temporal filtering expected: |onset left - right| <= " + fmt(th.vt_dv_max, 3) + " cycles per frame line";
        r.result = sp.temporal ? pf(dv > th.vt_dv_max) : pf(std::fabs(dv) <= th.vt_dv_max);
    }
    {
        Row& r = *rep.find("Z5");
        std::vector<double> gains;
        for (const auto& row : z.gain) for (double x : row) gains.push_back(x);
        r.arr("v_per_row", z.vf).arr("gain_rows_x8", gains).num("columns", 8);
        r.rule = "reported (rows top to bottom, 8 columns left to right)";
        r.result = Result::Info;
    }
    {   // Z1 (chart self-check): V at the top, T at the right edge
        Row& r = *rep.find("Z1");
        std::vector<double> lys;
        for (double ly = 760; ly <= 940; ly += 20) lys.push_back(ly);   // 0.4 ... 0.1 cycles per line
        const std::vector<double> fv_loc = vt_local_freqs(s0, lys, 300);
        const double vtop = line_at(lys, fv_loc, layout::kZoneY0);
        // temporal frequency per column from the source frames (rows near the bottom), then the line to the right edge
        const double k = sp.chart.w / 1920.0;
        std::vector<double> xs, ts;
        if (c.src.size() >= 6) {
            for (double lx = 200; lx <= 900; lx += 100) {
                const int x = static_cast<int>(std::lround(lx * k)), y = static_cast<int>(std::lround(980 * k));
                std::vector<double> sig;
                for (const Image& im : c.src) sig.push_back(im.y.at(x, y));
                const double expect = layout::kZoneTmax * ((x + 0.5) / k - layout::kZoneX0) / (layout::kZoneX1 - layout::kZoneX0) / 50.0;
                xs.push_back((x + 0.5) / k);
                ts.push_back(50.0 * est_freq(sig, std::max(0.001, expect - 0.05), std::min(0.499, expect + 0.05)));
            }
        }
        const double tright = ts.empty() ? kNaN : line_at(xs, ts, layout::kZoneX1);
        r.num("v_top", vtop).num("t_right_hz", tright);
        r.rule = "V at the top 0.5 +- 0.005 cycles per 1080 line; T at the right edge 25 +- 0.2 Hz (50 frames/s)";
        r.result = pf(std::fabs(vtop - 0.5) <= 0.005 && std::fabs(tright - 25) <= 0.2);
    }
    {   // Z4 (chart self-check): same V frequencies as a 1080p chart
        Row& r = *rep.find("Z4");
        ChartSpec hs = sp.chart;
        hs.mode = ChartMode::Chart; hs.w = 1920; hs.h = 1080;
        Image hd;
        Chart(hs).render444(0, hd);
        std::vector<double> lys;
        for (double ly = 760; ly <= 940; ly += 20) lys.push_back(ly);   // 0.4 ... 0.1 cycles per line
        const std::vector<double> a = vt_local_freqs(s0, lys, 300), b = vt_local_freqs(hd.y, lys, 300);
        double worst = 0;
        for (size_t i = 0; i < a.size(); ++i) worst = std::max(worst, std::fabs(a[i] - b[i]));
        r.num("max_difference", worst);
        r.rule = "local V frequency per height equal to a 1080p chart within 0.002 cycles per HD line";
        r.result = pf(worst <= 0.002);
    }
    {   // U4: frame mapping from the slow part of the VT plate
        Row& r = *rep.find("U4");
        std::vector<double> offs;
        const int ylo = g.Y(880), yhi = g.Y(980), xlo = g.X(110), xhi = g.X(370);
        bool ok = true;
        for (size_t n = 0; n < c.out.size(); ++n) {
            const int nfields = c.inter ? 2 : 1;
            for (int fld = 0; fld < nfields; ++fld) {
                int expect = static_cast<int>(n);
                int parity = -1;
                if (c.inter) {
                    parity = fld;                                    // frame rows of this parity
                    const int first = sp.tff ? 0 : 1;
                    expect = static_cast<int>(2 * n) + (parity == first ? 0 : 1);
                }
                double best = 1e300;
                int bt = 0;
                for (int t = expect - 3; t <= expect + 3; ++t) {
                    double sse = 0;
                    for (int y = ylo; y < yhi; ++y) {
                        if (parity >= 0 && (y & 1) != parity) continue;
                        const double ly = (y + 0.5) / g.uy;
                        for (int x = xlo; x < xhi; ++x) {
                            const double d = c.out[n].y.at(x, y) - vt_plate_at((x + 0.5) / g.ux, ly, t);
                            sse += d * d;
                        }
                    }
                    if (sse < best) { best = sse; bt = t; }
                }
                offs.push_back(bt - expect);
                ok = ok && bt == expect;
            }
        }
        r.arr("frame_offsets", offs);
        r.rule = c.inter ? "each field matches source frame 2n / 2n+1" : "each frame matches source frame n";
        r.result = pf(ok);
    }

    // ---- prototype compatibility block -------------------------------------------------------------------------
    {
        JsonWriter w;
        w.begin_object();
        w.boolean("inter", c.inter);
        auto r1 = [](const std::vector<double>& v) { std::vector<double> o; for (double x : v) o.push_back(round_to(x, 1)); return o; };
        auto r2 = [](const std::vector<double>& v) { std::vector<double> o; for (double x : v) o.push_back(round_to(x, 2)); return o; };
        auto r3 = [](const std::vector<double>& v) { std::vector<double> o; for (double x : v) o.push_back(round_to(x, 3)); return o; };
        w.arr("grat_h", r1(gr.h), 1);
        w.arr("grat_v", r1(gr.v), 1);
        w.begin_object("cross");
        w.begin_object("black"); w.arr("V", r1(v3(bV)), 1); w.arr("H", r1(v3(bH)), 1); w.end_object();
        w.begin_object("white"); w.arr("V", r1(v3(wV)), 1); w.arr("H", r1(v3(wH)), 1); w.end_object();
        w.end_object();
        w.begin_object("thin");
        for (const char* nm : {"white in black", "black in white"}) {
            w.begin_object(nm);
            w.num("V", round_to(thin[nm][0], 1), 1);
            w.num("H", round_to(thin[nm][1], 1), 1);
            w.end_object();
        }
        w.end_object();
        w.begin_object("chroma");
        w.num("dx", round_to(chp.dx, 2), 2); w.num("dy", round_to(chp.dy, 2), 2); w.num("ring", round_to(chp.ring, 1), 1);
        w.end_object();
        w.begin_object("zone");
        w.arr("v", r3(z.v), 3); w.arr("still", r2(z.still), 2); w.arr("fast", r2(z.fast), 2);
        w.num("spread", round_to(z.spread, 3), 3);
        w.end_object();
        w.end_object();
        c.proto = w.text();
    }

    // rows that only point at others
    auto agg = [&](const char* id, std::initializer_list<const char*> deps, const std::string& rule) {
        Row& r = *rep.find(id);
        bool any_fail = false, any = false;
        std::string list;
        for (const char* d : deps) {
            const Row* x = rep.find(d);
            if (!x || x->result == Result::NA) continue;
            any = true;
            list += (list.empty() ? "" : ", ") + std::string(d) + " " + result_name(x->result);
            any_fail = any_fail || x->result == Result::Fail;
        }
        r.set("from", Value::str(list));
        r.rule = rule;
        r.result = !any ? Result::NA : (any_fail ? Result::Fail : Result::Pass);
    };
    agg("R4", {"C2", "C4", "K3"}, "C2, C4 and K3 pass");
    agg("R5", {"G2", "G8"}, "G2 and G8 pass");
    agg("R6", {"Z3"}, "Z3 passes");
    agg("R7", {"Z3", "C7"}, "Z3 and C7 pass");
    agg("R9", {"G2"}, "G2 passes (zone plates: M2)");
}

// ---------------------------------------------------------------------------------------------------------------
// zone / hyper mode
// ---------------------------------------------------------------------------------------------------------------

void zone_rows(Ctx& c) {
    const AnalyzeSpec& sp = c.spec;
    const Thresholds& th = sp.th;
    const int W = sp.chart.w, H = sp.chart.h, ow = sp.out_w, oh = sp.out_h;
    const bool hyper = sp.chart.mode == ChartMode::Hyper;
    const double A = layout::kZoneAmp / std::sqrt(2.0);
    // |fx|, |fy| at every output pixel centre in units of the output limit
    std::vector<unsigned char> mpass(static_cast<size_t>(ow) * oh), malias(mpass.size()), malias2(mpass.size()), mtwit(mpass.size());
    const double rx = static_cast<double>(W) / ow, ry = static_cast<double>(H) / oh;
    const double a = 0.5 / (2 * std::hypot(W / 2.0, H / 2.0)), k = 0.5 / (std::max(W, H) / 2.0);
    for (int y = 0; y < oh; ++y)
        for (int x = 0; x < ow; ++x) {
            const double xs = (x + 0.5) * rx - W / 2.0, ys = (y + 0.5) * ry - H / 2.0;
            double fx, fy;
            if (hyper) { fx = k * std::fabs(ys); fy = k * std::fabs(xs); }
            else { fx = 2 * a * std::fabs(xs); fy = 2 * a * std::fabs(ys); }
            const double ux = fx * 2 * rx, uy = fy * 2 * ry;
            const bool border = x < 8 || y < 8 || x >= ow - 8 || y >= oh - 8;
            const size_t i = static_cast<size_t>(y) * ow + x;
            if (border) continue;
            mpass[i] = ux < 0.5 && uy < 0.5;
            malias[i] = ux > 1.1 || uy > 1.1;
            malias2[i] = (ux > 1.5 && ux < 2) || (uy > 1.5 && uy < 2);
            mtwit[i] = uy > 0.55 && uy < 1.0 && ux < 0.5;
        }
    auto rms = [&](const std::vector<unsigned char>& m) {
        double tot = 0;
        bool any = false;
        for (const Image& im : c.out) {
            double s = 0;
            size_t n = 0;
            for (size_t i = 0; i < m.size(); ++i) if (m[i]) { const double d = im.y.px[i] - 502.0; s += d * d; ++n; }
            if (!n) return kNaN;
            any = true;
            tot += std::sqrt(s / n);
        }
        return any ? tot / c.out.size() / A * 100 : kNaN;
    };
    const double vp = rms(mpass), va = rms(malias), va2 = rms(malias2), vt = c.inter ? rms(mtwit) : kNaN;
    {
        Row& r = *c.rep.find("M1");
        r.num("pass", vp);
        r.rule = "rms where both axes < 0.5x the output limit within " + fmt(th.passband_lo, 0) + "-" + fmt(th.passband_hi, 0) + " % of the source";
        r.result = std::isfinite(vp) ? pf(vp >= th.passband_lo && vp <= th.passband_hi) : Result::NA;
    }
    {
        Row& r = *c.rep.find("M2");
        r.num("alias", va).num("alias2", va2);
        r.rule = "alias (> 1.1x) <= " + fmt(th.zp_alias_max, 1) + " %, alias2 (1.5-2x) <= " + fmt(th.zp_alias2_max, 1) + " %";
        if (!std::isfinite(va)) { r.result = Result::NA; r.note = "no source frequency above the output limit (upscaling)"; }
        else r.result = pf(va <= th.zp_alias_max && (!std::isfinite(va2) || va2 <= th.zp_alias2_max));
    }
    {
        Row& r = *c.rep.find("M3");
        r.rule = "interlaced: twit (V 0.55-1.0x, H < 0.5x) <= " + fmt(th.zp_twit_max, 0) + " %";
        if (c.inter) { r.num("twit", vt); r.result = std::isfinite(vt) ? pf(vt <= th.zp_twit_max) : Result::NA; }
        else r.note = "applies to interlaced output";
    }
    {
        JsonWriter w;
        w.begin_object();
        w.boolean("inter", c.inter);
        w.num("pass", round_to(vp, 2), 2);
        w.num("alias", round_to(va, 2), 2);
        w.num("alias2", round_to(va2, 2), 2);
        if (c.inter) w.num("twit", round_to(vt, 2), 2);
        w.end_object();
        c.proto = w.text();
    }
    auto point = [&](const char* id, const char* dep, const std::string& rule) {
        Row& r = *c.rep.find(id);
        const Row* d = c.rep.find(dep);
        r.set("from", Value::str(std::string(dep) + " " + result_name(d->result)));
        r.rule = rule;
        r.result = d->result;
    };
    point("R5", "M2", "M2 passes");
    point("R9", "M2", "M2 passes");
    point("R3", "M1", "M1 passes");
    if (c.inter) point("R7", "M3", "M3 passes");
}

// ---------------------------------------------------------------------------------------------------------------
// edges mode: every edge position, pixel values and the signal between the pixels
// ---------------------------------------------------------------------------------------------------------------

constexpr int kUp = 16;            // reconstructed points per pixel

// Points from * kUp .. to * kUp of the ideal sinc reconstruction of p, which stays at 0 beyond its ends.
std::vector<double> sinc_range(const std::vector<double>& p, int from, int to) {
    std::vector<double> o;
    const int n = static_cast<int>(p.size());
    for (int k = from * kUp; k <= to * kUp; ++k) {
        const int i0 = k / kUp, f = k % kUp;
        if (f == 0) { o.push_back(i0 < n ? p[i0] : 0.0); continue; }
        // sin(pi (x - i)) = +-sin(pi f / kUp): only the sign changes from sample to sample
        const double x = static_cast<double>(k) / kUp, s = std::sin(kPiD * f / kUp) / kPiD;
        double v = 0;
        for (int i = 0; i < n; ++i) v += (((i0 - i) & 1) ? -p[i] : p[i]) / (x - i);
        o.push_back(v * s);
    }
    return o;
}

struct EdgeShape { double over_b = 0, over_d = 0, ring = 0, reach = 0; };   // bright / dark side; %, %, %, pixels

// y: 0 = dark, 1 = bright, samples dx pixels apart, one rising edge with its 50 % point at sample position c
EdgeShape edge_shape(const std::vector<double>& y, double c, double dx) {
    std::vector<double> xb, eb, xd, ed;
    for (size_t i = 0; i < y.size(); ++i) if (i > c) { xb.push_back((i - c) * dx); eb.push_back(y[i] - 1); }
    for (size_t i = y.size(); i-- > 0;) if (i < c) { xd.push_back((c - i) * dx); ed.push_back(-y[i]); }
    double ob, rb, lb, od, rd, ld;
    halo_side(xb, eb, ob, rb, lb);
    halo_side(xd, ed, od, rd, ld);
    return {100 * ob, 100 * od, 100 * std::max(rb, rd), std::max(lb, ld)};
}

struct MinMax {
    double lo = 1e300, hi = -1e300;
    void add(double v) { if (std::isfinite(v)) { lo = std::min(lo, v); hi = std::max(hi, v); } else { bad = true; } }
    bool bad = false;
    std::vector<double> get() const { return bad || lo > hi ? std::vector<double>{kNaN, kNaN} : std::vector<double>{lo, hi}; }
};

struct EdgeStats { MinMax px_over, px_ring, px_reach, over, ring, reach, lin_b, lin_d, lin_ring, width, peak, line_width; };

// p: one profile across bar and line in codes; u: samples per layout unit; from, to, line: the pattern in layout units
void edge_measure(const std::vector<double>& p, double u, int from, int to, int line, EdgeStats& st) {
    using namespace layout;
    const int n = static_cast<int>(p.size()), e = static_cast<int>(std::lround(from * u)), l = static_cast<int>(std::lround(line * u));
    const int cut = static_cast<int>(std::lround((to + line) / 2.0 * u));          // between bar and line
    const double b0 = std::pow(0.25, 2.4), b1 = std::pow(0.75, 2.4);
    std::vector<double> bar, bar_lin, ln;                                          // 0 = dark, 1 = bright
    for (int i = 0; i < std::min(cut, n); ++i) {
        bar.push_back((p[i] - kEdgeLo) / (kEdgeHi - kEdgeLo));
        bar_lin.push_back((std::pow(std::max(0.0, (p[i] - kBlack) / (kWhite - kBlack)), 2.4) - b0) / (b1 - b0));
    }
    for (int i = cut; i < n; ++i) ln.push_back((p[i] - kEdgeLo) / (kEdgeHi - kEdgeLo));
    // about 40 pixels on both sides, not beyond the picture or the middle of the bar
    const int half = std::min({40, e, static_cast<int>((to - from) * u / 2)}), a = e - half, z = std::min(e + half, static_cast<int>(bar.size()) - 1);
    // the crossing nearest to the edge: the search starts close to it, the ripple of a scaler does not reach 50 %
    const std::vector<double> r = sinc_range(bar, a, z), rl = sinc_range(bar_lin, a, z);
    const double c = cross50(r, 0, 1);
    const EdgeShape rs = edge_shape(r, c, 1.0 / kUp), ls = edge_shape(rl, cross50(rl, 0, 1), 1.0 / kUp);
    const EdgeShape ps = edge_shape(slice(bar, a, z + 1), c / kUp, 1.0);
    if (!std::isfinite(c)) { st.over.bad = st.px_over.bad = st.lin_b.bad = st.width.bad = true; return; }
    st.px_over.add(std::max(ps.over_b, ps.over_d)); st.px_ring.add(ps.ring); st.px_reach.add(ps.reach);
    st.over.add(std::max(rs.over_b, rs.over_d)); st.ring.add(rs.ring); st.reach.add(rs.reach);
    st.lin_b.add(ls.over_b); st.lin_d.add(ls.over_d); st.lin_ring.add(ls.ring);
    // 10 % and 90 % points searched outwards from the 50 % point: strong ripple further out must not count
    size_t lo = static_cast<size_t>(c), hi = lo + 1;
    while (lo > 0 && r[lo] > 0.1) --lo;
    while (hi + 1 < r.size() && r[hi] < 0.9) ++hi;
    st.width.add((hi - (r[hi] - 0.9) / (r[hi] - r[hi - 1]) - lo - (0.1 - r[lo]) / (r[lo + 1] - r[lo])) / kUp);
    const int lc = l - cut, lh = std::min(12, lc);
    const std::vector<double> q = sinc_range(ln, lc - lh, std::min(lc + lh, static_cast<int>(ln.size()) - 1));
    const size_t k = std::max_element(q.begin(), q.end()) - q.begin();
    st.peak.add(100 * q[k]);
    size_t i = k, j = k;
    while (i > 0 && q[i] > q[k] / 2) --i;
    while (j + 1 < q.size() && q[j] > q[k] / 2) ++j;
    const double h = q[k] / 2, left = i + (h - q[i]) / (q[i + 1] - q[i]), right = j - (h - q[j]) / (q[j - 1] - q[j]);
    st.line_width.add((right - left) / kUp);
}

void edge_rows(Ctx& c) {
    using namespace layout;
    const Plane& f = c.out[0].y;
    const Geo& g = c.g;
    EdgeStats H, V;
    for (int k = 0; k < kEdgeN; ++k) {
        const double my = (k + 0.5) * kEdgeBlkH, mx = kEdgeSplit + (k + 0.5) * kEdgeBlkV;
        // the right half's pattern starts at kEdgeSplit: stop 60 units before it, where every ripple of the line has ended
        edge_measure(med_cols(f, g.Y(my - 6), g.Y(my + 6), 0, g.X(kEdgeSplit - 60)), g.ux, kEdgeH0, kEdgeH1, kEdgeHL, H);
        const std::vector<double> v = med_rows(f, 0, f.h, g.X(mx - 6), g.X(mx + 6));
        if (!c.inter) { edge_measure(v, g.uy, kEdgeV0, kEdgeV1, kEdgeVL, V); continue; }
        for (int fld = 0; fld < 2; ++fld) {
            std::vector<double> q;
            for (size_t i = fld; i < v.size(); i += 2) q.push_back(v[i]);
            edge_measure(q, g.uy / 2, kEdgeV0, kEdgeV1, kEdgeVL, V);
        }
    }
    auto put = [&](const char* id, const std::string& rule, std::initializer_list<std::pair<const char*, MinMax EdgeStats::*>> vals) {
        Row& r = *c.rep.find(id);
        bool ok = true;
        for (const auto& kv : vals)
            for (int s = 0; s < 2; ++s) {
                const std::vector<double> m = ((s ? V : H).*kv.second).get();
                ok = ok && all_finite(m);
                r.arr(std::string(s ? "V_" : "H_") + kv.first, m);
            }
        r.rule = rule + "; smallest and largest value over 16 edge positions" + (c.inter ? ", V per field, distances in field lines" : "");
        r.result = ok ? Result::Info : Result::Fail;
    };
    put("E1", "reported: first overshoot and ringing after it in % of the step, last distance with an error above 1 %",
        {{"over", &EdgeStats::px_over}, {"ring", &EdgeStats::px_ring}, {"reach_px", &EdgeStats::px_reach}});
    put("E2", "reported: E1 after an ideal (sinc) reconstruction",
        {{"over", &EdgeStats::over}, {"ring", &EdgeStats::ring}, {"reach_px", &EdgeStats::reach}});
    put("E3", "reported: E2 with the pixel values converted to linear light (gamma 2.4) first; 25 % to 75 % step",
        {{"over_bright", &EdgeStats::lin_b}, {"over_dark", &EdgeStats::lin_d}, {"ring", &EdgeStats::lin_ring}});
    put("E4", "reported, ideal: no change with the position; edge width 10-90 %, peak and half-height width of a line one 1080p pixel wide",
        {{"edge_width_px", &EdgeStats::width}, {"line_peak", &EdgeStats::peak}, {"line_width_px", &EdgeStats::line_width}});
    c.proto = "{}";
}

// ---------------------------------------------------------------------------------------------------------------
// X1: compare with a previous report
// ---------------------------------------------------------------------------------------------------------------

void match_rows(Ctx& c) {
    Row& r = *c.rep.find("X1");
    const Thresholds& th = c.spec.th;
    r.rule = "every number within its tolerance of the reference report (gratings " + fmt(th.match_grat, 1) + ", ringing " +
             fmt(th.match_ring, 1) + ", offsets " + fmt(th.match_px, 2) + " px, zone gains " + fmt(th.match_zone, 2) + ", other " +
             fmt(th.match_other, 1) + ")";
    if (c.spec.match_json.empty()) { r.note = "no reference report given (match)"; r.result = Result::NA; return; }
    Json j;
    std::string err;
    if (!parse_json(c.spec.match_json, j, err)) { r.note = "reference report not readable: " + err; r.result = Result::Fail; return; }
    const Json* rows = j.find("rows");
    if (!rows || rows->kind != Json::Array) { r.note = "reference report has no rows"; r.result = Result::Fail; return; }
    int compared = 0, outside = 0;
    double worst = 0;
    std::string worst_at;
    static const char* skip_rows[] = {"X1", "Z5", "R11", "U2", "U5", "C1", "K1", "G1", "Z1", "Z4"};
    for (const Json& jr : rows->items) {
        const Json* id = jr.find("id");
        const Json* vals = jr.find("values");
        if (!id || !vals) continue;
        bool skip = false;
        for (const char* s : skip_rows) if (id->str == s) skip = true;
        if (skip) continue;
        const Row* mine = c.rep.find(id->str);
        if (!mine) continue;
        for (const auto& kv : vals->members) {
            const Value* mv = mine->get(kv.first);
            if (!mv || !mv->text.empty()) continue;
            std::vector<double> ref;
            if (kv.second.kind == Json::Number) ref.push_back(kv.second.number);
            else if (kv.second.kind == Json::Array) for (const Json& x : kv.second.items) ref.push_back(x.kind == Json::Number ? x.number : kNaN);
            else continue;
            double tol = th.match_other;
            const char g0 = id->str[0];
            if (g0 == 'G' || id->str == "R1" || id->str == "R3") tol = th.match_grat;
            else if (g0 == 'C') tol = th.match_ring;
            else if (g0 == 'Z') tol = th.match_zone;
            if (kv.first == "dx" || kv.first == "dy" || kv.first.find("_px") != std::string::npos) tol = th.match_px;
            for (size_t i = 0; i < ref.size() && i < mv->v.size(); ++i) {
                if (!std::isfinite(ref[i]) || !std::isfinite(mv->v[i])) continue;
                const double d = std::fabs(ref[i] - mv->v[i]);
                ++compared;
                if (d > tol) ++outside;
                if (d / tol > worst) { worst = d / tol; worst_at = id->str + "." + kv.first + "[" + std::to_string(i) + "]"; }
            }
        }
    }
    r.num("compared", compared).num("outside_tolerance", outside).num("worst_ratio_to_tolerance", worst).set("worst_at", Value::str(worst_at));
    r.result = compared ? pf(outside == 0) : Result::Fail;
}

} // namespace

Report analyze(const AnalyzeSpec& spec, const std::vector<Image>& out, const std::vector<Image>& src) {
    Report rep;
    for (const RowDef& d : kRows) rep.add(d.id, d.sec, d.title);
    Ctx c{spec, out, src, rep, Geo{spec.out_w / 1920.0, spec.out_h / 1080.0}, spec.interlaced, conversion_name(spec), {}};
    rep.conversion = c.conv;
    rep.info["chart_mode"] = mode_name(spec.chart.mode);
    rep.info["chart_size"] = std::to_string(spec.chart.w) + "x" + std::to_string(spec.chart.h);
    rep.info["source"] = spec.source_desc;
    rep.info["output_size"] = std::to_string(spec.out_w) + "x" + std::to_string(spec.out_h);
    rep.info["scan"] = spec.interlaced ? (spec.tff ? "interlaced, top field first" : "interlaced, bottom field first") : "progressive";
    rep.info["output_frames_measured"] = std::to_string(out.size());
    rep.thresholds_json = thresholds_json(spec.th);
    if (out.empty() || src.empty()) throw std::runtime_error("no frames to measure");

    // rows that are never measured
    for (const char* id : {"R2", "R10", "R12", "X2", "N1", "N2", "K4", "B1"}) {
        Row& r = *rep.find(id);
        r.result = Result::NA;
        r.rule = "nothing to measure";
    }
    {
        Row& r = *rep.find("R8");
        r.result = Result::Info;
        r.set("chart_size", Value::str(rep.info["chart_size"]));
        r.rule = "needs runs with the 1080p and the 2160p chart; compare them with X1";
    }
    {
        Row& r = *rep.find("U1");
        r.set("conversion", Value::str(c.conv));
        r.rule = "one of 2160p to 1080p / 1080i, 1080p to 1080i, 1080p to 2160p";
        r.result = c.conv.rfind("other", 0) == 0 ? Result::Info : Result::Pass;
    }
    if (spec.chart.mode == ChartMode::Chart) {
        chart_rows(c);
        for (const char* id : {"M1", "M2", "M3"}) { Row& r = *rep.find(id); r.result = Result::NA; r.note = "needs the zone or hyper chart"; }
    } else {
        if (spec.chart.mode == ChartMode::Edges) {
            edge_rows(c);
            for (const char* id : {"M1", "M2", "M3"}) rep.find(id)->note = "needs the zone or hyper chart";
        } else zone_rows(c);
        for (const RowDef& d : kRows) {
            Row& r = *rep.find(d.id);
            const char g0 = d.id[0];
            if ((g0 == 'G' || g0 == 'Z' || g0 == 'C' || g0 == 'K' || (g0 == 'U' && d.id[1] != '1')) && r.result == Result::NA && r.note.empty()) {
                if (std::string(d.id) != "K4") r.note = "needs the chart (mode chart)";
            }
        }
    }
    if (spec.chart.mode != ChartMode::Edges)
        for (const char* id : {"E1", "E2", "E3", "E4"}) rep.find(id)->note = "needs the edges chart";
    match_rows(c);
    {
        Row& r = *rep.find("R11");
        // every judged row (pass / fail) must carry at least one finite number
        int empty = 0;
        std::string list;
        for (const Row& x : rep.rows) {
            if (x.id == "R11" || (x.result != Result::Pass && x.result != Result::Fail)) continue;
            bool finite = false;
            for (const auto& kv : x.values) {
                if (!kv.second.text.empty()) finite = true;   // summary rows (results of other rows) and labels
                else for (double v : kv.second.v) finite = finite || std::isfinite(v);
            }
            if (!finite) { ++empty; list += (list.empty() ? "" : ", ") + x.id; }
        }
        r.num("rows", static_cast<double>(rep.rows.size())).num("judged_rows_without_numbers", empty);
        if (!list.empty()) r.set("rows_without_numbers", Value::str(list));
        r.rule = "every checklist row is in the report, and every judged row has measured numbers";
        r.result = pf(empty == 0 && rep.rows.size() == sizeof(kRows) / sizeof(kRows[0]));
    }
    rep.prototype_json = c.proto;
    {   // indent the prototype block as a member of the top-level object
        std::string o;
        for (char ch : rep.prototype_json) { o += ch; if (ch == '\n') o += "  "; }
        rep.prototype_json = o;
    }
    return rep;
}

} // namespace sc
