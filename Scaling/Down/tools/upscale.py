"""The halo after the next scaler. The HD result is scaled up 2x again by real resizers, as a UHD TV or a player does,
and a hard edge is measured on the UHD pixels: first overshoot, ringing after it (both in % of the step) and how far
the error stays above 1 % (HD pixels; also above 2 % and 0.5 %), worst of 16 edge positions inside one HD pixel, across and down. 'none' is the
HD picture itself (pixel values); the ideal (sinc) reconstruction comes from ScalerAnalyze (sa_run.py edges, row E2).
Writes upscale.json.   usage: python -I upscale.py"""
import json, os, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)).replace('\\', '/'); sys.path.insert(0, HERE)
import measure as M
from recipes import PROG, call
M.TMP = 'upscale_m'
CAND = ['balanced, centre grid', 'balanced, top-left grid', 'LanczosResize taps=9', 'LanczosResize taps=20', 'Spline36Resize']
UPS = {'none': None, 'bilinear': 'BilinearResize(3840, 2160)', 'bicubic': 'BicubicResize(3840, 2160, b=0, c=0.5)',
       'spline36': 'Spline36Resize(3840, 2160)', 'lanczos3': 'LanczosResize(3840, 2160)', 'lanczos4': 'Lanczos4Resize(3840, 2160)'}
# edge at UHD position 1900 + b / 8 (b = block of 64 lines): 16 positions over one HD pixel; a pixel the edge cuts gets the covered share
HEDGE = 'sx 1 + 1900 sy 64 / trunc 8 / + - 0 1 clip 600 * 200 + 64 *'
VEDGE = 'sy 1 + 800 sx 64 / trunc 8 / + - 0 1 clip 600 * 200 + 64 *'
def side(x, err):
    """x ascending away from the edge, err > 0 = beyond the level: height of the first lobe and of everything after it"""
    pos = err > 1e-6; i = int(np.argmax(pos)) if pos.any() else len(err)
    rest = err[i:] <= 0; j = i + (int(np.argmax(rest)) if rest.any() else len(err) - i)
    return (float(err[i:j].max()) if j > i else 0.0), (float(np.abs(err[j:]).max()) if j < len(err) else 0.0)
def metrics(x, v):
    """x: HD pixels from the edge, v: 0 = dark, 1 = bright"""
    i = np.where((v[:-1] < 0.5) & (v[1:] >= 0.5))[0]; i = i[np.argmin(np.abs(x[i]))]
    x = x - (x[i] + (0.5 - v[i]) / (v[i + 1] - v[i]) * (x[i + 1] - x[i]))           # from the 50 % point of this output
    b, d = x > 0, x < 0
    ob, rb = side(x[b], v[b] - 1); od, rd = side(-x[d][::-1], -v[d][::-1])
    err = np.where(b, np.abs(v - 1), np.abs(v)); far = np.abs(x) > 0.75
    reach = [float(np.abs(x[far & (err > t)]).max()) if (far & (err > t)).any() else 0.0 for t in (0.01, 0.02, 0.005)]      # the limit decides the number
    return 100 * max(ob, od), 100 * max(rb, rd), reach[0], reach[1], reach[2]
def one(t, up):
    out = {}
    for ax, pat, e0, tmpl in (('H', HEDGE, 1900, t['h']), ('V', VEDGE, 800, t['v'])):
        c = call(tmpl) + ('.' + up if up else '')
        w, h = ((3840 if up else 1920), 2160) if ax == 'H' else (3840, (2160 if up else 1080))
        a = M.run(pat, c, w, h) / 64
        if ax == 'V': a = a.T
        res = []
        for b in range(16):
            prof = (np.median(a[64 * b + 16:64 * b + 48], 0) - 200) / 600; e = e0 + b / 8
            n = np.arange(len(prof)); x = (n + 0.5 - e) / 2 if up else (2 * n + 1 - e) / 2
            k = np.abs(x) < 40; res.append(metrics(x[k], prof[k]))
        r = np.array(res); out[ax] = {'over': [float(r[:, 0].min()), float(r[:, 0].max())], 'ring': [float(r[:, 1].min()), float(r[:, 1].max())],
                                      'reach': [float(r[:, 2].min()), float(r[:, 2].max())], 'reach_2pct': float(r[:, 3].max()), 'reach_05pct': float(r[:, 4].max())}
    return out
if __name__ == '__main__':
    out = {}
    for n in CAND:
        out[n] = {}
        for u, up in UPS.items():
            out[n][u] = one(PROG[n], up); w = lambda k: max(out[n][u][a][k][1] for a in 'HV')
            print(f'{n:26s} {u:9s} overshoot {w("over"):5.2f} %  ringing {w("ring"):5.2f} %  reach {w("reach"):5.2f} px   (across {out[n][u]["H"]["over"][1]:.2f} / {out[n][u]["H"]["ring"][1]:.2f} / {out[n][u]["H"]["reach"][1]:.2f})', flush=True)
        json.dump(out, open(f'{HERE}/upscale.json', 'w'), indent=1)
