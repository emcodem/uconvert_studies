"""Synthetic test patterns for judging downscalers and interlacers (UHD 3840x2160 -> 1080p / 1080i).

All patterns are computed in floating point and written losslessly (FFV1, 16-bit 4:4:4, BT.709 limited range,
levels given in 10-bit codes: black 64, grey 512, white 940). No 8-bit rounding, no dither.

modes
  chart   elements described in EBU Tech 3384 ("Test Patterns - Scaling and Interlacing 1080p & 2160p",
          https://tech.ebu.ch/publications/tech3384), built from the document text, with these choices:
          - gratings in SOURCE pixel units, 12 bands each for H and V, 6.7 ... 80.8 % of the source limit
            (from 2160p: 13.5 ... 161.6 % of the 1080 limit, so the upper half tests aliasing; a 1080p chart
            has every band of the document's Table 1 in its even bands)
          - vertical-temporal zone plate: vertical frequency 0 (bottom) -> the 1080 frame limit (top),
            temporal frequency 0 (left) -> 25 Hz (right) at 50 frames/s
          - crosses on grey, top left: row 1 black and white (hard edges), row 2 double-line crosses
            black / white and white / black (a 4-unit line of the other level inside each bar)
          - colour squares with exact BT.709 100 % primaries
  zone    circular zone plate over the full frame, start
          phase cycling slowly (one cycle per `--period` frames): moire of the scaler moves, the pattern itself
          has no motion blur and needs no scaler to animate; frequency 0 (centre) -> source limit (corners)
  hyper   hyperbolic zone plate cos(k x y) over the full frame (same idea as https://github.com/DTL2020/hpzp),
          k so that the longer frame edge reaches the source limit, phase cycling as in `zone`

usage: python -I testpat.py chart|zone|hyper OUT.mkv [--w 3840] [--h 2160] [--frames 50] [--period 100]"""
import argparse, subprocess
import numpy as np

BLACK, GREY, WHITE = 64.0, 512.0, 940.0            # 10-bit codes
KR, KB = 0.2126, 0.0722                             # BT.709

def ycc(r, g, b):
    """BT.709 R'G'B' (0..1) -> 10-bit limited-range Y, Cb, Cr (unrounded)."""
    y = KR * r + (1 - KR - KB) * g + KB * b
    return 64 + 876 * y, 512 + 896 * (b - y) / (2 * (1 - KB)), 512 + 896 * (r - y) / (2 * (1 - KR))

def soft_box(shape, x0, y0, x1, y1, soft):
    """1 inside [x0, x1) x [y0, y1), 0 outside; soft = width of a raised-cosine transition in pixels (0 = hard)."""
    h, w = shape
    def ramp(n, a, b):
        t = np.arange(n) + 0.5
        if soft <= 0: return ((t >= a) & (t < b)).astype(float)
        u = np.clip((t - a) / soft + 0.5, 0, 1); d = np.clip((b - t) / soft + 0.5, 0, 1)
        return np.minimum(0.5 - 0.5 * np.cos(np.pi * u), 0.5 - 0.5 * np.cos(np.pi * d))
    return ramp(h, y0, y1)[:, None] * ramp(w, x0, x1)[None, :]

