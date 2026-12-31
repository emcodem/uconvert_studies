"""Eye-test ladders, UHD -> 1080p50: in each clip ONE fault rises in six steps and everything else stays the same.
Six tiles show the same 640x540 picture; the steps are shuffled over the letters A-F (ladder_key.json), so the test is blind.
  moire_1.1-1.5   false pattern from stripes at 1.1-1.5x the HD limit: 0 / 1.5 / 3 / 6 / 12 / 24 % left
  moire_1.0-1.1   the same from stripes at 1.0-1.1x the limit:         0 / 2.5 / 5 / 10 / 20 / 40 % left
  detail_0.9      detail kept at 0.9 of the limit:                     1.00 / 0.85 / 0.65 / 0.50 / 0.35 / 0
  overshoot       first overshoot at hard edges, nothing after it:     0 / 2.5 / 5 / 7.5 / 10 / 15 % of the step
  ringing         ringing after a first overshoot of 10 %:             0 / 1.5 / 3 / 5 / 7.5 / 10 % of the step
The units are those of the study page, so a step that is just visible at a distance is a limit for that distance.

How one fault is changed alone:
  moire, detail   computed on the spectrum of the UHD picture (two camera crops of 'park dancers', fine moving patterns). Per axis, in
                  units of the HD limit: the base keeps everything up to 0.8, falls linearly to 0 at 1.0 and removes all above it.
                  moire: + g x (the band, sampled on the HD grid without filtering = 100 % left), across and down.
                  detail: response 1 up to 0.8, k at 0.9, 0 from 1.0 on (linear between); nothing above the limit is left.
  overshoot,      LanczosResize taps=9 (numpy, checked against AviSynth) on a graphic. Its kernel is split in three by what each tap does
  ringing         at a hard edge: K0 takes the edge up to the level and stops, K1 is the first overshoot, K2 the ringing after it
                  (K0 + K1 + K2 = the filter). overshoot: K0 + a x K1. ringing: K0 + K1 (scaled to 10 %) + b x K2.
Luma only; the colour planes are the same in every tile. 10 bit 4:2:2, plain rounding; written uncompressed (v210) and as a ProRes HQ copy.
check compares every file with the frames fed to the encoder and every step with the tiles before rounding (frame 20).
usage: python -I ladder.py verify | render [mix] [gfx] | check"""
import json, os, random, subprocess, sys
import numpy as np
from scipy import fft as FT, ndimage as ND
HERE = os.path.dirname(os.path.abspath(__file__)).replace('\\', '/'); sys.path.insert(0, HERE)
OUT = os.environ.get('LADDER_OUT', HERE + '/ladder'); WORK = OUT + '/work'
FF2 = os.environ.get('FFMS2_DLL', 'ffms2.dll')
PARK = os.environ.get('R103_CLIP', '')     # EBU UHD-1 test sequence "park dancers" (2160p50): get it from the EBU yourself
N, NOWIN, PAD = 300, 0x08000000, 128
W2, H2 = 1280, 1080                                   # one tile in UHD pixels (640 x 540 HD)
Yv = lambda p: 64 + 876 * np.asarray(p, np.float32) / 100           # % of the nominal range -> 10-bit code
LADDER = {'moire_1.1-1.5': [0, 1.5, 3, 6, 12, 24], 'moire_1.0-1.1': [0, 2.5, 5, 10, 20, 40], 'detail_0.9': [1.0, .85, .65, .5, .35, 0.0],
          'overshoot': [0, 2.5, 5, 7.5, 10, 15], 'ringing': [0, 1.5, 3, 5, 7.5, 10]}
UNIT = {'moire_1.1-1.5': '% left', 'moire_1.0-1.1': '% left', 'detail_0.9': 'of the contrast', 'overshoot': '% of the step', 'ringing': '% of the step'}
BAND = {'moire_1.1-1.5': (1.1, 1.5), 'moire_1.0-1.1': (1.0, 1.1)}
SET = {'mix': ['moire_1.1-1.5', 'moire_1.0-1.1', 'detail_0.9'], 'gfx': ['overshoot', 'ringing']}


