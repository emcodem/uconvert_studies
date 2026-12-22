"""Kell-factor sweep: how strong must a vertical field filter be before interlaced output stops flickering?

1. Chart: one field filter family (9-tap Hann-windowed sinc, cut-off fc in cycles per frame line) is swept over
   fc; ScalerAnalyze measures the G4 ratio (V / H 50 % points) of each 1080p -> 1080i result.
2. Footage: the filters closest to the target ratios are applied to a progressive clip; both fields of each output
   frame come from the same picture, so the field-to-field difference is the flicker (twitter) of still detail and
   nothing else. Measured per frame (luma, 8-bit code units):
     twitter = mean |bottom-field line - mean of the top-field lines above and below it|
     sharp   = mean |vertical second difference| of the frame
   With both fields from one picture these two are the same signal (twitter = sharp / 2 on odd lines), so the
   vertical amplitude spectrum is also reported in bands of cycles per frame line: line twitter sits near 0.5,
   visible vertical detail lower down.
   Every 10th frame of the clip is measured.
3. Optional: short interlaced clips (10-bit 4:2:2 intermediate, top field first) for viewing.

usage: python -I tools/kell_sweep.py <clip> [--render N] [--start F]
  N frames from frame F per variant (default: no clips). Output: build/kell/ (sweep.json, *.mov).
Needs a Python with vapoursynth + numpy, ffms2 and ffmpeg (env FFMS2_DLL, FFMPEG override the defaults).
"""
import json, os, subprocess, sys
import numpy as np
import vapoursynth as vs

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'build', 'kell')
DLL = os.environ.get('SCALERCHART_DLL', os.path.join(ROOT, 'build', 'ScalerChart.dll'))
FFMS2 = os.environ.get('FFMS2_DLL', 'ffms2.dll')
FFMPEG = os.environ.get('FFMPEG', 'ffmpeg')
TARGETS = [0.55, 0.60, 0.65, 0.70, 0.75, 0.80]
NOWIN = 0x08000000

core = vs.core
core.std.LoadPlugin(DLL)


def taps(fc):
    if fc is None:
        return None
    n = np.arange(-4, 5)
    h = 2 * fc * np.sinc(2 * fc * n) * (0.5 + 0.5 * np.cos(np.pi * n / 5))
    t = [int(round(x)) for x in h / h.sum() * 1000]
    t[4] += 1000 - sum(t)                       # DC exactly 1
    return t


def vfilter(c, t):
    return c if t is None else core.std.Convolution(c, matrix=t, mode='v')


def weave_pairs(c):
    """two progressive frames -> one woven frame (top field from frame 2n, bottom from 2n+1)"""
    f = core.std.SeparateFields(core.std.SetFieldBased(c, 0), tff=True)
    return core.std.DoubleWeave(core.std.SelectEvery(f, 4, [0, 3]), tff=True)[::2]


def g4(fc):
    c = core.scaler.Chart(width=1920, height=1080, length=16)
    a = core.scaler.Analyze(weave_pairs(vfilter(c, taps(fc))), src_width=1920, src_height=1080, interlaced=1)
    rep = json.loads(a.get_frame(0).props['SA_Report'])
    row = next(r for r in rep['rows'] if r['id'] == 'G4')
    return row['values'], row['result']


def chart_sweep():
    pts = []
    for i in range(0, 31):
        fc = 0.20 + 0.01 * i
        v, res = g4(fc)
        pts.append({'fc': round(fc, 3), 'ratio': v['ratio'], 'h50_pct': v['h50_pct'], 'v50_pct': v['v50_pct'],
                    'result': res})
    v, res = g4(None)
    pts.append({'fc': None, 'ratio': v['ratio'], 'h50_pct': v['h50_pct'], 'v50_pct': v['v50_pct'], 'result': res})
    return pts


def source(path):
    core.std.LoadPlugin(FFMS2)
    c = core.ffms2.Source(path)
    return core.resize.Point(c, format=vs.YUV420P16)


BANDS = [(0.05, 0.15), (0.15, 0.25), (0.25, 0.35), (0.35, 0.45), (0.45, 0.50)]


