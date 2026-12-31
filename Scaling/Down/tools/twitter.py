"""Line twitter of the interlaced recipes, UHD -> 1080i. Writes twitter.json.
1. From results.json (woven-frame vertical response): detail between the field limit and the frame limit is what
   one field cannot hold; on an interlaced display it shows as 25 Hz twitter. fine = max response 0.55-0.75 of the
   frame Nyquist limit (small detail shimmers), coarse = max 0.75-1.0 (aliases to large structures: area flicker).
2. Thin horizontal line (white on black, thickness 1 / 2 / 4 / 8 UHD rows = 1/2, 1, 2, 4 HD lines) at 8 vertical
   phases (UHD row steps = 1/2 HD line): brightness of the line in field 1 vs field 2 -> 25 Hz flicker depth
   |s1 - s2| / (s1 + s2) in %, mean and worst over the phases (0 = steady, 100 = the line is only in one field), and
   the jump of the line's centre between the two fields in frame lines (0 = the line stays put, 1 = it hops one
   line up and down 25 times a second).
usage: python -I twitter.py"""
import json, os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from recipes import INTER, call
from measure import run, HERE
R = json.load(open(os.path.join(HERE, 'results.json'))); U = np.array(R['u'])
THICK = (1, 2, 4)
def line_twitter(tv, t):
    expr = f'sy 800 sx 64 / trunc 8 % + >= sy 800 sx 64 / trunc 8 % + {t} + < and 800 200 ? 64 *'
    a = run(expr, call(tv), 3840, 1080) / 64
    d = []
    for b in range(56):
        col = np.median(a[:, 64 * b + 16:64 * b + 48], 1) - 200
        c = (800 + b % 8) // 2; seg = np.clip(col[c - 8:c + 10], 0, None)   # c even: keep field parity; ringing below black ignored
        f0, f1 = seg[0::2], seg[1::2]; s0, s1 = f0.sum(), f1.sum()
        y = np.arange(len(seg)); c0, c1 = (y[0::2] * f0).sum() / s0, (y[1::2] * f1).sum() / s1   # frame-line units
        d.append((100 * abs(s0 - s1) / max(s0 + s1, 1e-9), abs(c0 - c1)))
    d = np.array(d)
    return [round(float(d[:, 0].mean()), 1), round(float(d[:, 0].max()), 1), round(float(d[:, 1].mean()), 2), round(float(d[:, 1].max()), 2)]
if __name__ == '__main__':
    out = {}
    for n, t in INTER.items():
        v = np.array(R['inter'][n]['v'])
        e = {'fine': round(float(v[(U > 0.55) & (U < 0.75)].max()), 2), 'coarse': round(float(v[(U > 0.75) & (U < 1)].max()), 2)}
        e['lines'] = {str(th): line_twitter(t['v'], th) for th in THICK}
        out[n] = e
        print(f"{n:48s} fine {e['fine']:.2f} coarse {e['coarse']:.2f} lines " + '  '.join(f"{k}: {v[1]}% {v[3]}ln" for k, v in e['lines'].items()), flush=True)
    json.dump(out, open(os.path.join(HERE, 'twitter.json'), 'w'))