def key():
    p = f'{OUT}/ladder_key.json'
    if not os.path.exists(p):
        k = {}
        for c, lv in LADDER.items():
            o = list(range(6)); random.SystemRandom().shuffle(o); k[c] = {l: lv[i] for l, i in zip('ABCDEF', o)}
        os.makedirs(OUT, exist_ok=True); json.dump(k, open(p, 'w'), indent=1)
    return json.load(open(p))


# ---------- moire and detail: on the spectrum ----------
tri = lambda u: np.interp(u, [.8, .9, 1.0], [0, 1, 0], left=0, right=0)        # the part of the response that k scales
r0 = lambda u: np.interp(u, [.8, .9], [1, 0])                                   # response with k = 0
rb = lambda u: r0(u) + .5 * tri(u)                                              # base of the moire ladders: 1 to 0.8, 0 from 1.0
def band(u, a, b, w=.02): return np.clip((u - a) / w, 0, 1) * np.clip((b - u) / w, 0, 1)


class Spec:
    """parts of one UHD plane on the HD centre grid (HD pixel i sits between UHD pixels 2i and 2i+1)"""
    def __init__(s, h, w):
        s.hp, s.wp = h + 2 * PAD, w + 2 * PAD
        fy, fx = FT.fftfreq(s.hp)[:, None], FT.rfftfreq(s.wp)[None, :]
        s.uy, s.ux = np.abs(fy) / .25, fx / .25
        s.sh = np.exp(1j * np.pi * (fy + fx)).astype(np.complex64)             # the value half a pixel right and down
    def fwd(s, a): return FT.rfft2(np.pad(a, PAD, mode='reflect').astype(np.float32), workers=-1)
    def part(s, X, R): return FT.irfft2(X * (R * s.sh), s=(s.hp, s.wp), workers=-1)[PAD:-PAD:2, PAD:-PAD:2]
    def sep(s, fx, fy): return (fy(s.uy) * fx(s.ux)).astype(np.float32)
    def detail(s, X):
        """C0, C1, C2 with out(k) = C0 + k C1 + k^2 C2"""
        return s.part(X, s.sep(r0, r0)), s.part(X, s.sep(tri, r0) + s.sep(r0, tri)), s.part(X, s.sep(tri, tri))
    def alias(s, X, a, b):
        bd = lambda u: band(u, a, b)
        return s.part(X, s.sep(bd, rb) + s.sep(rb, bd))
    def base(s, X): return s.part(X, s.sep(rb, rb))


def mix_tiles(sp, Y):
    """Y: UHD luma of one tile -> {clip: [six HD tiles, in the order of LADDER]}"""
    X = sp.fwd(Y); c0, c1, c2 = sp.detail(X); base = c0 + .5 * c1 + .25 * c2
    out = {'detail_0.9': [c0 + k * c1 + k * k * c2 for k in LADDER['detail_0.9']]}
    for c, (a, b) in BAND.items():
        al = sp.alias(X, a, b); out[c] = [base + g / 100 * al for g in LADDER[c]]
    return out


def textures(t):
    """360 x 1280 UHD rows of fine moving patterns, in % of the range: stripes at 1.25x (swing 10 and 40 %), 1.05x (40 %) and 0.9x (20 %)
    of the HD limit, upper half nearly vertical, lower half nearly horizontal, and a zone plate up to 1.6x (40 %)"""
    y, x = np.mgrid[0:360, 0:256].astype(np.float32); out = np.empty((360, 1280), np.float32)
    def st(u, sw, deg): a = np.radians(deg); return sw / 2 * np.sin(2 * np.pi * u * .25 * (x * np.cos(a) + y * np.sin(a) - .25 * t))
    for i, (u, sw) in enumerate(((1.25, 10), (1.25, 40), (1.05, 40), (.9, 20))):
        out[:, 256 * i:256 * i + 256] = 50 + np.where(y < 180, st(u, sw, 8), st(u, sw, 82))
    out[:, 1024:] = 50 + 20 * np.sin(np.pi * (1.6 * .25 / 221) * ((x - 128) ** 2 + (y - 180) ** 2) - 2 * np.pi * .02 * t)
    return out