def chart_static(w, h):
    s = w / 1920                                     # layout in 1080 units, scaled to the canvas
    Y = np.full((h, w), GREY); Cb = np.full((h, w), 512.0); Cr = np.full((h, w), 512.0)
    def put(mask, yv, cb=512.0, cr=512.0):
        nonlocal Y, Cb, Cr
        Y = Y * (1 - mask) + yv * mask; Cb = Cb * (1 - mask) + cb * mask; Cr = Cr * (1 - mask) + cr * mask
    # crosses: arms 250 x 18 (1080 units), centre (225 | 525, 225 | 525), hard edges.
    # row 1: black, white; row 2: double-line black / white and white / black (a 4-unit inner line)
    def cross(cx, cy, half):
        return np.maximum(soft_box((h, w), (cx - 125) * s, (cy - half) * s, (cx + 125) * s, (cy + half) * s, 0),
                          soft_box((h, w), (cx - half) * s, (cy - 125) * s, (cx + half) * s, (cy + 125) * s, 0))
    for cx, cy, lev, inner in ((225, 225, BLACK, None), (525, 225, WHITE, None), (225, 525, BLACK, WHITE), (525, 525, WHITE, BLACK)):
        put(cross(cx, cy, 9), lev)
        if inner is not None: put(cross(cx, cy, 2), inner)
    # colour squares: big 250, small 50 (1080 units)
    col = {'white': (1, 1, 1), 'black': (0, 0, 0), 'red': (1, 0, 0), 'green': (0, 1, 0), 'blue': (0, 0, 1)}
    for (bx, by), big, smalls in (((700, 100), 'white', ('black', 'red', 'green', 'blue')),
                                  ((1000, 100), 'red', ('white', 'black', 'green', 'blue')),
                                  ((700, 400), 'blue', ('white', 'red', 'green', 'black')),
                                  ((1000, 400), 'green', ('white', 'black', 'red', 'blue'))):
        put(soft_box((h, w), bx * s, by * s, (bx + 250) * s, (by + 250) * s, 0), *ycc(*col[big]))
        for i, c in enumerate(smalls):
            x0, y0 = bx + 50 + 100 * (i % 2), by + 50 + 100 * (i // 2)
            put(soft_box((h, w), x0 * s, y0 * s, (x0 + 50) * s, (y0 + 50) * s, 0), *ycc(*col[c]))
    # gratings: 12 bands of 75 rows (1080 units) from row 50, H column x 1300-1450, V column x 1500-1650;
    # band k carries (k+1) * 6.73 % of the source limit, phase 0 at each band's own origin
    amp, mid = 360.0, 500.0                          # peaks 140 .. 860 as in the EBU document's gratings
    yy, xx = np.mgrid[0:h, 0:w].astype(float)
    for k in range(12):
        f = (k + 1) * 0.0673 * 0.5                   # cycles per source pixel
        y0, y1 = (50 + 75 * k) * s, (125 + 75 * k) * s
        band = (yy >= y0) & (yy < y1)
        mh = band & (xx >= 1300 * s) & (xx < 1450 * s)
        Y[mh] = mid + amp * np.cos(2 * np.pi * f * (xx[mh] - 1300 * s))
        mv = band & (xx >= 1500 * s) & (xx < 1650 * s)
        Y[mv] = mid + amp * np.cos(2 * np.pi * f * (yy[mv] - y0))
    return Y, Cb, Cr

def vt_zone(w, h, t):
    """vertical-temporal zone plate, area x 100-1250, y 700-1000 (1080 units). V rises linearly from 0 at the
    bottom to 0.5 cycles per 1080 line (the 1080 frame limit) at the top; T rises from 0 (left) to 25 Hz (right)."""
    s = w / 1920
    x0, x1, y0, y1 = 100 * s, 1250 * s, 700 * s, 1000 * s
    ys = np.arange(int(y0), int(y1)) + 0.5; xs = np.arange(int(x0), int(x1)) + 0.5
    hgt = y1 - y0; d = (y1 - ys) / s                 # distance from the bottom in 1080 lines
    vmax = 0.5                                       # cycles per 1080 line at the top
    ph_v = vmax * d ** 2 / (2 * hgt / s)             # integral of the linear frequency ramp
    T = 25.0 * (xs - x0) / (x1 - x0)                 # Hz
    ph = ph_v[:, None] - T[None, :] * t / 50.0
    return int(y0), int(x0), 502.0 + 438.0 * np.cos(2 * np.pi * ph)   # peaks 64 .. 940

def full_zone(w, h, t, period, hyper):
    yy, xx = np.mgrid[0:h, 0:w].astype(float)
    x = xx + 0.5 - w / 2; y = yy + 0.5 - h / 2
    p0 = t / period
    if hyper:   # cos(2 pi k x y): local frequency (k y, k x); the longer half side reaches 0.5 cycles per pixel
        k = 0.5 / (max(w, h) / 2); ph = k * x * y
    else:       # cos(2 pi a r^2): local frequency 2 a r; 0.5 cycles per pixel in the corners (no source aliasing)
        a = 0.5 / (2 * np.hypot(w / 2, h / 2)); ph = a * (x * x + y * y)
    return 502.0 + 438.0 * np.cos(2 * np.pi * (ph + p0))

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('mode', choices=('chart', 'zone', 'hyper')); ap.add_argument('out')
    ap.add_argument('--w', type=int, default=3840); ap.add_argument('--h', type=int, default=2160)
    ap.add_argument('--frames', type=int, default=50); ap.add_argument('--period', type=int, default=100)
    a = ap.parse_args()
    enc = subprocess.Popen(['ffmpeg', '-v', 'error', '-y', '-f', 'rawvideo', '-pix_fmt', 'yuv444p16le',
                            '-s', f'{a.w}x{a.h}', '-r', '50',
                            # tag the input as well: an untagged input with a tagged output makes ffmpeg insert a matrix conversion
                            '-color_range', 'tv', '-colorspace', 'bt709', '-color_primaries', 'bt709', '-color_trc', 'bt709', '-i', '-', '-c:v', 'ffv1', '-level', '3',
                            '-color_range', 'tv', '-colorspace', 'bt709', '-color_primaries', 'bt709',
                            '-color_trc', 'bt709', a.out], stdin=subprocess.PIPE, creationflags=0x08000000)
    base = chart_static(a.w, a.h) if a.mode == 'chart' else None
    to16 = lambda p: np.clip(np.rint(p * 64), 0, 65535).astype('<u2').tobytes()
    for t in range(a.frames):
        if a.mode == 'chart':
            Y = base[0].copy(); r0, c0, z = vt_zone(a.w, a.h, t); Y[r0:r0 + z.shape[0], c0:c0 + z.shape[1]] = z
            Cb, Cr = base[1], base[2]
        else:
            Y = full_zone(a.w, a.h, t, a.period, a.mode == 'hyper'); Cb = Cr = np.full_like(Y, 512.0)
        enc.stdin.write(to16(Y) + to16(Cb) + to16(Cr))
    enc.stdin.close()
    if enc.wait(): raise SystemExit('ffmpeg failed')

if __name__ == '__main__':
    main()
