"""EBU R 103 (v3.0) signal range of every recipe, UHD -> HD. Writes r103.json.
  edge     a hard step at every edge position: the highest and lowest level next to it, as rendered and after the
           R 103 measurement filter, scaled to a full black-to-white step (0 % -> 100 % of the nominal range).
           Rendered as a 25 % -> 75 % step, because a full-swing step would hit the ends of the 16-bit signal
           (-7.3 % / 109.6 %) and hide how far the filter goes
  picture  park_dancers UHD frame 160 with the UHD news graphic: share of the pixels outside the nominal, preferred
           and total range, for Y and for R, G, B, as rendered and after the R 103 filter; the source the same way
Levels in % of the nominal range (0 % = code 16, 100 % = code 235 in 8 bit).
usage: python -I r103.py [edge|picture]"""
import json, os, subprocess, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from recipes import DLL, FMTC, AR, PROG, INTER, call
HERE = os.path.dirname(os.path.abspath(__file__)).replace('\\', '/')
FF2 = os.environ.get('FFMS2_DLL', 'ffms2.dll')
PARK = os.environ.get('R103_CLIP', '')     # EBU UHD-1 test sequence "park dancers" (2160p50): get it from the EBU yourself
B16, W16 = 4096.0, 60160.0                       # nominal black / white, 16 bit
SPAN = W16 - B16
# R 103 Table 1, in % of the nominal range (the same at every bit depth): preferred 5-246, total 1-254 (8 bit)
PREF = (100 * (5 - 16) / 219, 100 * (246 - 16) / 219)
TOTAL = (100 * (1 - 16) / 219, 100 * (254 - 16) / 219)
NOM_TOL = 100 * 0.5 / 219                        # outside nominal = more than half an 8-bit code beyond 0 / 100 %
HF = np.array([1, 2, 3, 4, 3, 2, 1]) / 16.0      # R 103 measurement filter, horizontal
VF = np.array([1, 2, 1]) / 4.0                   # vertical (inside one field for interlaced)
PLUG = f'LoadPlugin("{FF2}")\nLoadPlugin("{DLL}")\nLoadPlugin("{FMTC}")\nImport("{AR}")\n'


def grab(body, w, h, planes):
    p = f'{HERE}/avs/r103.avs'
    open(p, 'w').write(body)
    o = subprocess.run(['ffmpeg', '-v', 'error', '-i', p, '-frames:v', '1', '-f', 'rawvideo', '-pix_fmt',
                        'gray16le' if planes == 1 else 'yuv444p16le', '-'], capture_output=True, creationflags=0x08000000)
    if o.returncode: raise SystemExit(body[-400:] + '\n' + o.stderr.decode(errors='replace')[:600])
    return np.frombuffer(o.stdout, '<u2').reshape(planes, h, w).astype(np.float32)


def filt(a, k, axis):
    """symmetric FIR along one axis, edge pixels repeated"""
    r = len(k) // 2
    pad = [(0, 0)] * a.ndim; pad[axis] = (r, r)
    p = np.pad(a, pad, mode='edge'); n = a.shape[axis]
    out = np.zeros_like(a)
    for i, c in enumerate(k):
        out += c * np.take(p, np.arange(i, i + n), axis=axis)
    return out


def r103_filter(a, inter):
    """a: (..., rows, columns). Quarter band horizontally, half band vertically (per field for interlaced)."""
    a = filt(a, HF, a.ndim - 1)
    if not inter: return filt(a, VF, a.ndim - 2)
    out = np.empty_like(a)
    for f in (0, 1):
        out[..., f::2, :] = filt(a[..., f::2, :], VF, a.ndim - 2)
    return out


def pct(a): return (a - B16) * (100.0 / SPAN)


# ------------------------------------------------------------------------------------------------ full-swing edge
def edge_run(expr, c, w, h):
    return grab(f'LoadPlugin("{DLL}")\nLoadPlugin("{FMTC}")\nImport("{AR}")\n'
                f'BlankClip(length=2, width=3840, height=2160, pixel_type="YUV444P16", fps=50)'
                f'.Expr("{expr}", "32768", "32768").{c}.ConvertToY()\n', w, h, 1)[0]


