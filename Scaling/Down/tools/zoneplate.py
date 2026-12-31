"""Moire on moving zone plates (testpat.py zone / hyper, UHD 50 frames, start phase cycling), every recipe -> 1080.
The source frequency is known at every pixel, so the output can be split by what an ideal scaler would do:
  pass   = amplitude kept where both axes are below 0.5 of the 1080 limit (should be ~100 %)
  alias  = amplitude left where either axis is above 1.1x the 1080 limit (ideal 0; this is the moire)
  alias2 = the same for 1.5 ... 2x (far aliasing: coarse moire patterns)
  twit   = interlaced only: amplitude where vertical is 0.55 ... 1.0x the frame limit and horizontal below 0.5
           (detail one field cannot carry -> line twitter)
  b10 / b11 / b15 / in = what is left by band of the axis the plate tests (circular: across, up to 1.74x; hyperbolic:
           down, up to 2x): 1.0-1.1x, 1.1-1.5x, 1.5-2x, and everything from 1.1x on. The other axis stays below the limit,
           and IN output pixels at the picture border are left out, so that no filter's window is cut by the border
           (the keys above leave out 8, which a long filter reaches across)
All as rms amplitude in % of the source amplitude, mean over the output frames. Writes zoneplate.json.
usage: python -I zoneplate.py [recipe-substring]"""
import json, os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ebu3384 as E
from recipes import PROG, INTER, call
HERE = E.HERE
E.SRCF['zone'] = f'{HERE}/testpat/zone_2160.mkv'; E.SRCF['hyper'] = f'{HERE}/testpat/hyper_2160.mkv'
E.UHD = E.UHD + ('zone', 'hyper')
A = 438.0 / np.sqrt(2)                                   # rms of the source sinusoid (peaks 64 .. 940)
E.NF = 2                                                  # 2 source frames = 1 interlaced output frame; enough for the amplitudes

def freq_maps(kind, W=3840, H=2160):
    """|fx|, |fy| in units of the 1080 limit at every OUTPUT pixel centre (testpat.py formulas)."""
    yy, xx = np.mgrid[0:1080, 0:1920].astype(float)
    x = (xx + 0.5) * 2 - W / 2; y = (yy + 0.5) * 2 - H / 2           # UHD coordinates from the centre
    if kind == 'zone':
        a = 0.5 / (2 * np.hypot(W / 2, H / 2)); fx, fy = 2 * a * np.abs(x), 2 * a * np.abs(y)
    else:
        k = 0.5 / (max(W, H) / 2); fx, fy = k * np.abs(y), k * np.abs(x)
    return 4 * fx, 4 * fy                                # cycles per UHD px -> fraction of the 1080 limit

IN = 24                                                   # LanczosResize taps=20 reaches 20 output pixels
BANDS = (('b10', 1.0, 1.1), ('b11', 1.1, 1.5), ('b15', 1.5, 2.0), ('in', 1.1, 9.0))
def measure(frames, ux, uy, inter, kind=None):
    m = {'pass': (ux < 0.5) & (uy < 0.5), 'alias': (ux > 1.1) | (uy > 1.1),
         'alias2': ((ux > 1.5) & (ux < 2)) | ((uy > 1.5) & (uy < 2))}
    if inter: m['twit'] = (uy > 0.55) & (uy < 1.0) & (ux < 0.5)
    # rms over a 9x9 neighbourhood would mix regions; plain rms of (out - mean grey) inside each region is enough
    # because the source has the same amplitude everywhere
    out = {}
    for k, msk in m.items():
        msk = msk.copy(); msk[:8] = msk[-8:] = False; msk[:, :8] = msk[:, -8:] = False   # frame-border effects
        out[k] = round(float(np.mean([np.sqrt(np.mean((f[msk] - 502.0) ** 2)) for f in frames]) / A * 100), 2)
    if kind:
        ua, ub = (ux, uy) if kind == 'zone' else (uy, ux)
        for k, lo, hi in BANDS:
            msk = (ua > lo) & (ua <= hi) & (ub <= 1.0); msk[:IN] = msk[-IN:] = False; msk[:, :IN] = msk[:, -IN:] = False
            out[k] = round(float(np.mean([np.sqrt(np.mean((f[msk] - 502.0) ** 2)) for f in frames]) / A * 100), 2)
    return out

if __name__ == '__main__':
    flt = sys.argv[1] if len(sys.argv) > 1 else ''
    recs = [(n, t['full'], False) for n, t in PROG.items()] + [(n, t['full'], True) for n, t in INTER.items()]
    path = os.path.join(HERE, 'zoneplate.json')
    res = json.load(open(path)) if os.path.exists(path) and flt else {}
    os.makedirs(os.path.join(HERE, 'testpat', 'out'), exist_ok=True)
    for kind in ('zone', 'hyper'):
        ux, uy = freq_maps(kind)
        for n, t, inter in recs:
            if flt and flt not in n: continue
            a = E.render(kind, call(t), E.NF // 2 if inter else E.NF)
            r = measure(a, ux, uy, inter, kind); r['inter'] = inter
            res.setdefault(n, {})[kind] = r
            np.save(os.path.join(HERE, 'testpat', 'out', f'{kind}_{list(res).index(n):02d}.npy'), a[0].astype(np.float32))
            print(f'{kind:5s} {n:48s} {r}', flush=True)
            json.dump(res, open(path, 'w'))