def measure(c, step=10):
    """twitter, sharp (see above) and the vertical amplitude spectrum per band (RMS, 8-bit code units)"""
    tw, sh, pw = [], [], None
    for i in range(0, c.num_frames, step):
        y = np.asarray(c.get_frame(i)[0], dtype=np.float64) / 256.0
        top, bot = y[0::2], y[1::2]
        tw.append(np.abs(bot[:-1] - 0.5 * (top[:-1] + top[1:])).mean())
        sh.append(np.abs(y[2:] - 2 * y[1:-1] + y[:-2]).mean())
        z = (y - y.mean(axis=0)) * np.hanning(y.shape[0])[:, None]
        p = (np.abs(np.fft.rfft(z, axis=0)) ** 2).mean(axis=1)
        pw = p if pw is None else pw + p
    f = np.fft.rfftfreq(c.height)
    bands = [float(np.sqrt(pw[(f >= lo) & (f < hi if hi < 0.5 else f <= hi)].sum() / len(tw))) for lo, hi in BANDS]
    return float(np.mean(tw)), float(np.mean(sh)), len(tw), bands


def render(c, name, start, n):
    c = core.resize.Point(c[start:start + n], format=vs.YUV422P10)
    c = core.std.SetFieldBased(c, 2)
    os.makedirs(OUT, exist_ok=True)
    out = os.path.join(OUT, name + '.mov')
    # the same tags on input and output: tags on the output only make ffmpeg convert the matrix (colour shift)
    tags = ['-color_primaries', 'bt709', '-color_trc', 'bt709', '-colorspace', 'bt709', '-color_range', 'tv']
    cmd = [FFMPEG, '-nostdin', '-v', 'error', '-y'] + tags + ['-f', 'yuv4mpegpipe', '-i', '-', '-c:v', 'prores_ks',
           '-profile:v', '3', '-flags', '+ildct+ilme', '-top', '1', '-field_order', 'tt'] + tags + [out]
    p = subprocess.Popen(cmd, stdin=subprocess.PIPE, creationflags=NOWIN)
    c.output(p.stdin, y4m=True)
    p.stdin.close()
    p.wait()
    # the encoder leaves the container's field order at "tb"; a stream copy sets it to top field first
    tmp = out[:-4] + '_tmp.mov'
    os.replace(out, tmp)
    subprocess.run([FFMPEG, '-nostdin', '-v', 'error', '-y', '-i', tmp, '-c', 'copy', '-field_order', 'tt', out],
                   check=True, creationflags=NOWIN)
    os.remove(tmp)
    return out


def main():
    a = sys.argv[1:]
    clip = a[0]
    nrender = int(a[a.index('--render') + 1]) if '--render' in a else 0
    start = int(a[a.index('--start') + 1]) if '--start' in a else 0
    pts = chart_sweep()
    for p in pts:
        print(f"fc={p['fc']}  G4 ratio={p['ratio']:.4f}  h50={p['h50_pct']}  v50={p['v50_pct']}  {p['result']}")
    src = source(clip)
    variants = []
    for t in TARGETS:
        best = min((p for p in pts if p['fc'] is not None), key=lambda p: abs(p['ratio'] - t))
        variants.append(dict(best, target=t))
    variants.append(dict(pts[-1], target=None))
    base = None
    for v in variants:
        f = vfilter(src, taps(v['fc']))
        tw, sh, n, bands = measure(f)
        v.update(twitter=tw, sharp=sh, bands=bands, frames_measured=n, taps=taps(v['fc']))
        name = 'k%03d' % round(v['ratio'] * 100) if v['fc'] is not None else 'nofilter'
        v['name'] = name
        if nrender:
            v['clip'] = render(f, name, start, nrender)
    nf = variants[-1]
    for v in variants:
        v['twitter_pct_of_unfiltered'] = 100 * v['twitter'] / nf['twitter']
        v['sharp_pct_of_unfiltered'] = 100 * v['sharp'] / nf['sharp']
        v['bands_pct_of_unfiltered'] = [100 * a / b for a, b in zip(v['bands'], nf['bands'])]
        print(f"{v['name']:9s} fc={v['fc']}  ratio={v['ratio']:.3f}  twitter={v['twitter']:.3f} "
              f"({v['twitter_pct_of_unfiltered']:.1f} %)  bands % = " +
              " ".join(f"{x:5.1f}" for x in v['bands_pct_of_unfiltered']))
    os.makedirs(OUT, exist_ok=True)
    json.dump({'clip': os.path.basename(clip), 'bands_cycles_per_line': BANDS, 'chart_sweep': pts,
               'variants': variants},
              open(os.path.join(OUT, 'sweep.json'), 'w'), indent=1)


if __name__ == '__main__':
    main()
