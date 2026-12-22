// Small numeric helpers with the same semantics as the numpy calls of the reference measurements
// (median of an even count = mean of the two middle values, population standard deviation, etc.).
#pragma once
#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace sc {

constexpr double kPiD = 3.141592653589793;
constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();

inline double median(std::vector<double> v) {
    if (v.empty()) return kNaN;
    const size_t n = v.size(), m = n / 2;
    std::nth_element(v.begin(), v.begin() + m, v.end());
    const double hi = v[m];
    if (n & 1) return hi;
    const double lo = *std::max_element(v.begin(), v.begin() + m);
    return (lo + hi) / 2;
}

inline double mean(const std::vector<double>& v) {
    double s = 0;
    for (double x : v) s += x;
    return v.empty() ? kNaN : s / v.size();
}

// population standard deviation (numpy std, ddof 0), two-pass
inline double stdev(const double* p, size_t n) {
    if (!n) return kNaN;
    double s = 0;
    for (size_t i = 0; i < n; ++i) s += p[i];
    const double m = s / n;
    double q = 0;
    for (size_t i = 0; i < n; ++i) q += (p[i] - m) * (p[i] - m);
    return std::sqrt(q / n);
}
inline double stdev(const std::vector<double>& v) { return stdev(v.data(), v.size()); }

inline double vmax(const std::vector<double>& v) { return v.empty() ? kNaN : *std::max_element(v.begin(), v.end()); }
inline double vmin(const std::vector<double>& v) { return v.empty() ? kNaN : *std::min_element(v.begin(), v.end()); }

// Least-squares amplitude of a sinusoid of known frequency f (cycles per sample): fit cos, sin and a constant.
// resid_rms (optional) receives the rms of the fit residual.
inline double sine_amp(const std::vector<double>& sig, double f, double* resid_rms = nullptr) {
    const size_t n = sig.size();
    std::vector<double> c(n), s(n);
    double M[3][4] = {{0}};
    for (size_t i = 0; i < n; ++i) {
        c[i] = std::cos(2 * kPiD * f * i);
        s[i] = std::sin(2 * kPiD * f * i);
        const double r[3] = {c[i], s[i], 1.0};
        for (int j = 0; j < 3; ++j) {
            M[j][3] += r[j] * sig[i];
            for (int k = 0; k < 3; ++k) M[j][k] += r[j] * r[k];
        }
    }
    // Gauss-Jordan with partial pivoting. A singular column (sin at f = 0 or 0.5) keeps its coefficient at 0.
    double x[3] = {0, 0, 0};
    int pivcol[3] = {-1, -1, -1};
    int row = 0;
    for (int col = 0; col < 3 && row < 3; ++col) {
        int p = row;
        for (int r = row + 1; r < 3; ++r) if (std::fabs(M[r][col]) > std::fabs(M[p][col])) p = r;
        if (std::fabs(M[p][col]) < 1e-9 * (static_cast<double>(n) + 1)) continue;
        for (int k = 0; k < 4; ++k) std::swap(M[row][k], M[p][k]);
        for (int r = 0; r < 3; ++r) {
            if (r == row) continue;
            const double q = M[r][col] / M[row][col];
            for (int k = 0; k < 4; ++k) M[r][k] -= q * M[row][k];
        }
        pivcol[row++] = col;
    }
    for (int r = 0; r < row; ++r) x[pivcol[r]] = M[r][3] / M[r][pivcol[r]];
    if (resid_rms) {
        double q = 0;
        for (size_t i = 0; i < n; ++i) {
            const double e = sig[i] - (x[0] * c[i] + x[1] * s[i] + x[2]);
            q += e * e;
        }
        *resid_rms = n ? std::sqrt(q / n) : kNaN;
    }
    return std::hypot(x[0], x[1]);
}

// numpy.hanning(M)
inline std::vector<double> hanning(size_t m) {
    std::vector<double> w(m);
    if (m == 1) { w[0] = 1; return w; }
    for (size_t n = 0; n < m; ++n) w[n] = 0.5 - 0.5 * std::cos(2 * kPiD * n / (m - 1));
    return w;
}

// argmax over bins 0..pad/2 of |rfft(x * hanning, pad)| after removing the mean, as an index (first maximum).
inline int padded_fft_peak(const std::vector<double>& x, int pad) {
    const size_t n = x.size();
    const double m = mean(x);
    const std::vector<double> win = hanning(n);
    std::vector<double> y(n), ct(static_cast<size_t>(pad)), st(static_cast<size_t>(pad));
    for (size_t i = 0; i < n; ++i) y[i] = (x[i] - m) * win[i];
    for (int j = 0; j < pad; ++j) { ct[j] = std::cos(2 * kPiD * j / pad); st[j] = std::sin(2 * kPiD * j / pad); }
    int best = 0;
    double bv = -1;
    for (int k = 0; k <= pad / 2; ++k) {
        double re = 0, im = 0;
        size_t ph = 0;
        for (size_t i = 0; i < n; ++i) {
            re += y[i] * ct[ph];
            im -= y[i] * st[ph];
            ph = (ph + static_cast<size_t>(k)) % static_cast<size_t>(pad);
        }
        const double v = re * re + im * im;
        if (v > bv) { bv = v; best = k; }
    }
    return best;
}

// Python's round(x, nd) for reporting (round half to even on the scaled value).
inline double round_to(double x, int nd) {
    if (!std::isfinite(x)) return x;
    const double p = std::pow(10.0, nd);
    return std::nearbyint(x * p) / p;
}

} // namespace sc
