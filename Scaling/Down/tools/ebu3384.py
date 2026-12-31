"""EBU Tech 3384 test pattern (scaling and interlacing) through every recipe. Writes ebu3384_<src>.json.
Source: the EBU 10-bit 4:2:2 50p pattern file (1080p or 2160p); output always 1920x1080, luma in 10-bit codes.
Measures, in output coordinates (the 2160p layout is the 1080p layout at 2x):
 1. gratings: 6 horizontal + 6 vertical sinusoid gratings (13.5 ... 80.8 % of the SOURCE max frequency, so from
    2160p they land at 27 ... 162 % of the 1080 limit): peak-to-peak per grating in % of the lowest grating
    (the EBU method). Interlaced: on the woven frame.
 2. crosses: thick black / white bar on grey: ringing outside the bar before and after the step (top/bottom for
    the horizontal arm = vertical filter, left/right for the vertical arm = horizontal filter) and overshoot
    inside the bar, in % of the step.
 3. vertical-temporal zone plate: amplitude envelope per field (rolling, 16 field lines) relative to the
    unfiltered source, at 8 temporal-frequency positions (left = still, right = 25 Hz); reports the vertical
    gain at 0.10 / 0.17 / 0.23 cycles per frame line (the plate only reaches ~0.24, half the frame Nyquist)
    at the still end and the 25 Hz end, plus the spread across the 8 positions (0 = no temporal filtering).
usage: python -I ebu3384.py 1080|2160|gen [recipe-substring]   (gen = own pattern from testpat.py chart)"""
import json, os, subprocess, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from recipes import DLL, FMTC, AR, PROG, INTER, call
HERE = os.path.dirname(os.path.abspath(__file__)).replace('\\', '/')
FF2 = os.environ.get('FFMS2_DLL', 'ffms2.dll')
SRCF = {'1080': os.environ.get('EBU3384_1080', ''),    # EBU's own pattern files: download them from EBU yourself
        '2160': os.environ.get('EBU3384_2160', ''),
        'gen': f'{HERE}/testpat/chart_2160.mkv',        # own pattern, testpat.py chart (12 grating bands, plain + double-line crosses)
        'gen1080': f'{HERE}/testpat/chart_1080.mkv'}    # the same chart at 1080p (for 1080p -> 1080i)
UHD = ('2160', 'gen')
import tempfile
CACHE = tempfile.gettempdir().replace('\\', '/')
NF = 8                                    # source frames used (zone plate moves; the rest is still); 8 = 4 interlaced frames, enough

TMP = 'ebu'                                          # name of the temporary script
def render(which, c, n_out, plane='ConvertToY()'):
    p = f'{HERE}/avs/{TMP}.avs'
    open(p, 'w').write(f'LoadPlugin("{FF2}")\nLoadPlugin("{DLL}")\nLoadPlugin("{FMTC}")\nImport("{AR}")\n'
                       f'FFVideoSource("{SRCF[which]}", cachefile="{CACHE}/ebu{which}.ffindex", threads=1).Trim(0, {NF - 1})'
                       f'.ConvertToYUV444().ConvertBits(16){("." + c) if c else ""}.{plane}\n')
    o = subprocess.run(['ffmpeg', '-v', 'error', '-i', p, '-frames:v', str(n_out), '-f', 'rawvideo', '-pix_fmt', 'gray16le', '-'],
                       capture_output=True, creationflags=0x08000000)
    if o.returncode: raise SystemExit(c + '\n' + o.stderr.decode()[:800])
    a = np.frombuffer(o.stdout, '<u2').astype(float) / 64
    return a.reshape(-1, 2160, 3840) if (which in UHD and not c) else a.reshape(-1, 1080, 1920)

def sine_amp(sig, f):
    """amplitude of a sinusoid of known frequency f (cycles per sample) by least squares."""
    n = np.arange(len(sig)); M = np.stack([np.cos(2 * np.pi * f * n), np.sin(2 * np.pi * f * n), np.ones(len(n))], 1)
    c = np.linalg.lstsq(M, sig, rcond=None)[0]; return float(np.hypot(c[0], c[1]))

