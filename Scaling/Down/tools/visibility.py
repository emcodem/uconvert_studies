"""How visible is each fault? A first-order estimate that puts moire, lost detail and edge ripple into one unit:
multiples of the eye's detection threshold (1 = just detectable under ideal conditions, 2-3 = visible if you look for
it, above 10 = obvious).

Model: the HD picture on a display with gamma 2.4 (white 100 cd/m2, black 0.5 cd/m2 with room light), either an HD
panel that shows every HD pixel as a square, or a UHD panel behind a 2x Lanczos3 upscaler. The luminance pattern is
weighted with Barten's contrast sensitivity function of the eye (P. G. J. Barten, Contrast Sensitivity of the Human
Eye and its Effects on Image Quality, 1999) and the peak is taken. Not modelled: masking by edges or texture next to
the fault, motion, colour, noise. All of these make faults harder to see, so the numbers are upper bounds.

Input: the measured response of each filter (results.json) and its measured ringing (sa_results.json, edges).
A stripe pattern of contrast a at u times the HD limit leaves the scaler as stripes of contrast a * response(u), at u
for u <= 1 and folded to 2 - u for u > 1 (moire).
Writes visibility.json.   usage: python -I visibility.py"""
import json, os
import numpy as np
from scipy.interpolate import PchipInterpolator
HERE = os.path.dirname(os.path.abspath(__file__)).replace('\\', '/')
SUB, N = 8, 2048                                     # fine samples per HD pixel; HD pixels in the (periodic) test line
SWING = 0.10                                         # stripes: peak to peak, share of the full range, around mid-grey
DIST = [(1.0, '3.2'), (1.94, '1.6')]                 # arc minutes per HD pixel, picture heights (HD limit 30 / 15.5 cycles per degree)

def barten(u, L=100.0, X0=12.0):
    """contrast sensitivity (1 / threshold contrast) at u cycles per degree, luminance L cd/m2, field X0 degrees"""
    u = np.maximum(np.asarray(u, float), 1e-6)
    k, T, eta, s0, Cab, Xmax, Nmax, Phi0, u0, p = 3.0, 0.1, 0.03, 0.5, 0.08, 12.0, 15.0, 3e-8, 7.0, 1.2e6
    d = 5 - 3 * np.tanh(0.4 * np.log10(L * X0 ** 2 / 40 ** 2)); sig = np.sqrt(s0 ** 2 + (Cab * d) ** 2) / 60.0
    Mopt = np.exp(-2 * np.pi ** 2 * sig ** 2 * u ** 2); E = np.pi * d ** 2 / 4 * L * (1 - (d / 9.7) ** 2 + (d / 12.4) ** 4)
    return Mopt / k / np.sqrt(2 / T * (1 / X0 ** 2 + 1 / Xmax ** 2 + u ** 2 / Nmax ** 2) * (1 / (eta * p * E) + Phi0 / (1 - np.exp(-(u / u0) ** 2))))
def lum(v): return 100.0 * np.clip(v, 0, 1.09) ** 2.4 + 0.5
def lanczos3(x):
    x = np.abs(x); return np.where(x < 3, np.sinc(x) * np.sinc(x / 3), 0.0)
