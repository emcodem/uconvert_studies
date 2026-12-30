// AviSynth+ binding (C++ API, interface 8 and later: frame properties need AviSynth+ 3.7.0 or newer).
#include <memory>
#include <string>
#include <vector>

#include "avisynth.h"
#include "analyze_host.hpp"
#include "chart.hpp"
#include "overlay.hpp"
#include "pixels.hpp"
#include "plugin_common.hpp"

const AVS_Linkage* AVS_linkage = nullptr;

namespace {
using namespace sc;

int avs_pixel_type(int bits, const Subsampling& ss) {
    const bool f = bits == 32;
    if (ss.sx == 0 && ss.sy == 0)
        return f ? VideoInfo::CS_YUV444PS : bits == 10 ? VideoInfo::CS_YUV444P10 : bits == 12 ? VideoInfo::CS_YUV444P12
             : bits == 14 ? VideoInfo::CS_YUV444P14 : VideoInfo::CS_YUV444P16;
    if (ss.sy == 0)
        return f ? VideoInfo::CS_YUV422PS : bits == 10 ? VideoInfo::CS_YUV422P10 : bits == 12 ? VideoInfo::CS_YUV422P12
             : bits == 14 ? VideoInfo::CS_YUV422P14 : VideoInfo::CS_YUV422P16;
    return f ? VideoInfo::CS_YUV420PS : bits == 10 ? VideoInfo::CS_YUV420P10 : bits == 12 ? VideoInfo::CS_YUV420P12
         : bits == 14 ? VideoInfo::CS_YUV420P14 : VideoInfo::CS_YUV420P16;
}

void set_colour_props(IScriptEnvironment* env, PVideoFrame& f, const ChartSpec& spec, const Subsampling& ss) {
    AVSMap* m = env->getFramePropsRW(f);
    env->propSetInt(m, "_ColorRange", 1, 0);      // limited
    env->propSetInt(m, "_Matrix", 1, 0);          // BT.709
    env->propSetInt(m, "_Primaries", 1, 0);
    env->propSetInt(m, "_Transfer", 1, 0);
    env->propSetInt(m, "_FieldBased", 0, 0);      // progressive
    if (ss.sx || ss.sy) env->propSetInt(m, "_ChromaLocation", 0, 0);   // left
    env->propSetData(m, "ScalerChart_Mode", mode_name(spec.mode), -1, 0);
}

class ScalerChartAvs : public IClip {
public:
    ScalerChartAvs(const ChartOptions& o, IScriptEnvironment* env) : opt_(o), chart_(o.spec) {
        memset(&vi_, 0, sizeof(vi_));
        vi_.width = o.spec.w;
        vi_.height = o.spec.h;
        vi_.pixel_type = avs_pixel_type(o.bits, o.ss);
        vi_.num_frames = o.length;
        vi_.SetFPS(o.fps_num, o.fps_den);
        (void)env;
    }
    PVideoFrame __stdcall GetFrame(int n, IScriptEnvironment* env) override {
        Image img;
        chart_.render(n, opt_.ss, img);
        PVideoFrame f = env->NewVideoFrameP(vi_, nullptr);
        const int planes[3] = {PLANAR_Y, PLANAR_U, PLANAR_V};
        const Plane* src[3] = {&img.y, &img.cb, &img.cr};
        for (int i = 0; i < 3; ++i)
            store_plane(*src[i], f->GetWritePtr(planes[i]), f->GetPitch(planes[i]), opt_.bits, i > 0, Host::Avs);
        set_colour_props(env, f, opt_.spec, opt_.ss);
        return f;
    }
    const VideoInfo& __stdcall GetVideoInfo() override { return vi_; }
    bool __stdcall GetParity(int) override { return false; }
    void __stdcall GetAudio(void*, int64_t, int64_t, IScriptEnvironment*) override {}
    int __stdcall SetCacheHints(int hints, int) override { return hints == CACHE_GET_MTMODE ? MT_NICE_FILTER : 0; }

private:
    ChartOptions opt_;
    Chart chart_;
    VideoInfo vi_;
};

AVSValue __cdecl create_chart(AVSValue args, void*, IScriptEnvironment* env) {
    ChartOptions o;
    o.spec.w = args[0].AsInt(3840);
    o.spec.h = args[1].AsInt(2160);
    const std::string mode = args[2].AsString("chart");
    o.length = args[3].AsInt(50);
    o.fps_num = args[4].AsInt(50);
    o.fps_den = args[5].AsInt(1);
    o.bits = args[6].AsInt(16);
    const std::string sub = args[7].AsString("444");
    o.spec.period = args[8].AsInt(100);
    std::string err = finish_chart_options(o, mode, sub);
    if (!err.empty()) env->ThrowError("ScalerChart: %s", err.c_str());
    try {
        return new ScalerChartAvs(o, env);
    } catch (const std::exception& e) {
        env->ThrowError("ScalerChart: %s", e.what());
    }
    return AVSValue();
}
// ---- ScalerAnalyze --------------------------------------------------------------------------------------------

bool frame_format(const VideoInfo& vi, int& bits, Subsampling& ss, bool& has_chroma) {
    if (!vi.IsPlanar() || !(vi.IsYUV() || vi.IsY())) return false;
    bits = vi.BitsPerComponent();
    has_chroma = !vi.IsY();
    if (has_chroma) {
        ss.sx = vi.GetPlaneWidthSubsampling(PLANAR_U);
        ss.sy = vi.GetPlaneHeightSubsampling(PLANAR_U);
    }
    return true;
}

void frame_to_image(const PVideoFrame& f, const VideoInfo& vi, Image& img) {
    int bits = 0; Subsampling ss; bool hc = false;
    frame_format(vi, bits, ss, hc);
    img.ss = ss;
    load_plane(img.y, vi.width, vi.height, f->GetReadPtr(PLANAR_Y), f->GetPitch(PLANAR_Y), bits, false, Host::Avs);
    if (hc) {
        const int cw = vi.width >> ss.sx, ch = vi.height >> ss.sy;
        load_plane(img.cb, cw, ch, f->GetReadPtr(PLANAR_U), f->GetPitch(PLANAR_U), bits, true, Host::Avs);
        load_plane(img.cr, cw, ch, f->GetReadPtr(PLANAR_V), f->GetPitch(PLANAR_V), bits, true, Host::Avs);
    }
}

void image_to_frame(const Image& img, PVideoFrame& f, const VideoInfo& vi) {
    int bits = 0; Subsampling ss; bool hc = false;
    frame_format(vi, bits, ss, hc);
    store_plane(img.y, f->GetWritePtr(PLANAR_Y), f->GetPitch(PLANAR_Y), bits, false, Host::Avs);
    if (hc) {
        store_plane(img.cb, f->GetWritePtr(PLANAR_U), f->GetPitch(PLANAR_U), bits, true, Host::Avs);
        store_plane(img.cr, f->GetWritePtr(PLANAR_V), f->GetPitch(PLANAR_V), bits, true, Host::Avs);
    }
}

class ScalerAnalyzeAvs : public GenericVideoFilter {
public:
    ScalerAnalyzeAvs(PClip child, PClip source, AnalyzeOptions o)
        : GenericVideoFilter(child), source_(source), state_(std::move(o)), chart_(state_.opt().spec.chart) {}