def edges(t, inter):
    """edge position constant over blocks of 64 source pixels, one position per block (as measure.py)"""
    lo, hi = B16 + 0.25 * SPAN, B16 + 0.75 * SPAN
    full = lambda a: (a - lo) * (100.0 / (hi - lo))            # the step itself = 0 .. 100 %
    h = full(edge_run(f'sx 1900 sy 64 / trunc + > {hi:.0f} {lo:.0f} ?', call(t['h']), 1920, 2160))
    v = full(edge_run(f'sy 800 sx 64 / trunc + > {hi:.0f} {lo:.0f} ?', call(t['v']), 3840, 1080))
    hf = filt(h, HF, 1)
    if inter:
        vf = np.empty_like(v)
        for f in (0, 1): vf[f::2] = filt(v[f::2], VF, 0)
    else:
        vf = filt(v, VF, 0)
    hs = [(slice(64 * b + 16, 64 * b + 48), slice((1900 + b - 150) // 2, (1900 + b + 150) // 2)) for b in range(33)]
    vs = [(slice((800 + b - 160) // 2, (800 + b + 160) // 2), slice(64 * b + 16, 64 * b + 48)) for b in range(60)]
    def st(a, sl):
        return {'hi': round(float(max(a[s].max() for s in sl)), 2), 'lo': round(float(min(a[s].min() for s in sl)), 2)}
    return {'h': st(h, hs), 'v': st(v, vs), 'h_f': st(hf, hs), 'v_f': st(vf, vs)}


# ------------------------------------------------------------------------------------------------ real picture
GRAPHIC = '''g = BlankClip(length=2, width=1440, height=600, pixel_type="YV24", color=$102040, fps=50)
g = g.Subtitle("BREAKING NEWS", x=40, y=28, size=112, font="Arial Black", text_color=$FFFFFF, halo_color=$102040)
g = g.Subtitle("Kuerbisernte 2026: Rekord im Seewinkel", x=42, y=176, size=68, font="Arial", text_color=$FFFFFF, halo_color=$102040)
g = g.Subtitle("12:45  |  Wien 3 C  |  Graz 5 C  |  Linz 2 C", x=46, y=280, size=48, font="Arial", text_color=$F0D000, halo_color=$102040)
g = g.Subtitle("small print: 1 2 3 4 5 6 7 8 9 0 abcdefghij", x=44, y=360, size=32, font="Verdana", text_color=$FFFFFF, halo_color=$102040)
g = g.Expr("sx 40 >= sx 1400 < & sy 430 >= & sy 570 < & sx 41 >= sx 1399 < & sy 431 >= & sy 569 < & 0 == & 235 x ?", "x", "x")
g = g.Expr("sy 460 >= sy 540 < & sx 80 >= sx 81 < & sx 120 >= sx 122 < & sx 162 >= sx 165 < & sx 206 >= sx 210 < & sx 252 >= sx 257 < & sx 300 >= sx 306 < & | | | | | & 235 x ?", "x", "x")
'''
SRC = (PLUG + f'src = FFVideoSource("{PARK}", threads=1).Trim(160, 161).ConvertToYUV444().ConvertBits(16)\n' + GRAPHIC
       + 'src = Overlay(src, g.ConvertBits(16), x=2203, y=1443)\n')


def rgb709(yuv):
    y = (yuv[0] - B16) / SPAN; cb = (yuv[1] - 32768.0) / 57344.0; cr = (yuv[2] - 32768.0) / 57344.0
    return 100 * np.stack([y + 1.5748 * cr, y - 0.1873 * cb - 0.4681 * cr, y + 1.8556 * cb])


def shares(a):
    """a: (channels, rows, columns) in %. A pixel counts when any channel is out; shares in % of the picture."""
    lo, hi = a.min(0), a.max(0)
    s = lambda m: round(100 * float(m.mean()), 4)
    return {'min': round(float(lo.min()), 2), 'max': round(float(hi.max()), 2),
            'nom_lo': s(lo < -NOM_TOL), 'nom_hi': s(hi > 100 + NOM_TOL),
            'pref_lo': s(lo < PREF[0]), 'pref_hi': s(hi > PREF[1]),
            'tot_lo': s(lo < TOTAL[0]), 'tot_hi': s(hi > TOTAL[1])}


def picture(yuv, inter):
    y = pct(yuv[:1]); rgb = rgb709(yuv)
    return {'y': shares(y), 'rgb': shares(rgb), 'y_f': shares(r103_filter(y, inter)), 'rgb_f': shares(r103_filter(rgb, inter))}


if __name__ == '__main__':
    what = sys.argv[1] if len(sys.argv) > 1 else 'all'
    path = f'{HERE}/r103.json'
    res = json.load(open(path)) if os.path.exists(path) else {}
    res['zones'] = {'preferred': PREF, 'total': TOTAL, 'nominal_tolerance': NOM_TOL}
    save = lambda: json.dump(res, open(path, 'w'), indent=1)
    if what in ('edge', 'all'):
        e = res.setdefault('edge', {'prog': {}, 'inter': {}})
        for grp, R, inter in (('prog', PROG, False), ('inter', INTER, True)):
            for n, t in R.items():
                e[grp][n] = edges(t, inter); save()
                print('edge', grp, n, e[grp][n], flush=True)
    if what in ('picture', 'all'):
        p = res.setdefault('picture', {'prog': {}, 'inter': {}})
        p['source'] = picture(grab(SRC + 'src\n', 3840, 2160, 3), False); save()
        print('picture source', p['source'], flush=True)
        for grp, R, inter in (('prog', PROG, False), ('inter', INTER, True)):
            for n, t in R.items():
                p[grp][n] = picture(grab(SRC + 'src.' + call(t['full']) + '\n', 1920, 1080, 3), inter); save()
                print('picture', grp, n, p[grp][n]['y'], flush=True)