def gratings(f, n=6, fstep=0.0673):
    """amplitude of each grating band in % of the first band. fstep = band spacing in cycles per output pixel:
    0.0673 for every UHD source and the EBU 1080p file, 0.0337 for our 1080p chart (bands at half the frequency); above the limit the output can only hold the alias,
    so the fit uses the folded frequency (ideal scaler: 0 there). Least-squares sine fit instead of the EBU
    peak-to-peak: p-p of a short window misses the peaks of high frequencies."""
    b = 900 // n; m = 22                                               # band height; margin > reach of long kernels (Lanczos 20)
    h, v = [], []
    for k in range(n):
        fo = fstep * (k + 1); fo = abs(fo - round(fo))
        r0, r1 = 50 + b * k + m, 50 + b * (k + 1) - m
        h.append(np.median([sine_amp(f[r, 1325:1425], fo) for r in range(r0, r1, 3)]))
        v.append(np.median([sine_amp(f[r0:r1, c], fo) for c in range(1525, 1625, 5)]))
    return [round(100 * x / h[0], 1) for x in h], [round(100 * x / v[0], 1) for x in v]

def ring(p, lo, hi, g, b):
    """profile p, bar from index lo to hi (source edges), grey g, bar level b -> before / after / inside in %."""
    s = abs(b - g); sg = np.sign(g - b)                      # +1: grey above the bar (black bar)
    before = max(0.0, (sg * (p[:lo - 2] - g)).max())                    # grey side, pushed away from the bar
    after = max(0.0, (sg * (p[hi + 3:] - g)).max())
    inside = max(0.0, (sg * (b - p[lo + 3:hi - 2])).max())              # bar pushed beyond its level
    return [round(float(100 * x / s), 1) for x in (before, after, inside)]

def crosses(f, soft=False):
    out = {}
    for name, cx, cy in (('black', 225, 225), ('white', 525, 225)):
        g = np.median(f[cy - 100:cy - 60, cx - 110:cx - 70])
        pv = np.median(f[cy - 40:cy + 41, cx - 100:cx - 50], 1)            # horizontal arm, vertical profile
        ph = np.median(f[cy - 100:cy - 50, cx - 40:cx + 41], 0)            # vertical arm, horizontal profile
        b = np.median(pv[40 - 4:40 + 5])
        out[name] = {'V': ring(pv, 40 - 8, 40 + 8, g, b), 'H': ring(ph, 40 - 8, 40 + 8, g, b)}
    return out

def cross50(p, lo, hi):
    """sub-pixel position where profile p crosses halfway between levels lo and hi (first crossing)."""
    m = (lo + hi) / 2; d = p - m
    for i in range(len(d) - 1):
        if d[i] == 0 or d[i] * d[i + 1] < 0: return i + d[i] / (d[i] - d[i + 1])
    return float('nan')

def chroma(fy, fv):
    """red square (x 1000-1250, y 100-350): luma - chroma edge offset in output pixels, horizontal (left edge,
    row 125) and vertical (top edge, column 1125), and Cr overshoot beyond the red / grey levels in % of the step."""
    yl, yh = 512.0, 64 + 876 * 0.2126; cl, ch = 512.0, 960.0
    hy, hc = fy[125, 980:1020], fv[125, 980:1020]; vy, vc = fy[80:120, 1125], fv[80:120, 1125]
    dx = cross50(hy, yl, yh) - cross50(hc, cl, ch); dy = cross50(vy, yl, yh) - cross50(vc, cl, ch)
    ring = max(hc.max() - ch, cl - hc.min(), vc.max() - ch, cl - vc.min(), 0) / (ch - cl) * 100
    return {'dx': round(float(dx), 2), 'dy': round(float(dy), 2), 'ring': round(float(ring), 1)}

def thin(f):
    """double-line crosses (row 2, centre x 225 / 525, y 525): contrast of the 4-unit inner line in % of the source
    contrast; V = horizontal arm (vertical filter), H = vertical arm (horizontal filter)."""
    out = {}
    for name, cx, cy, inner_hi in (('white in black', 225, 525, True), ('black in white', 525, 525, False)):
        pv = np.median(f[cy - 12:cy + 13, cx - 70:cx - 40], 1); ph = np.median(f[cy - 70:cy - 40, cx - 12:cx + 13], 0)
        val = (lambda p: (p.max() - 64) / 876) if inner_hi else (lambda p: (940 - p.min()) / 876)
        out[name] = {'V': round(float(100 * val(pv[6:19])), 1), 'H': round(float(100 * val(ph[6:19])), 1)}
    return out