    PVideoFrame __stdcall GetFrame(int n, IScriptEnvironment* env) override {
        const std::string& err = state_.ensure(
            [&](int i, Image& img) {
                const int k = std::min(i, vi.num_frames - 1);
                frame_to_image(child->GetFrame(k, env), vi, img);
            },
            [&](int i, Image& img) {
                if (source_) {
                    const VideoInfo& sv = source_->GetVideoInfo();
                    frame_to_image(source_->GetFrame(std::min(i, sv.num_frames - 1), env), sv, img);
                } else chart_.render(i, state_.opt().src_ss, img);
            });
        if (!err.empty()) env->ThrowError("ScalerAnalyze: %s", err.c_str());
        PVideoFrame f = child->GetFrame(n, env);
        env->MakeWritable(&f);
        if (state_.opt().overlay) {
            Image img;
            frame_to_image(f, vi, img);
            draw_overlay(state_.report(), img);
            image_to_frame(img, f, vi);
        }
        AVSMap* m = env->getFramePropsRW(f);
        state_.props(
            [&](const char* k, int v) { env->propSetInt(m, k, v, 0); },
            [&](const char* k, const std::vector<double>& v) { env->propSetFloatArray(m, k, v.data(), static_cast<int>(v.size())); },
            [&](const char* k, const std::string& s) { env->propSetData(m, k, s.data(), static_cast<int>(s.size()), 0); });
        return f;
    }
    int __stdcall SetCacheHints(int hints, int) override { return hints == CACHE_GET_MTMODE ? MT_SERIALIZED : 0; }

private:
    PClip source_;
    AnalyzeState state_;
    Chart chart_;
};

AVSValue __cdecl create_analyze(AVSValue args, void*, IScriptEnvironment* env) {
    PClip child = args[0].AsClip();
    const VideoInfo& vi = child->GetVideoInfo();
    int bits = 0; Subsampling ss; bool hc = false;
    if (!frame_format(vi, bits, ss, hc)) env->ThrowError("ScalerAnalyze: the clip must be planar YUV or Y");
    AnalyzeOptions o;
    AnalyzeSpec& sp = o.spec;
    sp.chart.w = args[1].AsInt(3840);
    sp.chart.h = args[2].AsInt(2160);
    const std::string mode = args[3].AsString("chart");
    if (!parse_mode(mode, sp.chart.mode)) env->ThrowError("ScalerAnalyze: mode must be \"chart\", \"zone\", \"hyper\" or \"edges\"");
    sp.chart.period = args[4].AsInt(100);
    PClip source = args[5].Defined() ? args[5].AsClip() : PClip();
    sp.interlaced = args[6].AsBool(false);
    sp.tff = args[7].AsBool(true);
    o.src_frames = args[8].AsInt(0);
    sp.temporal = args[9].AsBool(false);
    o.report_path = args[10].AsString("");
    o.text_path = args[11].AsString("");
    o.match_path = args[12].AsString("");
    o.overlay = args[13].AsBool(false);
    o.limits = args[14].AsString("");
    o.src_ss = hc ? ss : Subsampling{};
    if (args[15].Defined() && !parse_subsampling(args[15].AsString(""), o.src_ss))
        env->ThrowError("ScalerAnalyze: src_subsampling must be \"444\", \"422\" or \"420\"");
    if (o.src_ss.sx || o.src_ss.sy) sp.source_desc = o.src_ss.sy ? "generated 4:2:0" : "generated 4:2:2";
    sp.out_w = vi.width;
    sp.out_h = vi.height;
    if (source) {
        const VideoInfo& sv = source->GetVideoInfo();
        int sb = 0; Subsampling sss; bool shc = false;
        if (!frame_format(sv, sb, sss, shc)) env->ThrowError("ScalerAnalyze: source must be planar YUV or Y");
        sp.chart.w = sv.width;
        sp.chart.h = sv.height;
        sp.source_bits = sb;
        sp.source_desc = "clip";
        o.have_source_clip = true;
    }
    const std::string lerr = apply_limits(o.limits, sp.th);
    if (!lerr.empty()) env->ThrowError("ScalerAnalyze: %s", lerr.c_str());
    if (sp.chart.w < 16 || sp.chart.h < 16) env->ThrowError("ScalerAnalyze: bad source size");
    if (sp.out_w < 64 || sp.out_h < 64) env->ThrowError("ScalerAnalyze: the clip is too small");
    try {
        return new ScalerAnalyzeAvs(child, source, std::move(o));
    } catch (const std::exception& e) {
        env->ThrowError("ScalerAnalyze: %s", e.what());
    }
    return AVSValue();
}
} // namespace

extern "C" __declspec(dllexport) const char* __stdcall AvisynthPluginInit3(IScriptEnvironment* env, const AVS_Linkage* const vectors) {
    AVS_linkage = vectors;
    env->AddFunction("ScalerChart", "[width]i[height]i[mode]s[length]i[fps_num]i[fps_den]i[bits]i[subsampling]s[period]i",
                     create_chart, nullptr);
    env->AddFunction("ScalerAnalyze",
                     "c[src_width]i[src_height]i[mode]s[period]i[source]c[interlaced]b[tff]b[frames]i[temporal]b"
                     "[report]s[text]s[match]s[overlay]b[limits]s[src_subsampling]s",
                     create_analyze, nullptr);
    return "ScalerChart / ScalerAnalyze: EBU Tech 3384 test chart and measurements";
}
