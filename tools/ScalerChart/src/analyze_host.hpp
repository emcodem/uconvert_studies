// Host-independent part of the ScalerAnalyze filter: options, one-time report computation, files, properties.
#pragma once
#include <cstdio>
#include <functional>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

#include "analyze.hpp"
#include "report.hpp"

namespace sc {

struct AnalyzeOptions {
    AnalyzeSpec spec;
    int src_frames = 0;            // 0 = default for the mode
    std::string report_path, text_path, match_path, limits;
    bool overlay = false;
    bool have_source_clip = false;
    Subsampling src_ss;            // chroma of the generated source (default: as the clip)
};

// "name=value name=value" (spaces, commas or semicolons) -> thresholds. Returns an error message or "".
inline std::string apply_limits(const std::string& s, Thresholds& t) {
    std::string norm = s;
    for (char& c : norm) if (c == ',' || c == ';') c = ' ';
    std::istringstream in(norm);
    std::string item;
    struct F { const char* name; double* d; int* i; };
    const F fields[] = {
        {"passband_lo", &t.passband_lo, nullptr}, {"passband_hi", &t.passband_hi, nullptr},
        {"alias_from", &t.alias_from, nullptr}, {"alias_max", &t.alias_max, nullptr},
        {"up_min", &t.up_min, nullptr}, {"up_image_max", &t.up_image_max, nullptr},
        {"kell_lo", &t.kell_lo, nullptr}, {"kell_hi", &t.kell_hi, nullptr},
        {"h_min", &t.h_min, nullptr}, {"vroll_lo", nullptr, &t.vroll_lo}, {"vroll_hi", nullptr, &t.vroll_hi},
        {"twitter_max", &t.twitter_max, nullptr}, {"ring_max", &t.ring_max, nullptr}, {"ring_len_max", &t.ring_len_max, nullptr},
        {"thin_lo", &t.thin_lo, nullptr}, {"thin_hi", &t.thin_hi, nullptr}, {"flicker_max", &t.flicker_max, nullptr},
        {"vt_dv_max", &t.vt_dv_max, nullptr}, {"chroma_offset_max", &t.chroma_offset_max, nullptr},
        {"chroma_mismatch_max", &t.chroma_mismatch_max, nullptr}, {"chroma_ring_max", &t.chroma_ring_max, nullptr},
        {"level_tol", &t.level_tol, nullptr}, {"colour_tol", &t.colour_tol, nullptr},
        {"zp_alias_max", &t.zp_alias_max, nullptr}, {"zp_alias2_max", &t.zp_alias2_max, nullptr}, {"zp_twit_max", &t.zp_twit_max, nullptr},
        {"match_grat", &t.match_grat, nullptr}, {"match_ring", &t.match_ring, nullptr}, {"match_px", &t.match_px, nullptr},
        {"match_zone", &t.match_zone, nullptr}, {"match_other", &t.match_other, nullptr},
    };
    while (in >> item) {
        const size_t eq = item.find('=');
        if (eq == std::string::npos) return "limits: '" + item + "' is not name=value";
        const std::string k = item.substr(0, eq), v = item.substr(eq + 1);
        bool found = false;
        for (const F& f : fields) {
            if (k != f.name) continue;
            char* end = nullptr;
            const double x = std::strtod(v.c_str(), &end);
            if (end == v.c_str() || *end) return "limits: bad number for " + k;
            if (f.d) *f.d = x; else *f.i = static_cast<int>(x);
            found = true;
        }
        if (!found) return "limits: unknown name '" + k + "'";
    }
    return {};
}

inline bool read_file(const std::string& path, std::string& out) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    char buf[65536];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
    std::fclose(f);
    return true;
}
inline bool write_file(const std::string& path, const std::string& s) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    const bool ok = std::fwrite(s.data(), 1, s.size(), f) == s.size();
    return std::fclose(f) == 0 && ok;
}

// Computes the report once; thread-safe.
class AnalyzeState {
public:
    explicit AnalyzeState(AnalyzeOptions o) : opt_(std::move(o)) {
        if (opt_.src_frames <= 0) opt_.src_frames = default_source_frames(opt_.spec.chart.mode);
    }
    const AnalyzeOptions& opt() const { return opt_; }
    int output_frames() const { return std::max(1, output_frames_for(opt_.src_frames, opt_.spec.interlaced)); }
    int source_frames() const { return opt_.src_frames; }

    // get_out(i) / get_src(i) deliver the measured output frame i and source frame i (only called once each).
    // Returns an error message, or "" when the report is ready.
    const std::string& ensure(const std::function<void(int, Image&)>& get_out, const std::function<void(int, Image&)>& get_src) {
        std::lock_guard<std::mutex> lk(mu_);
        if (done_) return error_;
        done_ = true;
        try {
            std::vector<Image> out(static_cast<size_t>(output_frames())), src(static_cast<size_t>(source_frames()));
            for (int i = 0; i < output_frames(); ++i) get_out(i, out[i]);
            for (int i = 0; i < source_frames(); ++i) get_src(i, src[i]);
            AnalyzeSpec sp = opt_.spec;
            if (!opt_.match_path.empty() && !read_file(opt_.match_path, sp.match_json)) {
                error_ = "cannot read the match report " + opt_.match_path;
                return error_;
            }
            report_ = analyze(sp, out, src);
            json_ = report_.to_json();
            if (!opt_.report_path.empty() && !write_file(opt_.report_path, json_)) error_ = "cannot write " + opt_.report_path;
            if (!opt_.text_path.empty() && !write_file(opt_.text_path, report_.to_text())) error_ = "cannot write " + opt_.text_path;
        } catch (const std::exception& e) {
            error_ = e.what();
        }
        return error_;
    }
    const Report& report() const { return report_; }
    const std::string& json() const { return json_; }

    // Frame properties: callbacks for int, float array and string.
    template <class SetInt, class SetFloats, class SetStr>
    void props(SetInt set_int, SetFloats set_floats, SetStr set_str) const {
        const std::vector<std::string> failed = report_.failed();
        set_int("SA_Pass", failed.empty() ? 1 : 0);
        std::string fl;
        for (const auto& id : failed) fl += (fl.empty() ? "" : ",") + id;
        set_str("SA_Failed", fl);
        set_str("SA_Conversion", report_.conversion);
        set_str("SA_Report", json_);
        for (const Row& r : report_.rows) {
            set_int(("SA_" + r.id).c_str(), result_code(r.result));
            for (const auto& kv : r.values) {
                const std::string key = "SA_" + r.id + "_" + kv.first;
                if (!kv.second.text.empty()) set_str(key.c_str(), kv.second.text);
                else if (!kv.second.v.empty()) set_floats(key.c_str(), kv.second.v);
            }
        }
    }

private:
    AnalyzeOptions opt_;
    std::mutex mu_;
    bool done_ = false;
    std::string error_, json_;
    Report report_;
};

} // namespace sc