def envelope(frames, parity):
    """rolling amplitude per field: sqrt(2) * std over 16 field lines, mean over frames; rows 700..999, 8 columns."""
    xs = [110 + 160 * i for i in range(8)]
    e = []
    for f in frames:
        fl = f[700 + parity:1000:2]                                      # field lines
        cols = np.stack([np.median(fl[:, x - 4:x + 5], 1) for x in xs], 1)
        w = np.lib.stride_tricks.sliding_window_view(cols, 16, axis=0)
        e.append(np.sqrt(2) * w.std(-1))
    return np.mean(e, 0)                                                 # (rows, 8)

def zone_ref(src, k):
    """source zone plate at scale k (1 = 1080 rows, 2 = 2160): local vertical frequency in cycles per HD frame line
    at the envelope window centres, and the plate amplitude per measured column (sqrt 2 * std over the plate)."""
    col = src[0, 700 * k:1000 * k, 110 * k].astype(float); fr = []
    for i in range(0, 135):
        w = col[2 * k * i:2 * k * i + 32 * k]; w = w - w.mean()
        fr.append(k * np.argmax(np.abs(np.fft.rfft(w * np.hanning(len(w)), 4096))) / 4096)
    amp = np.array([np.sqrt(2) * src[0, 700 * k:940 * k, (110 + 160 * i) * k].std() for i in range(8)])
    return np.array(fr), amp

ZV = (0.10, 0.17, 0.23, 0.30, 0.40, 0.45)        # cycles per HD frame line (0.5 = frame Nyquist); values beyond the plate's top are skipped
def zone(env, ref, vf):
    """gain vs the unfiltered source at ZV, left end (still) and right end (25 Hz), and the largest spread across
    the 8 temporal positions (0 = no temporal filtering)."""
    r = env / ref[None, :]
    idx = [int(np.argmin(np.abs(vf - v))) for v in ZV if v <= vf.max() + 0.01]
    return {'v': [round(float(vf[i]), 3) for i in idx], 'still': [round(float(r[i, 0]), 2) for i in idx],
            'fast': [round(float(r[i, 7]), 2) for i in idx], 'spread': round(float((r.max(1) - r.min(1))[vf >= 0.08].max()), 3)}   # low rows: < 1 cycle per window

if __name__ == '__main__':
    which = sys.argv[1]; flt = sys.argv[2] if len(sys.argv) > 2 else ''
    W0, H0 = (1920, 1080) if which in ('1080', 'gen1080') else (3840, 2160)
    recs = [(n, t['full'], False) for n, t in PROG.items()] if which in UHD else []
    recs += [(n, t['full'], True) for n, t in INTER.items()]
    src = render(which, '', NF)
    vf, ref_env = zone_ref(src, 2 if which in UHD else 1)
    path = os.path.join(HERE, f'ebu3384_{which}.json')
    res = json.load(open(path)) if os.path.exists(path) and flt else {}
    for n, t, inter in recs:
        if flt and flt not in n: continue
        c = call(t, W0=W0, H0=H0)
        a = render(which, c, NF // 2 if inter else NF)
        f = a[0]
        gh, gv = gratings(f, 12 if which.startswith('gen') else 6, 0.0337 if which == 'gen1080' else 0.0673)
        own = which.startswith('gen')
        e = {'inter': inter, 'grat_h': gh, 'grat_v': gv, 'cross': crosses(f, own)}
        if own:
            e['thin'] = thin(f)
            e['chroma'] = chroma(f, render(which, c, 1, 'ExtractV()')[0])
        if inter:
            env = (envelope(a, 0) + envelope(a, 1)) / 2
        else:
            env = (envelope(a[0::2], 0) + envelope(a[1::2], 1)) / 2
        e['zone'] = zone(env, ref_env, vf)
        res[n] = e
        np.save(os.path.join(HERE, 'ebu3384', f'out_{which}_{len(res):02d}.npy'), f.astype(np.float32))
        gh, gv = [float(x) for x in gh], [float(x) for x in gv]; e['grat_h'], e['grat_v'] = gh, gv
        print(f"{n:48s} H {gh}  V {gv}  crossV {e['cross']['black']['V']} crossH {e['cross']['black']['H']}  zone {e['zone']}", flush=True)
    json.dump(res, open(path, 'w'))
