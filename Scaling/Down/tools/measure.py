"""Frequency response, aliasing, edge ringing and line flicker for every recipe, UHD -> HD. Writes results.json.
usage: python -I measure.py"""
import json, os, subprocess
import numpy as np
import sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from recipes import DLL, FMTC, AR, PROG, INTER, call
HERE = os.path.dirname(os.path.abspath(__file__)).replace('\\', '/')
MID, AMP = 32768.0, 16384.0
U = [0.025 + 0.05 * k for k in range(40)]            # frequency / output Nyquist; never exactly 0.5, 1, 2
TMP = 'm'                                            # name of the temporary script; another one lets two scripts run side by side
def run(src_expr, c, w, h):
    os.makedirs(f'{HERE}/avs', exist_ok=True); p = f'{HERE}/avs/{TMP}.avs'
    open(p, 'w').write(f'LoadPlugin("{DLL}")\nLoadPlugin("{FMTC}")\nImport("{AR}")\nBlankClip(length=2, width=3840, height=2160, pixel_type="YUV444P16", fps=50)'
                       f'.Expr("{src_expr}", "32768", "32768").{c}.ConvertToY()\n')
    o = subprocess.run(['ffmpeg', '-v', 'error', '-i', p, '-frames:v', '1', '-f', 'rawvideo', '-pix_fmt', 'gray16le', '-'],
                       capture_output=True, creationflags=0x08000000)
    if o.returncode: raise SystemExit(c + '\n' + o.stderr.decode()[:600])
    return np.frombuffer(o.stdout, '<u2').reshape(h, w).astype(float)
def fold(x): return abs(x - round(x))
def amp(y, g):
    n = np.arange(len(y)); A = np.stack([np.cos(2*np.pi*g*n), np.sin(2*np.pi*g*n), np.ones_like(n, dtype=float)], 1)
    a, b, _ = np.linalg.lstsq(A, y, rcond=None)[0]; return float(np.hypot(a, b) / AMP)
# sine patterns: block k (48 rows / 96 columns) carries u = U[k]; nu = u / 4 cycles per UHD pixel
HPAT = ' '.join(['sy 48 / trunc 0.0125 * 0.00625 + sx 0.5 + * 6.283185307 * cos', str(AMP), '*', str(MID), '+'])
VPAT = ' '.join(['sx 96 / trunc 0.0125 * 0.00625 + sy 0.5 + * 6.283185307 * cos', str(AMP), '*', str(MID), '+'])
def resp_h(t):
    a = run(HPAT, call(t), 1920, 2160); r = []
    for k, u in enumerate(U):
        r.append(amp(a[48*k + 24, 160:1760], fold(u / 2)))
    return r
def resp_v(t, inter):
    a = run(VPAT, call(t), 3840, 1080); frame, field = [], []
    for k, u in enumerate(U):
        col = a[:, 96*k + 48]
        frame.append(amp(col[90:990], fold(u / 2)))
        if inter: field.append(max(amp(col[p::2][45:495], fold(u)) for p in (0, 1)))
    return frame, field
AT = [0.5, 0.7, 0.9]                                 # the frequencies the text quotes, measured exactly (the 40 above only pass near them)
HPAT_AT = ' '.join(['sy 48 / trunc 0.05 * 0.125 + sx 0.5 + * 6.283185307 * cos', str(AMP), '*', str(MID), '+'])
VPAT_AT = ' '.join(['sx 96 / trunc 0.05 * 0.125 + sy 0.5 + * 6.283185307 * cos', str(AMP), '*', str(MID), '+'])
def resp_at(th, tv):
    """block k carries u = 0.5 + 0.2 k (0.125 + 0.05 k cycles per UHD pixel); woven frame for interlaced recipes"""
    a = run(HPAT_AT, call(th), 1920, 2160); b = run(VPAT_AT, call(tv), 3840, 1080)
    return {'h': [amp(a[48*k + 24, 160:1760], fold(u / 2)) for k, u in enumerate(AT)],
            'v': [amp(b[90:990, 96*k + 48], fold(u / 2)) for k, u in enumerate(AT)]}
def over(s): return 100 * max(s.max() - 800, 200 - s.min(), 0) / 600
def edges(th, tv, inter):
    # edge position constant over blocks of 64 pixels (the other axis' filter sees no change), measured mid-block
    h = run('sx 1900 sy 64 / trunc + > 800 200 ? 64 *', call(th), 1920, 2160) / 64
    v = run('sy 800 sx 64 / trunc + > 800 200 ? 64 *', call(tv), 3840, 1080) / 64
    ho = [over(h[y, (1900 + b - 150)//2:(1900 + b + 150)//2]) for b in range(33) for y in range(64*b + 16, 64*b + 48)]
    vo, fl = [], []
    for b in range(60):
        e = 800 + b; lo, hi = (e - 160)//2, (e + 160)//2
        for k in range(64*b + 16, 64*b + 48):
            col = v[:, k]
            if inter:
                f0, f1 = col[0::2][lo//2:hi//2], col[1::2][lo//2:hi//2]
                vo += [over(f0), over(f1)]
                f1i = np.interp(np.arange(len(f0)) * 2.0, np.arange(len(f1)) * 2.0 + 1, f1)
                fl.append(100 * np.abs(f0 - f1i)[2:-2].max() / 600)
            else:
                vo.append(over(col[lo:hi]))
    st = lambda x: [round(float(np.mean(x)), 1), round(float(np.max(x)), 1)]
    return {'h_ring': st(ho), 'v_ring': st(vo), 'flicker': round(float(np.max(fl)), 1) if fl else None}
if __name__ == "__main__":
  res = json.load(open(f'{HERE}/results.json')) if os.path.exists(f'{HERE}/results.json') else {'u': U, 'prog': {}, 'inter': {}}
  for grp, R, inter in (('prog', PROG, False), ('inter', INTER, True)):
      for name, t in R.items():
          if name not in res[grp]:
              hr = resp_h(t['h']); vf, vfl = resp_v(t['v'], inter)
              e = {'h': hr, 'v': vf, 'v_field': vfl}
              e.update(edges(t['h'], t['v'], inter))
              res[grp][name] = e
              print(grp, name, 'done', flush=True)
          if 'at' not in res[grp][name]:
              res[grp][name]['at'] = resp_at(t['h'], t['v'])
              print(grp, name, 'at', [round(x, 4) for x in res[grp][name]['at']['h']], [round(x, 4) for x in res[grp][name]['at']['v']], flush=True)
  res[grp] = {n: res[grp][n] for n in R} if False else res[grp]
  json.dump({'u': res['u'], 'at_u': AT, 'prog': {n: res['prog'][n] for n in PROG}, 'inter': {n: res['inter'][n] for n in INTER}}, open(f'{HERE}/results.json', 'w'))