def camera():
    """frames 0-299 of park dancers, two UHD crops of 1280 x 360 stacked: castle wall and trees, grass and dancers; yields (3, 720, 1280) in 10-bit units"""
    a = f'{WORK}/camera.avs'
    open(a, 'w').write(f'LoadPlugin("{FF2}")\nsrc = FFVideoSource("{PARK}", threads=4).Trim(0, {N - 1}).ConvertToYUV444().ConvertBits(16)\n'
                       'StackVertical(src.Crop(0, 100, 1280, 360), src.Crop(1300, 1000, 1280, 360))\n')
    p = subprocess.Popen(['ffmpeg', '-v', 'error', '-i', a, '-f', 'rawvideo', '-pix_fmt', 'yuv444p16le', '-'], stdout=subprocess.PIPE, creationflags=NOWIN)
    n = 3 * 720 * 1280 * 2
    for _ in range(N):
        b = p.stdout.read(n); assert len(b) == n, 'camera source ended early'
        yield np.frombuffer(b, '<u2').reshape(3, 720, 1280).astype(np.float32) / 64
    p.stdout.close(); p.wait()


# ---------- overshoot and ringing: LanczosResize taps=9, its kernel split in three ----------
TAPS = 9
_d = (np.arange(4 * TAPS) - 2 * TAPS + .5) / 2                                  # tap positions in HD pixels from the HD pixel centre
KER = np.sinc(_d) * np.sinc(_d / TAPS); KER /= KER.sum()


def split(K):
    """K -> K0 + K1 + K2 by what each tap does at a hard edge (step response = running sum of the taps from the middle outwards):
    K0 takes the edge up to the level and stops there, K1 is the first run beyond the level, K2 everything after it"""
    n = len(K) // 2; c = .5 + np.cumsum(K[n:])
    i = int(np.argmax(c > 1)); j = i + int(np.argmax(c[i:] <= 1))
    s0 = np.minimum(c, 1); s0[i:] = 1
    s1 = np.zeros_like(c); s1[i:j] = c[i:j] - 1
    s2 = c - s0 - s1
    half = lambda q, first: np.diff(np.concatenate([[first], q]))
    return [np.concatenate([h[::-1], h]) for h in (half(s0, .5), half(s1, 0.), half(s2, 0.))]
K0, K1, K2 = split(KER)


def resize(a, K=KER):
    """2:1 on the centre grid with the kernel K on both axes (K = KER: LanczosResize(w/2, h/2, taps=9))"""
    v = ND.correlate1d(a.astype(np.float64), K, axis=0, mode='nearest')[1::2]
    return ND.correlate1d(v, K, axis=1, mode='nearest')[:, 1::2]
L9_OVER, L9_RING = 9.80, 4.96                                                   # the filter itself, worst edge position, % of the step (verify() checks them)


def gfx_tiles(Y):
    return {'overshoot': [resize(Y, K0 + v / L9_OVER * K1) for v in LADDER['overshoot']],
            'ringing': [resize(Y, K0 + 10 / L9_OVER * K1 + v / L9_RING * K2) for v in LADDER['ringing']]}


