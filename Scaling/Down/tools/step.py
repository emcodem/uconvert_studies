"""Hard-edge step response of every recipe, UHD -> HD, both edge phases merged (0.5 HD px resolution). Writes step.json.
usage: python -I step.py"""
import json, os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from recipes import PROG, INTER, call
from measure import run, HERE
def curve(a, e_of_block, idx):
    """a: rendered lines along the axis (rows = blocks); returns x (HD px from the 50 % point), y (0 = dark, 1 = bright)."""
    xs, ys = [], []
    for b in (0, 1):
        prof = (np.median(a[b], 0) - 200) / 600
        e = e_of_block(b)
        n = np.arange(len(prof))
        xs.append((2 * n - e) / 2.0 + 0.5); ys.append(prof)       # pixel n covers UHD 2n..2n+1, edge between e-1 and e
    x = np.concatenate(xs); y = np.concatenate(ys); o = np.argsort(x); x, y = x[o], y[o]
    keep = np.abs(x) < 12; x, y = x[keep], y[keep]
    i = np.where((y[:-1] < 0.5) & (y[1:] >= 0.5))[0]
    i = i[np.argmin(np.abs(x[i]))]; x50 = x[i] + (0.5 - y[i]) / (y[i + 1] - y[i]) * (x[i + 1] - x[i])
    x = x - x50; keep = np.abs(x) <= 8
    return [round(float(v), 3) for v in x[keep]], [round(float(v), 4) for v in y[keep]]
out = {'prog': {}, 'inter': {}}
if len(sys.argv) > 1 and os.path.exists(f'{HERE}/step.json'):              # filtered run: keep the other recipes
    out = json.load(open(f'{HERE}/step.json'))
for grp, R in (('prog', PROG), ('inter', INTER)):
    for name, t in R.items():
        if len(sys.argv) > 1 and not any(s in name for s in sys.argv[1:]): continue
        h = run('sx 1900 sy 64 / trunc + > 800 200 ? 64 *', call(t['h']), 1920, 2160) / 64
        v = run('sy 800 sx 64 / trunc + > 800 200 ? 64 *', call(t['v']), 3840, 1080) / 64
        ha = [h[64 * b + 16:64 * b + 48, 900:1000] for b in (0, 1)]
        va = [v[350:450, 64 * b + 16:64 * b + 48].T for b in (0, 1)]
        hx, hy = curve(ha, lambda b: 1900 + b - 1800, None)
        vx, vy = curve(va, lambda b: 800 + b - 700, None)
        out[grp][name] = {'h': [hx, hy], 'v': [vx, vy]}
        print(grp, name, f'H over {100 * (max(hy) - 1):.1f} under {-100 * min(hy):.1f} | V over {100 * (max(vy) - 1):.1f} under {-100 * min(vy):.1f}', flush=True)
out = {g: {n: out[g][n] for n in R if n in out[g]} for g, R in (('prog', PROG), ('inter', INTER))}
json.dump(out, open(f'{HERE}/step.json', 'w'))
