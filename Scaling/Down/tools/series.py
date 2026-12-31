"""LanczosResize at every window length (taps), UHD -> HD, measured like the candidates, to show where each candidate
sits among stock resizers of its length. Rendered output only: sines at 0.5 / 0.7 / 0.9 of the HD limit (measure.py),
circular and hyperbolic zone plate by band (zoneplate.py), hard edge at 16 positions (ScalerChart edges, sa_run.py).
Writes series.json.   usage: python -I series.py"""
import json, os, sys
HERE = os.path.dirname(os.path.abspath(__file__)).replace('\\', '/'); sys.path.insert(0, HERE)
import measure as M, zoneplate as Z, sa_run as S
from recipes import same, call
M.TMP = 'series_m'; Z.E.TMP = 'series_z'
TAPS = (3, 4, 5, 6, 7, 8, 9, 10, 12, 14, 16, 20)
def one(i, t):
    """t: recipe templates (h / v / full). Detail across and down, moire by band, edge on the pixel values and between them."""
    at = M.resp_at(t['h'], t['v'])
    zp = {k: Z.measure(Z.E.render(k, call(t['full']), Z.E.NF), *Z.freq_maps(k), False, k) for k in ('zone', 'hyper')}
    rep = S.run('edges', 200 + i, '', t['full'], False)
    ed = {r['id']: r.get('values', {}) for r in rep['rows'] if r['id'] in ('E1', 'E2')}
    return {'at': at, 'zone': zp['zone'], 'hyper': zp['hyper'], 'E1': ed['E1'], 'E2': ed['E2']}
if __name__ == '__main__':
    out = {}
    for i, taps in enumerate(TAPS):
        e = one(i, same(f'LanczosResize({{W}}, {{H}}, taps={taps})')); e['taps'] = taps; e['len'] = 4 * taps     # UHD pixels per HD pixel and axis at 2:1
        out[f'LanczosResize taps={taps}'] = e
        print(f"taps {taps:2d}  detail 0.9 {e['at']['h'][2]:.3f}  moire across {e['zone']['b10']} / {e['zone']['b11']} / {e['zone']['b15']}  down {e['hyper']['b10']} / {e['hyper']['b11']} / {e['hyper']['b15']}"
              f"  edge {e['E1']['H_over'][1]:.1f} % ring {e['E1']['H_ring'][1]:.1f} % reach {e['E1']['H_reach_px'][1]:.1f} px", flush=True)
        json.dump(out, open(f'{HERE}/series.json', 'w'), indent=1)