def shown(y, tv):
    """HD pixel values -> what the screen shows, SUB samples per HD pixel"""
    if not tv: return np.repeat(y, SUB)
    n = len(y); pos = (np.arange(2 * n) + 0.5) / 2 - 0.5; j = (np.floor(pos - 3).astype(int) + 1)[:, None] + np.arange(6)[None, :]
    w = lanczos3(j - pos[:, None]); return np.repeat((w / w.sum(1, keepdims=True) * y[j % n]).sum(1), SUB // 2)
def seen(y, arcmin, tv, band=None):
    """peak of the contrast pattern after the eye's sensitivity, in thresholds; band = (lo, hi) in cycles per degree"""
    L = lum(shown(y, tv)); m = float(L.mean()); f = np.fft.rfftfreq(len(L), arcmin / SUB / 60.0); S = barten(f, L=m); S[0] = 0.0
    if band: S = S * ((f >= band[0]) & (f < band[1]))
    return float(np.abs(np.fft.irfft(np.fft.rfft(L / m - 1) * S, len(L))).max())
def stripes(f, a):
    """HD pixels of stripes at f times the HD limit (f <= 1), amplitude a around mid-grey; f moved to the nearest periodic value"""
    f = 2 * round(f / 2 * N) / N; return f, 0.5 + a * np.cos(2 * np.pi * (f / 2) * (np.arange(N) + 0.5))

def moire(gain, lo, hi, arcmin, tv, a):
    """strongest false pattern from stripes between lo and hi times the limit; gain(u) = response of the filter"""
    return max(seen(stripes(2 - u, a * gain(u))[1], arcmin, tv) for u in np.arange(lo + 0.01, hi, 0.02))
def near_limit(g, f, arcmin, tv, a):
    """stripes at f times the limit kept with gain g: how visible the stripes themselves are, and the false coarse
    pattern (beat between the stripes and the pixel grid, made visible by the display's gamma)"""
    f, y = stripes(f, a * g); fn = 30.0 / arcmin
    return seen(y, arcmin, tv, (0.75 * f * fn, 1.25 * f * fn)), seen(y, arcmin, tv, (0.0, 0.5 * f * fn))
def ripple(ring_pct, arcmin):
    """ringing after the first overshoot at a full black-to-white edge, on the white side, as if it were a plain
    stripe pattern at the HD limit (it is a few fading stripes next to an edge, so this is an upper bound)"""
    d = ring_pct / 100.0; c = (lum(1 + d) - lum(1 - d)) / (lum(1 + d) + lum(1 - d))
    return float(c * barten(30.0 / arcmin, L=lum(1.0)))

if __name__ == '__main__':
    R = json.load(open(f'{HERE}/results.json')); SA = json.load(open(f'{HERE}/sa_results.json'))['edges']; U = np.array(R['u'])
    def filt(name, ax):
        e = R['prog'][name]; c = np.array(e['h' if ax == 'H' else 'v']); ring = SA[name]['rows']['E1']['values'][ax + '_ring'][1]
        return (lambda u, f=PchipInterpolator(U, c): float(f(u))), e['at']['h' if ax == 'H' else 'v'][R['at_u'].index(0.9)], ring     # smooth curve through the 40 measured points
    F = [('Spline36Resize', 'Spline36Resize', 'H'), ('balanced, across', 'balanced, centre grid', 'H'), ('balanced, down', 'balanced, centre grid', 'V'),
         ('LanczosResize taps=9', 'LanczosResize taps=9', 'H'), ('LanczosResize taps=20', 'LanczosResize taps=20', 'H')]
    a = SWING / 2; out = {'swing': SWING, 'dist': [d for _, d in DIST], 'filters': {}, 'ideal': {}, 'threshold_pct': {}}
    for tv in (False, True):
        k = 'tv' if tv else 'panel'
        out['ideal'][k] = {'keep9': [near_limit(1.0, 0.9, am, tv, a)[0] for am, _ in DIST], 'beat9': [near_limit(1.0, 0.9, am, tv, a)[1] for am, _ in DIST],
                           'beat9_full': [near_limit(1.0, 0.9, am, tv, 0.45)[1] for am, _ in DIST]}
    for am, d in DIST:
        out['threshold_pct'][d] = {str(f): 100 / float(barten(f * 30.0 / am)) for f in (0.1, 0.2, 0.5, 0.9, 1.0)}     # contrast needed at f times the HD limit
    for label, name, ax in F:
        gain, g9, ring = filt(name, ax); e = {'g9': g9, 'ring': ring}
        for tv in (False, True):
            r = {'m10': [], 'm11': [], 'm15': [], 'keep9': [], 'beat9': [], 'm11_full': [], 'beat9_full': []}
            for am, _ in DIST:
                r['m10'].append(moire(gain, 1.0, 1.1, am, tv, a)); r['m11'].append(moire(gain, 1.1, 1.5, am, tv, a)); r['m15'].append(moire(gain, 1.5, 2.0, am, tv, a))
                k9, b9 = near_limit(g9, 0.9, am, tv, a); r['keep9'].append(k9); r['beat9'].append(b9)
                r['m11_full'].append(moire(gain, 1.1, 1.5, am, tv, 0.45)); r['beat9_full'].append(near_limit(g9, 0.9, am, tv, 0.45)[1])
            e['tv' if tv else 'panel'] = r
        e['ripple'] = [ripple(ring, am) for am, _ in DIST]
        out['filters'][label] = e; p = e['panel']
        print(f"{label:22s} moire 1.1-1.5x {p['m11'][0]:5.2f} / {p['m11'][1]:5.1f}   1.0-1.1x {p['m10'][0]:5.2f} / {p['m10'][1]:5.1f}   1.5-2x {p['m15'][0]:5.2f} / {p['m15'][1]:5.2f}"
              f"   stripes at 0.9 (gain {g9:.3f}) {p['keep9'][0]:5.2f} / {p['keep9'][1]:5.1f}   beat {p['beat9'][0]:5.2f} / {p['beat9'][1]:5.2f}   ripple {e['ripple'][0]:5.2f} / {e['ripple'][1]:5.1f}"
              f"   | TV: {e['tv']['m11'][0]:.2f} {e['tv']['m10'][0]:.2f} {e['tv']['beat9'][0]:.2f}   | full contrast: moire {p['m11_full'][0]:.0f}, beat {p['beat9_full'][0]:.0f}", flush=True)
    print('ideal (all kept): stripes at 0.9', out['ideal']['panel']['keep9'], 'beat', out['ideal']['panel']['beat9'], '| thresholds %', out['threshold_pct'])
    json.dump(out, open(f'{HERE}/visibility.json', 'w'), indent=1)