def gfx_source():
    """yields (Y, Cb, Cr) UHD planes of 1080 x 1280, 10-bit units: white on dark blue, black on white, a crawl, bars and shapes light grey on dark grey.
    The grey block (80 % on 20 %) keeps both halos inside the range every display shows; at white and black a display that cuts at
    100 % / 0 % hides the part beyond."""
    from PIL import Image, ImageDraw, ImageFont
    S, FD = 4, 'C:/Windows/Fonts/'
    font = lambda f, z: ImageFont.truetype(FD + f, int(z * S))
    def layer(w, h, draw): im = Image.new('L', (w * S, h * S), 0); draw(ImageDraw.Draw(im)); return np.asarray(im, np.float32) / 255
    down = lambda m: m.reshape(m.shape[0] // S, S, m.shape[1] // S, S).mean((1, 3))
    T = lambda d, x, y, s, f, z: d.text((x * S, y * S), s, font=font(f, z), fill=255)
    def rect(d, x, y, w, h): d.rectangle((round(x * S), round(y * S), round((x + w) * S) - 1, round((y + h) * S) - 1), fill=255)
    def blue(d):
        T(d, 40, 14, 'EVENING NEWS', 'segoeuib.ttf', 118)
        T(d, 44, 180, 'Harvest record in the lake district', 'arial.ttf', 62)
        T(d, 44, 268, '12:45 | Wien 3 C | Graz 5 C | Linz 2 C', 'arial.ttf', 44)
        T(d, 44, 338, 'small print: 1234567890 abcdefghijklmnopqrstuvwxyz', 'calibri.ttf', 34)
        for i, w in enumerate((1, 2, 3, 4)): rect(d, 1080, 40 + 34 * i, 160, w)
    def white(d):
        T(d, 40, 6, 'Weather tomorrow', 'segoeuib.ttf', 100)
        T(d, 44, 146, 'Sunny spells, 4 to 9 C, light wind from the west', 'arial.ttf', 46)
        T(d, 44, 214, 'small print: 1234567890 abcdefghijklmnopqrstuvwxyz', 'calibri.ttf', 34)
    def bars(d):
        x = 40
        for w in (1, 2, 3, 4, 6, 8, 12): rect(d, x, 20, w, 190); x += 50 + w
        y = 20
        for w in (1, 2, 3, 4, 6): rect(d, 470, y, 220, w); y += 36 + w
        rect(d, 740, 20, 200, 190); d.rectangle((760 * S, 40 * S, 920 * S - 1, 190 * S - 1), fill=0); rect(d, 800, 80, 80, 70)
        d.ellipse((980 * S, 20 * S, 1170 * S, 210 * S), outline=255, width=6 * S); d.line((980 * S, 210 * S, 1170 * S, 20 * S), fill=255, width=6 * S)
        d.polygon([(1190 * S, 210 * S), (1225 * S, 20 * S), (1260 * S, 210 * S)], fill=255)
    mb, mw, mk = down(layer(1280, 420, blue)), down(layer(1280, 280, white)), down(layer(1280, 230, bars))
    TXT = '+++ Slow crawl: text and thin lines | || ||| pass every position between two pixels  +++  Wien  Graz  Linz  '
    cr = layer(1280 + 160, 150, lambda d: T(d, 20, 16, TXT * 2, 'arial.ttf', 90)).reshape(150, S, (1280 + 160) * S).mean(1)
    yb, cb, crr = float(Yv(12)), 600., 470.                                      # dark blue, as news graphics are
    Y = np.empty((H2, W2), np.float32); C = np.full((2, H2, W2), 512, np.float32)
    def blu(m, y):
        h = m.shape[0]; Y[y:y + h] = yb + (Yv(100) - yb) * m
        C[0, y:y + h] = cb + (512 - cb) * m; C[1, y:y + h] = crr + (512 - crr) * m
    blu(mb, 0); Y[420:700] = Yv(100) + (Yv(0) - Yv(100)) * mw; Y[850:] = Yv(20) + (Yv(80) - Yv(20)) * mk
    for t in range(N):
        o = round(.5 * t * S); blu(cr[:, o:o + 1280 * S].reshape(150, 1280, S).mean(2), 700)
        yield Y.copy(), C[0].copy(), C[1].copy()


# ---------- output ----------
def labels():
    from PIL import Image, ImageDraw, ImageFont
    f = ImageFont.truetype('C:/Windows/Fonts/arialbd.ttf', 30); L = {}
    for l in 'ABCDEF':
        im = Image.new('L', (40, 40), 0); ImageDraw.Draw(im).text((20, 20), l, font=f, fill=255, anchor='mm'); L[l] = np.asarray(im, np.float32) / 255
    return L
LAB = None


def frame(clip, tiles, cb, cr):
    """six HD tiles (order of LADDER) + the colour planes of one tile -> one 1920 x 1080 frame, 10 bit 4:2:2, bytes"""
    global LAB
    LAB = LAB or labels(); k = key()[clip]; lv = LADDER[clip]
    Y = np.empty((1080, 1920), np.float32); C = [np.empty((1080, 1920), np.float32) for _ in (0, 1)]
    for i, l in enumerate('ABCDEF'):
        y, x = 540 * (i // 3), 640 * (i % 3); t = tiles[lv.index(k[l])].astype(np.float32).copy()
        t[:40, :40] = Yv(8) + (Yv(70) - Yv(8)) * LAB[l]
        Y[y:y + 540, x:x + 640] = t
        for c, s in zip(C, (cb, cr)): c[y:y + 540, x:x + 640] = s; c[y:y + 40, x:x + 40] = 512
    for a in (Y, *C):
        v = Yv(8) if a is Y else 512
        a[538:542] = v; a[:, 638:642] = v; a[:, 1278:1282] = v
    f = [np.clip(np.rint(Y), 4, 1019)] + [np.clip(np.rint((c[:, 0::2] * 2 + np.roll(c, 1, 1)[:, 0::2] + np.roll(c, -1, 1)[:, 0::2]) / 4), 4, 1019) for c in C]
    return b''.join(q.astype('<u2').tobytes() for q in f)


def encoder(clip):
    """two files per clip: uncompressed (v210, 276 MB/s) and, for players that cannot keep up with that, ProRes HQ in prores/.
    ProRes weakens the faintest steps (its quantiser rounds towards zero), see check()."""
    os.makedirs(f'{OUT}/prores', exist_ok=True)
    # the range and colour tags go on the input too: with an untagged input ffmpeg cuts everything above white and below black
    tag = ['-color_range', 'tv', '-colorspace', 'bt709', '-color_primaries', 'bt709', '-color_trc', 'bt709']
    src = ['ffmpeg', '-v', 'error', '-y', '-f', 'rawvideo', '-pix_fmt', 'yuv422p10le', '-s', '1920x1080', '-r', '50', *tag, '-i', '-']
    return [subprocess.Popen(src + codec + ['-pix_fmt', 'yuv422p10le', *tag, f], stdin=subprocess.PIPE, creationflags=NOWIN)
            for codec, f in ((['-c:v', 'v210'], f'{OUT}/{clip}.mov'), (['-c:v', 'prores_ks', '-profile:v', '3', '-qscale:v', '1'], f'{OUT}/prores/{clip}.mov'))]


def put(enc, til, cc, t):
    """one frame of every clip of the set to its encoders; frame 20 is kept for check(): the bytes fed in and the tiles before rounding to 10 bit"""
    for c in enc:
        b = frame(c, til[c], *cc)
        for p in enc[c]: p.stdin.write(b)
        if t == 20: open(f'{WORK}/{c}_f20.raw', 'wb').write(b); np.save(f'{WORK}/{c}_f20.npy', np.stack(til[c]).astype(np.float32))


def render(which):
    os.makedirs(WORK, exist_ok=True); key()
    for s in which:
        enc = {c: encoder(c) for c in SET[s]}
        if s == 'mix':
            sp = Spec(H2, W2)
            for t, cam in enumerate(camera()):
                Y = np.concatenate([cam[0], Yv(textures(t))]); til = mix_tiles(sp, Y)
                cc = [sp.base(sp.fwd(np.concatenate([cam[i], np.full((360, 1280), 512, np.float32)]))) for i in (1, 2)]
                put(enc, til, cc, t)
                if t % 50 == 0: print(s, 'frame', t, flush=True)
        else:
            for t, (Y, cb, cr) in enumerate(gfx_source()):
                til = gfx_tiles(Y); cc = [resize(cb), resize(cr)]
                put(enc, til, cc, t)
                if t % 50 == 0: print(s, 'frame', t, flush=True)
        for c, ps in enc.items():
            for p in ps: p.stdin.close(); assert p.wait() == 0, c
            print(c, os.path.getsize(f'{OUT}/{c}.mov') >> 20, 'MB,', os.path.getsize(f'{OUT}/prores/{c}.mov') >> 20, 'MB as ProRes', flush=True)
    readme()


def readme(checked=()):
    t = ['Eye-test ladders, UHD -> 1080p50 (made by ladder.py)', '',
         'Each clip shows the same picture six times (tiles A-F). ONE fault differs between the tiles, in six steps; everything else is the same.',
         'The steps are shuffled over the letters, differently in every clip. One tile has none of the fault (for the detail clip: one tile keeps all).',
         'The order is in ladder_key.json: please do not open it before you have written down what you see.', '',
         'How to watch: 1:1 on the display the result is made for, looped. Once from 3.2 picture heights (2.6 m from a 65 inch screen)',
         'and once from 1.6 picture heights (1.3 m). For each clip write down the letters from cleanest to worst, and from which letter on',
         'the fault is visible in normal viewing (not searching with the nose at the screen).', '']
    what = {'moire_1.1-1.5': 'false, crawling pattern (moire) made from detail at 1.1 to 1.5 times the HD limit. Look at the striped patches (bottom row), the castle wall and the grass.',
            'moire_1.0-1.1': 'the same, made from detail just above the HD limit (1.0 to 1.1 times). The false pattern is very fine itself.',
            'detail_0.9': 'fine detail near the HD limit removed in steps (how much contrast is kept at 0.9 of the limit). Look at the 4th striped patch, the castle wall and the grass.',
            'overshoot': 'bright / dark line directly at hard edges (first overshoot), with nothing ringing after it.',
            'ringing': 'faint repeated lines beside hard edges (ringing) after a first overshoot of 10 % that is the same in every tile.'}
    for c, lv in LADDER.items():
        t += [f'{c}.mov', f'   {what[c]}', f'   steps ({UNIT[c]}), in rising order: ' + ' / '.join(f'{v:g}' for v in sorted(lv)), '']
    t += ['Tile layout of the moire and detail clips: top a castle wall and trees, middle grass (dancers pass), bottom five patches:',
          'stripes at 1.25x the HD limit with 10 % swing, the same with 40 %, stripes at 1.05x (40 %), stripes at 0.9x (20 %), a zone plate up to 1.6x.',
          'The upper half of each striped patch runs nearly vertical, the lower half nearly horizontal.',
          'Tile layout of the overshoot and ringing clips: white on dark blue, black on white, a slow crawl, bars and shapes light grey (80 %) on dark grey (20 %).',
          'In the grey block both sides of the halo are inside the range every display shows. At full white and black the part of the halo beyond',
          'white or black is in the signal, but a display that cuts there does not show it: what remains there is the dark side on the blue and the ripple inside the white.',
          'Luma only: the colour planes are the same in every tile. 10 bit 4:2:2, video range, 50 frames per second.', '',
          'The .mov files in this folder are uncompressed (v210, 276 MB per second): they hold every step exactly. If your player cannot play them smoothly,',
          'the folder prores/ has the same clips as ProRes HQ. There the codec weakens the faintest steps of the two moire clips (numbers below).']
    t += ['', *checked] if checked else []
    open(f'{OUT}/README.txt', 'w', encoding='utf-8').write('\n'.join(t) + '\n')


# ---------- checks ----------
def verify():
    """the steps, measured the way the study measures the candidates"""
    ok = True
    sp = Spec(H2, W2); y, x = np.mgrid[0:H2, 0:W2].astype(np.float32)
    def rms(a): a = a[40:-40, 40:-40]; return float(np.sqrt(np.mean((a - a.mean()) ** 2)))
    print('moire: stripes of amplitude 100 codes, rms of what a tile adds to the clean tile, in % of the stripes; nominal in brackets')
    for c, (a, b) in BAND.items():
        for axis in ('across', 'down'):
            got = []
            for u in np.linspace(a + .03, b - .03, 5):
                s = 512 + 100 * np.sin(2 * np.pi * u * .25 * (x if axis == 'across' else y) + .3); til = mix_tiles(sp, s)[c]
                got.append([100 * rms(t - til[0]) / (100 / np.sqrt(2)) for t in til])
            g = np.array(got); print(f'  {c} {axis}:', ' '.join(f'{m:.2f} ({n:g})' for m, n in zip(g.mean(0), LADDER[c])), '| spread over 5 frequencies', f'{np.ptp(g, 0).max():.3f}')
            ok &= bool(np.abs(g - np.array(LADDER[c])).max() < .02 * max(LADDER[c]) + .02)
        s = 512 + 100 * np.sin(2 * np.pi * .7 * .25 * x); til = mix_tiles(sp, s)[c]
        print(f'  {c}: stripes at 0.7 of the limit kept in every tile: {min(rms(t) for t in til) / rms(s[::2, ::2]):.4f} to {max(rms(t) for t in til) / rms(s[::2, ::2]):.4f}')
    print('detail: contrast kept (nominal in brackets) at 0.9, and at 0.7 / 1.05 / 1.25 of the limit')
    for axis in ('across', 'down'):
        r = {}
        for u in (.9, .7, 1.05, 1.25):
            s = 512 + 100 * np.sin(2 * np.pi * u * .25 * (x if axis == 'across' else y) + .3); r[u] = [rms(t) / (100 / np.sqrt(2)) for t in mix_tiles(sp, s)['detail_0.9']]
        print(f'  {axis}: at 0.9:', ' '.join(f'{m:.3f} ({n:g})' for m, n in zip(r[.9], LADDER['detail_0.9'])), '| at 0.7:', f'{min(r[.7]):.3f}-{max(r[.7]):.3f}',
              '| at 1.05:', f'{max(r[1.05]):.4f}', '| at 1.25:', f'{max(r[1.25]):.4f}')
        ok &= bool(np.abs(np.array(r[.9]) - np.array(LADDER['detail_0.9'])).max() < .01 and min(r[.7]) > .995 and max(r[1.05]) < .005)
    # LanczosResize taps=9 in numpy against AviSynth, on the edge pattern of upscale.py (a step at 16 positions inside one HD pixel)
    import upscale as UP
    from recipes import call, PROG
    UP.M.TMP = 'ladder_m'
    ref = UP.M.run(UP.HEDGE, call(PROG['LanczosResize taps=9']['full']), 1920, 1080) / 64
    yy, xx = np.mgrid[0:2160, 0:3840]; src = np.clip(xx + 1 - (1900 + (yy // 64) / 8), 0, 1) * 600. + 200
    mine = resize(src); d = np.abs(mine - ref)[24:-24, 24:-24]
    print(f'LanczosResize taps=9, numpy against AviSynth: max difference {d.max():.3f} of 600 codes ({100 * d.max() / 600:.3f} % of the step)')
    ok &= bool(d.max() < .6)
    print('kernel split, taps from the middle outwards (x 1000):', ' | '.join(' '.join(f'{1000 * v:.0f}' for v in k[18:25]) for k in (K0, K1, K2)))
    def edge(a):                          # as upscale.py measures a candidate: worst of the 16 positions, first overshoot and ringing after it
        r = []
        for b in range(16):
            prof = (np.median(a[32 * b + 8:32 * b + 24], 0) - 200) / 600; e = 1900 + b / 8
            n = np.arange(len(prof)); x = (2 * n + 1 - e) / 2; k = np.abs(x) < 40; r.append(UP.metrics(x[k], prof[k])[:2])
        return np.array(r).max(0)
    o, r = edge(mine); print(f'LanczosResize taps=9: first overshoot {o:.2f} %, ringing after it {r:.2f} % (constants {L9_OVER}, {L9_RING}; AviSynth output: ' + ' / '.join(f'{v:.2f}' for v in edge(ref)) + ')')
    ok &= bool(abs(o - L9_OVER) < .03 and abs(r - L9_RING) < .03)
    til = gfx_tiles(src)
    for c in SET['gfx']:
        m = [edge(t) for t in til[c]]
        print(f'  {c}: first overshoot', ' '.join(f'{a:.2f}' for a, _ in m), '| ringing after it', ' '.join(f'{b:.2f}' for _, b in m), '| nominal', LADDER[c])
        got = [a for a, _ in m] if c == 'overshoot' else [b for _, b in m]
        ok &= bool(np.abs(np.array(got) - np.array(LADDER[c])).max() < .06)
        ok &= bool(max(b for _, b in m) < .06) if c == 'overshoot' else bool(max(abs(a - 10) for a, _ in m) < .06)
    print('ALL STEPS AS NAMED' if ok else 'A STEP IS OFF')
    return ok


def check():
    """frame 20 of every file against the frame fed to the encoder, and every step against the tiles before rounding to 10 bit"""
    ok, exact, sig, pro = True, True, [], []
    cut = lambda f: {l: f.reshape(1080, 1920)[540 * (i // 3) + 40:540 * (i // 3) + 536, 640 * (i % 3) + 4:640 * (i % 3) + 636] for i, l in enumerate('ABCDEF')}   # inside the label row and the separators
    GREY = slice(392, 492)                                                                      # rows of the grey block in such a cut
    fmt = lambda lv, sh: ', '.join(f'{v:g}: {x:.2f}' for v, x in zip(lv[1:], sh))
    for c, lv in LADDER.items():
        let = {v: l for l, v in key()[c].items()}
        b = np.frombuffer(open(f'{WORK}/{c}_f20.raw', 'rb').read(), '<u2')[:1920 * 1080].astype(float); tb = cut(b)
        ideal = np.load(f'{WORK}/{c}_f20.npy')[:, 40:536, 4:636].astype(float)                 # the six tiles in the order of LADDER, before rounding
        def share(t, rows=slice(None)):                                                         # of what each step adds to the first one: the part found in t
            return [float(((ideal[i] - ideal[0])[rows] * (t[let[v]] - t[let[lv[0]]])[rows]).sum() / ((ideal[i] - ideal[0])[rows] ** 2).sum()) for i, v in enumerate(lv[1:], 1)]
        sb = share(tb)
        print(f'{c}: size of each step against the first, rms over the tile in 10-bit codes:', ', '.join(f'{v:g}: {np.sqrt(((ideal[i] - ideal[0]) ** 2).mean()):.2f}' for i, v in enumerate(lv[1:], 1)))
        print('   share of each step in the frame fed to the encoder (10 bit, signal range 4-1019):', fmt(lv, sb))
        sig.append(f'  {c}: {fmt(lv, sb)}')
        if c in SET['gfx']:
            g = share(tb, GREY); print('   the same inside the grey block:', fmt(lv, g)); sig[-1] += f' | inside the grey block: {fmt(lv, g)}'
        for sub, name in (('', 'uncompressed'), ('prores/', 'ProRes')):
            m = f'{OUT}/{sub}{c}.mov'
            o = subprocess.run(['ffmpeg', '-v', 'error', '-i', m, '-vf', 'select=eq(n\\,20)', '-frames:v', '1', '-f', 'rawvideo', '-pix_fmt', 'yuv422p10le', '-'], capture_output=True, creationflags=NOWIN)
            a = np.frombuffer(o.stdout, '<u2')[:1920 * 1080].astype(float); e = np.abs(a - b); keep = [x / y for x, y in zip(share(cut(a)), sb)]
            pr = subprocess.run(['ffprobe', '-v', 'error', '-count_packets', '-select_streams', 'v', '-show_entries', 'stream=codec_name,width,height,r_frame_rate,nb_read_packets,pix_fmt', '-of', 'csv=p=0', m],
                                capture_output=True, text=True, creationflags=NOWIN).stdout.strip()
            print(f'   {name}: {pr} | difference to the frame fed in: max {e.max():.0f}, mean {e.mean():.3f} codes | levels {b.min():.0f}-{b.max():.0f}, in the file {a.min():.0f}-{a.max():.0f}'
                  f' | share of each step that the codec keeps: {fmt(lv, keep)}')
            ok &= bool(pr.endswith(',300') and abs(a.max() - b.max()) <= 8 and abs(a.min() - b.min()) <= 8 and (e.max() == 0 if not sub else min(keep) > .85))
            if sub: pro.append(f'  {c}: {fmt(lv, keep)}')
            else: exact &= bool(e.max() == 0)
    readme(['Checked on frame 20 of every clip (ladder.py check):',
            'The uncompressed files hold the frames exactly as they were made.' if exact else 'AN UNCOMPRESSED FILE DOES NOT HOLD ITS FRAMES EXACTLY.',
            'Share of each step that is in the 10-bit signal (1.00 = all of it):', *sig,
            'Where a share is below 1 in the overshoot and ringing clips, the missing part lies beyond the signal range (it ends at 109 % and -7 %)',
            'at the full white and black edges. The grey block holds every step in full.', '',
            'prores/: share of each step that the codec keeps:', *pro])
    print('ALL FILES AS FED IN' if ok else 'A FILE DIFFERS'); return ok


if __name__ == '__main__':
    a = sys.argv[1]
    if a == 'verify': sys.exit(0 if verify() else 1)
    elif a == 'render': render(sys.argv[2:] or ['mix', 'gfx'])
    elif a == 'check': sys.exit(0 if check() else 1)
