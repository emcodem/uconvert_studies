// VapourSynth binding (API 4).
#include <memory>
#include <string>

#include "VapourSynth4.h"
#include <vector>

#include "analyze_host.hpp"
#include "chart.hpp"
#include "overlay.hpp"
#include "pixels.hpp"
#include "plugin_common.hpp"

namespace {
using namespace sc;

struct ChartData {
    ChartOptions opt;
    std::unique_ptr<Chart> chart;
    VSVideoInfo vi{};
};

const VSFrame* VS_CC chart_get_frame(int n, int activation, void* instance, void**, VSFrameContext*, VSCore* core, const VSAPI* api) {
    auto* d = static_cast<ChartData*>(instance);
    if (activation != arInitial) return nullptr;
    Image img;
    d->chart->render(n, d->opt.ss, img);
    VSFrame* f = api->newVideoFrame(&d->vi.format, d->vi.width, d->vi.height, nullptr, core);
    const Plane* src[3] = {&img.y, &img.cb, &img.cr};
    for (int i = 0; i < 3; ++i)
        store_plane(*src[i], api->getWritePtr(f, i), api->getStride(f, i), d->opt.bits, i > 0, Host::Vs);
    VSMap* m = api->getFramePropertiesRW(f);
    api->mapSetInt(m, "_ColorRange", 1, maReplace);
    api->mapSetInt(m, "_Matrix", 1, maReplace);
    api->mapSetInt(m, "_Primaries", 1, maReplace);
    api->mapSetInt(m, "_Transfer", 1, maReplace);
    api->mapSetInt(m, "_FieldBased", 0, maReplace);
    if (d->opt.ss.sx || d->opt.ss.sy) api->mapSetInt(m, "_ChromaLocation", 0, maReplace);
    api->mapSetInt(m, "_DurationNum", d->opt.fps_den, maReplace);
    api->mapSetInt(m, "_DurationDen", d->opt.fps_num, maReplace);
    api->mapSetData(m, "ScalerChart_Mode", mode_name(d->opt.spec.mode), -1, dtUtf8, maReplace);
    return f;
}

void VS_CC chart_free(void* instance, VSCore*, const VSAPI*) {
    delete static_cast<ChartData*>(instance);
}

int64_t get_int(const VSMap* in, const char* key, int64_t def, const VSAPI* api) {
    int err = 0;
    const int64_t v = api->mapGetInt(in, key, 0, &err);
    return err ? def : v;
}
std::string get_str(const VSMap* in, const char* key, const char* def, const VSAPI* api) {
    int err = 0;
    const char* v = api->mapGetData(in, key, 0, &err);
    return err ? std::string(def) : std::string(v);
}

void VS_CC chart_create(const VSMap* in, VSMap* out, void*, VSCore* core, const VSAPI* api) {
    auto d = std::make_unique<ChartData>();
    ChartOptions& o = d->opt;
    o.spec.w = static_cast<int>(get_int(in, "width", 3840, api));
    o.spec.h = static_cast<int>(get_int(in, "height", 2160, api));
    const std::string mode = get_str(in, "mode", "chart", api);
    o.length = static_cast<int>(get_int(in, "length", 50, api));
    o.fps_num = static_cast<int>(get_int(in, "fpsnum", 50, api));
    o.fps_den = static_cast<int>(get_int(in, "fpsden", 1, api));
    o.bits = static_cast<int>(get_int(in, "bits", 16, api));
    const std::string sub = get_str(in, "subsampling", "444", api);
    o.spec.period = static_cast<int>(get_int(in, "period", 100, api));
    const std::string err = finish_chart_options(o, mode, sub);
    if (!err.empty()) { api->mapSetError(out, ("Chart: " + err).c_str()); return; }
    try {
        d->chart = std::make_unique<Chart>(o.spec);
    } catch (const std::exception& e) {
        api->mapSetError(out, (std::string("Chart: ") + e.what()).c_str());
        return;
    }
    const bool f = o.bits == 32;
    api->queryVideoFormat(&d->vi.format, cfYUV, f ? stFloat : stInteger, o.bits, o.ss.sx, o.ss.sy, core);
    d->vi.width = o.spec.w;
    d->vi.height = o.spec.h;
    d->vi.numFrames = o.length;
    d->vi.fpsNum = o.fps_num;
    d->vi.fpsDen = o.fps_den;
    api->createVideoFilter(out, "Chart", &d->vi, chart_get_frame, chart_free, fmParallel, nullptr, 0, d.get(), core);
    d.release();
}
// ---- Analyze ---------------------------------------------------------------------------------------------------

bool vs_format(const VSVideoFormat& f, int& bits, Subsampling& ss, bool& has_chroma) {
    if (f.colorFamily != cfYUV && f.colorFamily != cfGray) return false;
    if (f.sampleType == stFloat && f.bitsPerSample != 32) return false;
    bits = f.sampleType == stFloat ? 32 : f.bitsPerSample;
    has_chroma = f.colorFamily == cfYUV;
    ss.sx = f.subSamplingW;
    ss.sy = f.subSamplingH;
    return true;
}

void vs_to_image(const VSFrame* f, const VSAPI* api, Image& img) {
    const VSVideoFormat* fmt = api->getVideoFrameFormat(f);
    int bits = 0; Subsampling ss; bool hc = false;
    vs_format(*fmt, bits, ss, hc);
    img.ss = ss;
    load_plane(img.y, api->getFrameWidth(f, 0), api->getFrameHeight(f, 0), api->getReadPtr(f, 0), api->getStride(f, 0), bits, false, Host::Vs);
    if (hc) {
        load_plane(img.cb, api->getFrameWidth(f, 1), api->getFrameHeight(f, 1), api->getReadPtr(f, 1), api->getStride(f, 1), bits, true, Host::Vs);
        load_plane(img.cr, api->getFrameWidth(f, 2), api->getFrameHeight(f, 2), api->getReadPtr(f, 2), api->getStride(f, 2), bits, true, Host::Vs);
    }
}

void image_to_vs(const Image& img, VSFrame* f, const VSAPI* api) {
    const VSVideoFormat* fmt = api->getVideoFrameFormat(f);
    int bits = 0; Subsampling ss; bool hc = false;
    vs_format(*fmt, bits, ss, hc);
    store_plane(img.y, api->getWritePtr(f, 0), api->getStride(f, 0), bits, false, Host::Vs);
    if (hc) {
        store_plane(img.cb, api->getWritePtr(f, 1), api->getStride(f, 1), bits, true, Host::Vs);
        store_plane(img.cr, api->getWritePtr(f, 2), api->getStride(f, 2), bits, true, Host::Vs);
    }
}

struct AnalyzeData {
    VSNode* node = nullptr;
    VSNode* source = nullptr;
    VSVideoInfo vi{};
    std::unique_ptr<AnalyzeState> state;
    std::unique_ptr<Chart> chart;
};

const VSFrame* VS_CC analyze_get_frame(int n, int activation, void* instance, void**, VSFrameContext* ctx, VSCore* core, const VSAPI* api) {
    auto* d = static_cast<AnalyzeData*>(instance);
    const int nout = d->state->output_frames(), nsrc = d->state->source_frames();
    if (activation == arInitial) {
        for (int i = 0; i < nout; ++i) api->requestFrameFilter(std::min(i, d->vi.numFrames - 1), d->node, ctx);
        if (d->source) {
            const VSVideoInfo* sv = api->getVideoInfo(d->source);
            for (int i = 0; i < nsrc; ++i) api->requestFrameFilter(std::min(i, sv->numFrames - 1), d->source, ctx);
        }
        api->requestFrameFilter(n, d->node, ctx);
        return nullptr;
    }
    if (activation != arAllFramesReady) return nullptr;
    const std::string& err = d->state->ensure(
        [&](int i, Image& img) {
            const VSFrame* f = api->getFrameFilter(std::min(i, d->vi.numFrames - 1), d->node, ctx);
            vs_to_image(f, api, img);
            api->freeFrame(f);
        },
        [&](int i, Image& img) {
            if (d->source) {
                const VSVideoInfo* sv = api->getVideoInfo(d->source);
                const VSFrame* f = api->getFrameFilter(std::min(i, sv->numFrames - 1), d->source, ctx);
                vs_to_image(f, api, img);
                api->freeFrame(f);
            } else d->chart->render(i, d->state->opt().src_ss, img);
        });
    if (!err.empty()) {
        api->setFilterError(("Analyze: " + err).c_str(), ctx);
        return nullptr;
    }
    const VSFrame* src = api->getFrameFilter(n, d->node, ctx);
    VSFrame* f = api->copyFrame(src, core);
    api->freeFrame(src);
    if (d->state->opt().overlay) {
        Image img;
        vs_to_image(f, api, img);
        draw_overlay(d->state->report(), img);
        image_to_vs(img, f, api);
    }
    VSMap* m = api->getFramePropertiesRW(f);
    d->state->props(
        [&](const char* k, int v) { api->mapSetInt(m, k, v, maReplace); },
        [&](const char* k, const std::vector<double>& v) { api->mapSetFloatArray(m, k, v.data(), static_cast<int>(v.size())); },
        [&](const char* k, const std::string& s) { api->mapSetData(m, k, s.data(), static_cast<int>(s.size()), dtUtf8, maReplace); });
    return f;
}

void VS_CC analyze_free(void* instance, VSCore*, const VSAPI* api) {
    auto* d = static_cast<AnalyzeData*>(instance);
    api->freeNode(d->node);
    if (d->source) api->freeNode(d->source);
    delete d;
}

void VS_CC analyze_create(const VSMap* in, VSMap* out, void*, VSCore* core, const VSAPI* api) {
    auto d = std::make_unique<AnalyzeData>();
    d->node = api->mapGetNode(in, "clip", 0, nullptr);
    d->vi = *api->getVideoInfo(d->node);
    int err = 0;
    d->source = api->mapGetNode(in, "source", 0, &err);
    if (err) d->source = nullptr;
    auto fail = [&](const std::string& msg) {
        api->mapSetError(out, ("Analyze: " + msg).c_str());
        api->freeNode(d->node);
        if (d->source) api->freeNode(d->source);
    };
    int bits = 0; Subsampling ss; bool hc = false;
    if (!vs_format(d->vi.format, bits, ss, hc) || d->vi.width == 0) return fail("the clip must be constant-format YUV or Gray");
    AnalyzeOptions o;
    AnalyzeSpec& sp = o.spec;
    sp.chart.w = static_cast<int>(get_int(in, "src_width", 3840, api));
    sp.chart.h = static_cast<int>(get_int(in, "src_height", 2160, api));
    if (!parse_mode(get_str(in, "mode", "chart", api), sp.chart.mode)) return fail("mode must be \"chart\", \"zone\", \"hyper\" or \"edges\"");
    sp.chart.period = static_cast<int>(get_int(in, "period", 100, api));
    sp.interlaced = get_int(in, "interlaced", 0, api) != 0;
    sp.tff = get_int(in, "tff", 1, api) != 0;
    o.src_frames = static_cast<int>(get_int(in, "frames", 0, api));
    sp.temporal = get_int(in, "temporal", 0, api) != 0;
    o.report_path = get_str(in, "report", "", api);
    o.text_path = get_str(in, "text", "", api);
    o.match_path = get_str(in, "match", "", api);
    o.overlay = get_int(in, "overlay", 0, api) != 0;
    o.limits = get_str(in, "limits", "", api);
    o.src_ss = hc ? ss : Subsampling{};
    {
        const std::string sub = get_str(in, "src_subsampling", "", api);
        if (!sub.empty() && !parse_subsampling(sub, o.src_ss)) return fail("src_subsampling must be \"444\", \"422\" or \"420\"");
    }
    if (o.src_ss.sx || o.src_ss.sy) sp.source_desc = o.src_ss.sy ? "generated 4:2:0" : "generated 4:2:2";
    sp.out_w = d->vi.width;
    sp.out_h = d->vi.height;
    if (d->source) {
        const VSVideoInfo* sv = api->getVideoInfo(d->source);
        int sb = 0; Subsampling sss; bool shc = false;
        if (!vs_format(sv->format, sb, sss, shc) || sv->width == 0) return fail("source must be constant-format YUV or Gray");
        sp.chart.w = sv->width;
        sp.chart.h = sv->height;
        sp.source_bits = sb;
        sp.source_desc = "clip";
        o.have_source_clip = true;
    }
    const std::string lerr = apply_limits(o.limits, sp.th);
    if (!lerr.empty()) return fail(lerr);
    if (sp.out_w < 64 || sp.out_h < 64) return fail("the clip is too small");
    try {
        d->chart = std::make_unique<Chart>(sp.chart);
        d->state = std::make_unique<AnalyzeState>(std::move(o));
    } catch (const std::exception& e) {
        return fail(e.what());
    }
    std::vector<VSFilterDependency> deps = {{d->node, rpGeneral}};
    if (d->source) deps.push_back({d->source, rpGeneral});
    api->createVideoFilter(out, "Analyze", &d->vi, analyze_get_frame, analyze_free, fmParallelRequests, deps.data(),
                           static_cast<int>(deps.size()), d.get(), core);
    d.release();
}
} // namespace

VS_EXTERNAL_API(void) VapourSynthPluginInit2(VSPlugin* plugin, const VSPLUGINAPI* vspapi) {
    vspapi->configPlugin("com.emcodem.scalerchart", "scaler", "EBU Tech 3384 test chart and measurements",
                         VS_MAKE_VERSION(1, 0), VAPOURSYNTH_API_VERSION, 0, plugin);
    vspapi->registerFunction("Chart",
                             "width:int:opt;height:int:opt;mode:data:opt;length:int:opt;fpsnum:int:opt;fpsden:int:opt;"
                             "bits:int:opt;subsampling:data:opt;period:int:opt;",
                             "clip:vnode;", chart_create, nullptr, plugin);
    vspapi->registerFunction("Analyze",
                             "clip:vnode;src_width:int:opt;src_height:int:opt;mode:data:opt;period:int:opt;source:vnode:opt;"
                             "interlaced:int:opt;tff:int:opt;frames:int:opt;temporal:int:opt;report:data:opt;text:data:opt;"
                             "match:data:opt;overlay:int:opt;limits:data:opt;src_subsampling:data:opt;",
                             "clip:vnode;", analyze_create, nullptr, plugin);
}
