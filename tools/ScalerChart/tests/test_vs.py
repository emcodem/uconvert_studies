"""VapourSynth test: every row of the checklist, through controlled cases made with VapourSynth's own resizers
and filters (no reference prototypes needed). Each case states the rows it must pass and the rows it must fail.
Measurements use 8 source frames (zone / hyper: 2), pictures 2 frames.
usage: python -I tests/test_vs.py   (a Python with the vapoursynth module; env SCALERCHART_DLL to override the plugin)"""
import json, os, struct, sys, zlib
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
import vapoursynth as vs
from common import vs_core, SCRATCH, Checks

core = vs_core()
ALL_ROWS = ['R1', 'R2', 'R3', 'R4', 'R5', 'R6', 'R7', 'R8', 'R9', 'R10', 'R11', 'R12', 'X1', 'X2', 'N1', 'N2',
            'U1', 'U2', 'U3', 'U4', 'U5', 'U6', 'G1', 'G2', 'G3', 'G4', 'G5', 'G6', 'G7', 'G8', 'G9',
            'Z1', 'Z2', 'Z3', 'Z4', 'Z5', 'C1', 'C2', 'C3', 'C4', 'C5', 'C6', 'C7', 'C8', 'K1', 'K2', 'K3', 'K4',
            'M1', 'M2', 'M3', 'E1', 'E2', 'E3', 'E4', 'B1']
CODE = {1: 'pass', 0: 'fail', -1: 'info', -2: 'n/a'}


def chart(w=3840, h=2160, mode='chart', n=8, **kw):
    return core.scaler.Chart(width=w, height=h, mode=mode, length=n, **kw)


def sharp(c, w, h):          # long windowed sinc: clean passband, almost no aliasing
    return core.resize.Lanczos(c, w, h, filter_param_a=12)


def field_filter(c, fc=0.32):
    """vertical low-pass for interlacing: Hann-windowed sinc, 9 taps, cut-off fc (default 0.32) cycles per frame line"""
    n = np.arange(-4, 5)
    h = 2 * fc * np.sinc(2 * fc * n) * (0.5 + 0.5 * np.cos(np.pi * n / 5))
    taps = [int(round(x)) for x in h / h.sum() * 256]
    return core.std.Convolution(c, matrix=taps, mode='v')


def field_filter_v50(fc):
    """exact 50 % point of field_filter(fc), as a fraction of the line limit"""
    n = np.arange(-4, 5)
    h = 2 * fc * np.sinc(2 * fc * n) * (0.5 + 0.5 * np.cos(np.pi * n / 5))
    t = np.array([int(round(x)) for x in h / h.sum() * 256], dtype=float)
    t /= t.sum()
    f = np.linspace(0, 0.5, 50001)
    H = np.cos(2 * np.pi * np.outer(f, n)) @ t
    i = int(np.argmax(H < 0.5))
    return 2 * (f[i - 1] + (H[i - 1] - 0.5) / (H[i - 1] - H[i]) * (f[i] - f[i - 1]))


def interlace(c, tff=True):
    """two progressive frames -> one woven frame: top field from frame 2n, bottom field from frame 2n+1"""
    f = core.std.SeparateFields(core.std.SetFieldBased(c, 0), tff=tff)
    f = core.std.SelectEvery(f, 4, [0, 3])
    return core.std.DoubleWeave(f, tff=tff)[::2]


def analyze(clip, name, **kw):
    rep = os.path.join(SCRATCH, f'vs_{name}.json').replace('\\', '/')
    a = core.scaler.Analyze(clip, report=rep, **kw)
    f = a.get_frame(0)
    return {k: f.props[k] for k in f.props.keys()}, json.load(open(rep)), a


def expect(c, label, props, rep, passes=(), fails=(), na=(), info=()):
    rows = {r['id']: r for r in rep['rows']}
    c.check(f'{label}: all {len(ALL_ROWS)} rows in the report and in the properties',
            [r['id'] for r in rep['rows']] == ALL_ROWS and all(f'SA_{i}' in props for i in ALL_ROWS))
    for want, ids in (('pass', passes), ('fail', fails), ('n/a', na), ('info', info)):
        for i in ids:
            got = rows[i]['result']
            prop = CODE[props[f'SA_{i}']]
            detail = '; '.join(f'{k}={v}' for k, v in list(rows[i]['values'].items())[:4] if not isinstance(v, list) or len(v) < 10)
            c.check(f'{label}: {i} {want}', got == want and prop == want, f'got {got}: {detail}'[:300])


def save_png(path, y, u, v):
    """BT.709 limited 10-bit codes -> 8-bit RGB PNG (for looking at the overlay)"""
    Y = (y - 64) / 876; Pb = (u - 512) / 896; Pr = (v - 512) / 896
    r = Y + 1.5748 * Pr; b = Y + 1.8556 * Pb; g = (Y - 0.2126 * r - 0.0722 * b) / 0.7152
    rgb = (np.clip(np.stack([r, g, b], -1), 0, 1) * 255 + 0.5).astype(np.uint8)
    h, w, _ = rgb.shape
    raw = b''.join(b'\x00' + rgb[i].tobytes() for i in range(h))
    chunk = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    open(path, 'wb').write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0))
                           + chunk(b'IDAT', zlib.compress(raw, 6)) + chunk(b'IEND', b''))


def main():
    c = Checks('VapourSynth')
    src = chart()
    good = sharp(src, 1920, 1080)

    # 2160p -> 1080p, clean scaler: the chart rows, levels, timing, mapping, VT plate
    p, rep, _ = analyze(good, 'down_sharp')
    c.check('conversion recognised', rep['conversion'] == '2160p to 1080p' and p['SA_Conversion'] == '2160p to 1080p')
    expect(c, '2160p->1080p sharp', p, rep,
           passes=['U1', 'U2', 'U3', 'U4', 'U5', 'U6', 'G1', 'G2', 'G8', 'R3', 'R5', 'R9', 'Z1', 'Z3', 'Z4', 'C1', 'C5',
                   'K1', 'K2', 'K3', 'R6', 'R11'],
           na=['G3', 'G4', 'G5', 'G6', 'C7', 'M1', 'M2', 'M3', 'E1', 'E2', 'E3', 'E4', 'X1', 'R2', 'R10', 'R12', 'X2', 'N1', 'N2', 'K4', 'B1'],
           info=['R1', 'R8', 'G7', 'G9', 'Z2', 'Z5', 'C8'])
    c.check('frame properties carry the numbers', len(p['SA_G7_h']) == 12 and abs(p['SA_G7_h'][0] - 100) < 1e-9
            and isinstance(p['SA_Report'], (bytes, str)) and len(p['SA_Report']) > 1000)

    # aliasing scaler: G2 / G8 fail
    p, rep, _ = analyze(core.resize.Bilinear(src, 1920, 1080), 'down_bilinear')
    expect(c, '2160p->1080p bilinear', p, rep, fails=['G2', 'G8', 'R5', 'R9'], passes=['U3', 'U4', 'K2'])

    # ringing scaler: C2 / C4 fail (a 3-lobe sinc rings above 5 % at a hard edge)
    p, rep, _ = analyze(core.resize.Lanczos(src, 1920, 1080, filter_param_a=3), 'down_lanczos3')
    rows = {r['id']: r for r in rep['rows']}
    c.check('C2 before / after / inside reported for every arm', all(len(rows['C2']['values'][k]) == 3 for k in ('black_V', 'black_H', 'white_V', 'white_H')))
    c.check('C4 split reported', len(rows['C4']['values']['black_V']) == 3)
    # C8: checked against an independent reconstruction (FFT, 1-D and rendered edges): 9.9 % for an edge on its
    # own, about 0.6 less here because the ripple of the bar's other edge overlaps
    v4, v8 = rows['C4']['values'], rows['C8']['values']
    c.check('C8 reconstructed overshoot of a 3-lobe sinc', abs(v8['overshoot_max'] - 9.3) < 0.2 and v8['length_max_px'] > v4['length_max_px'],
            str(v8))
    hard = core.std.Expr([core.resize.Point(src, 1920, 1080)], '')
    p, rep, _ = analyze(hard, 'down_point')
    q = {r['id']: r for r in rep['rows']}['C8']['values']
    c.check('C8 hard one-pixel edge overshoots by about 13 %', abs(q['black_H'][0] - 13.3) < 0.2 and abs(q['black_V'][0] - 13.3) < 0.2, str(q))
    c.check('C3 V-H reported', len(rows['C3']['values']['black_V_minus_H']) == 3)
    c.check('C6 double-line ringing reported', 'black_white_V' in rows['C6']['values'])

    # 2160p -> 1080i: clean scaler + field filter; and plain weave
    inter = interlace(field_filter(good))
    p, rep, _ = analyze(inter, 'down_inter_ff', interlaced=1)
    expect(c, '2160p->1080i field filter', p, rep, passes=['U1', 'U4', 'G4', 'G5', 'G8', 'C7', 'Z3', 'R7'], na=['G2', 'G3', 'G6'])
    # the 9-tap field filter rings vertically only: V arms fail, H arms clean
    expect(c, '2160p->1080i field filter, vertical ringing', p, rep, fails=['C2', 'C4', 'C6', 'R4'], passes=['C5'])
    rows = {r['id']: r for r in rep['rows']}
    c.check('C3: V - H ringing positive, H arms clean', rows['C3']['values']['black_V_minus_H'][0] > 3
            and max(rows['C2']['values']['black_H']) < 2, str(rows['C3']['values']['black_V_minus_H']))
    p, rep, _ = analyze(interlace(good), 'down_inter_weave', interlaced=1)
    expect(c, '2160p->1080i weave', p, rep, fails=['G4', 'G5', 'G8', 'C7', 'R7'], passes=['U4'])

    # 1080p -> 1080i
    hd = chart(1920, 1080)
    p, rep, _ = analyze(interlace(field_filter(hd)), 'hd_inter_ff', src_width=1920, src_height=1080, interlaced=1)
    expect(c, '1080p->1080i field filter', p, rep, passes=['U1', 'G4', 'G6', 'C7', 'U4', 'Z4'], na=['G2', 'G3', 'G5'])
    g4 = {r['id']: r for r in rep['rows']}['G4']['values']
    c.check('G4: gratings and zone plate give the same V 50 % point (field filter)',
            abs(g4['v50_pct'] - g4['v50_zone_pct']) < 0.5 and g4['v50_from'] == 'gratings', str(g4))
    p, rep, _ = analyze(interlace(hd), 'hd_inter_weave', src_width=1920, src_height=1080, interlaced=1)
    expect(c, '1080p->1080i weave', p, rep, fails=['G4', 'G6', 'C7'])
    g4 = {r['id']: r for r in rep['rows']}['G4']['values']
    c.check('G4: weave has no V 50 % point anywhere, ratio 1', g4['v50_from'] == 'none' and g4['ratio'] == 1, str(g4))
    # weak field filter: V 50 % point above the top grating (80.8 % of the limit)
    exact = field_filter_v50(0.42)
    p, rep, _ = analyze(interlace(field_filter(hd, 0.42)), 'hd_inter_weak', src_width=1920, src_height=1080, interlaced=1)
    expect(c, '1080p->1080i weak field filter', p, rep, fails=['G4'])
    g4 = {r['id']: r for r in rep['rows']}['G4']['values']
    c.check(f'G4: weak filter measured on the zone plate, ratio = exact {exact:.4f} +- 0.005',
            g4['v50_from'] == 'zone plate' and abs(g4['ratio'] - exact) < 0.005, str(g4))

    # 1080p -> 2160p
    p, rep, _ = analyze(sharp(hd, 3840, 2160), 'up_sharp', src_width=1920, src_height=1080)
    expect(c, '1080p->2160p sharp', p, rep, passes=['U1', 'G3', 'U3', 'U4', 'K2'], na=['G2', 'G4'])
    p, rep, _ = analyze(core.resize.Point(hd, 3840, 2160), 'up_point', src_width=1920, src_height=1080)
    expect(c, '1080p->2160p pixel repeat', p, rep, fails=['G3'])

    # faults
    p, rep, _ = analyze(core.std.Expr(good, ['x 320 +', '', '']), 'fault_level')
    expect(c, 'luma +5 codes', p, rep, fails=['U3'])
    p, rep, _ = analyze(core.resize.Point(good, matrix_in_s='709', matrix_s='170m'), 'fault_matrix')
    expect(c, 'BT.709 -> BT.601 matrix', p, rep, fails=['U6'])
    p, rep, _ = analyze(good[1:] + good[-1], 'fault_delay')
    expect(c, 'one frame late', p, rep, fails=['U4'])
    y = core.std.ShufflePlanes(good, 0, vs.GRAY)
    uv = [core.resize.Spline36(core.std.ShufflePlanes(good, i, vs.GRAY), src_left=-2) for i in (1, 2)]
    p, rep, _ = analyze(core.std.ShufflePlanes([y] + uv, [0, 0, 0], vs.YUV), 'fault_chroma_shift')
    expect(c, 'chroma 2 px late', p, rep, fails=['K2'])
    p, rep, _ = analyze(core.std.Convolution(good, matrix=[1, 2, 1], mode='v', planes=[0]), 'fault_luma_only')
    expect(c, 'vertical blur on luma only', p, rep, fails=['K2'])
    usm = [core.std.Expr([good, core.resize.Bicubic(core.resize.Bicubic(good, 480, 270), 1920, 1080)], e)
           for e in ('', 'x x y - 0.8 * +')]    # wide unsharp mask on chroma only
    p, rep, _ = analyze(core.std.ShufflePlanes([good, usm[1], usm[1]], [0, 1, 2], vs.YUV), 'fault_chroma_ring')
    expect(c, 'chroma rings (wide unsharp mask on Cb / Cr)', p, rep, fails=['K3', 'R4'], passes=['C2', 'U4'])
    p, rep, _ = analyze(sharp(src, 1280, 720), 'other_720p')
    c.check('2160p to 720p reported as other (U1 info)', rep['conversion'].startswith('other') and p['SA_U1'] == -1, rep['conversion'])
    expect(c, '2160p to 720p', p, rep, passes=['U3', 'U4', 'G2', 'K2'])
    tf = core.std.AverageFrames([good[0] + good[:-1], good, good[1:] + good[-1]], weights=[1, 2, 1])
    p, rep, _ = analyze(tf, 'temporal')
    expect(c, 'temporal filter, none expected', p, rep, fails=['Z3', 'R6'])
    p, rep, _ = analyze(tf, 'temporal_expected', temporal=1)
    expect(c, 'temporal filter, expected', p, rep, passes=['Z3'])

    # the chart itself as a source clip: exact 16-bit passes, 8-bit steps fail
    p, rep, _ = analyze(good, 'source_exact', source=chart())
    expect(c, 'source clip, 16-bit', p, rep, passes=['U2', 'U5', 'C1', 'K1', 'G1', 'Z1', 'Z4'])
    src8 = core.std.Lut(chart(), planes=[0, 1, 2], function=lambda x: min(65280, (x + 128) // 256 * 256))
    p, rep, _ = analyze(sharp(src8, 1920, 1080), 'source_8bit', source=src8)
    expect(c, 'source clip with 8-bit steps', p, rep, fails=['U2', 'U5'])

    # formats: 10-bit 4:2:2, float 4:2:0 (host float convention), down and analysed
    for bits, sub in ((10, '422'), (32, '420')):
        cc = chart(bits=bits, subsampling=sub)
        p, rep, _ = analyze(sharp(cc, 1920, 1080), f'fmt_{bits}_{sub}')
        expect(c, f'{bits}-bit {sub}', p, rep, passes=['U3', 'U4', 'G2', 'K2', 'C5'])
    c422 = sharp(chart(bits=10, subsampling='422'), 1920, 1080)
    p, rep, _ = analyze(core.std.Convolution(c422, matrix=[1, 2, 1], mode='v', planes=[0]), 'fmt_422_luma_blur')
    expect(c, '4:2:2 vertical blur on luma only', p, rep, fails=['K2'])
    y = core.std.ShufflePlanes(c422, 0, vs.GRAY)
    uv = [core.resize.Spline36(core.std.ShufflePlanes(c422, i, vs.GRAY), src_left=-1) for i in (1, 2)]
    p, rep, _ = analyze(core.std.ShufflePlanes([y] + uv, [0, 0, 0], vs.YUV), 'fmt_422_chroma_late')
    expect(c, '4:2:2 chroma one chroma sample late', p, rep, fails=['K2'])
    p, rep, _ = analyze(sharp(chart(bits=10, subsampling='422'), 1920, 1080), 'fmt_422_as_444', src_subsampling='444')
    rows = {r['id']: r for r in rep['rows']}
    c.check('src_subsampling changes the baseline', abs(rows['K2']['values']['source_dx']) < 1e-9)

    # matching two devices
    ref = os.path.join(SCRATCH, 'vs_down_sharp.json').replace('\\', '/')
    p, rep, _ = analyze(good, 'match_same', match=ref)
    expect(c, 'match: same filter', p, rep, passes=['X1'])
    p, rep, _ = analyze(core.resize.Bilinear(src, 1920, 1080), 'match_other', match=ref)
    expect(c, 'match: other filter', p, rep, fails=['X1'])

    # zone plates
    for mode in ('zone', 'hyper'):
        z = chart(mode=mode, n=2)
        p, rep, _ = analyze(sharp(z, 1920, 1080), f'{mode}_sharp', mode=mode)
        expect(c, f'{mode} sharp', p, rep, passes=['M1', 'M2', 'R5', 'R9'], na=['M3', 'G2', 'C2', 'K2'])
        p, rep, _ = analyze(core.resize.Bilinear(z, 1920, 1080), f'{mode}_bilinear', mode=mode)
        expect(c, f'{mode} bilinear', p, rep, fails=['M2'])
        p, rep, _ = analyze(interlace(field_filter(sharp(z, 1920, 1080))), f'{mode}_inter', mode=mode, interlaced=1)
        expect(c, f'{mode} interlaced field filter', p, rep, passes=['M3'])
        p, rep, _ = analyze(interlace(sharp(z, 1920, 1080)), f'{mode}_weave', mode=mode, interlaced=1)
        expect(c, f'{mode} interlaced weave', p, rep, fails=['M3'])

    # edges chart: samples against an independent calculation, then controlled cases
    for w, h in ((3840, 2160), (1920, 1080)):
        a = np.asarray(chart(w, h, mode='edges', n=1).get_frame(0)[0]).astype(int)
        cov = lambda e0, e1, p: np.maximum(0, np.minimum(e1, p + 1) - np.maximum(e0, p))
        x, y = np.arange(w), np.arange(h); sx, sy = w / 1920, h / 1080
        kh = np.minimum(15, (y + .5) / sy // 64)[:, None] / 16; kv = np.clip(((x + .5) / sx - 960) // 60, 0, 15)[None] / 16
        left = cov((160 + kh) * sx, (520 + kh) * sx, x[None]) + cov((720 + kh) * sx, (721 + kh) * sx, x[None])
        right = cov((200 + kv) * sy, (560 + kv) * sy, y[:, None]) + cov((800 + kv) * sy, (801 + kv) * sy, y[:, None])
        ref = np.where(x[None] < 960 * sx, np.broadcast_to(left, (h, w)), np.broadcast_to(right, (h, w)))
        c.check(f'edges chart {h}p', np.abs(a - (283 + 438 * ref) * 64).max() <= 0.51, str(np.abs(a - (283 + 438 * ref) * 64).max()))
    e = chart(mode='edges', n=2)
    vals = lambda rep: {r['id']: r['values'] for r in rep['rows']}
    p, rep, _ = analyze(core.resize.Lanczos(e, 1920, 1080, filter_param_a=12), 'edges_lanczos12', mode='edges')
    expect(c, 'edges', p, rep, info=['E1', 'E2', 'E3', 'E4'], na=['C4', 'C8', 'M1', 'G2'])
    v = vals(rep)
    # a long sinc shows about 1 % at the chart's own edge position, 10 % at the worst one
    c.check('edges: 12-lobe sinc, worst 10 %', all(abs(v[r][a][1] - 10.0) < 0.2 for r in ('E1', 'E2') for a in ('H_over', 'V_over')), str(v['E2']))
    c.check('edges: H = V for a symmetric scaler', all(abs(x - y) < 0.05 for r in ('E1', 'E2') for x, y in zip(v[r]['H_over'], v[r]['V_over'])))
    # an averaging scaler has no overshoot in its pixels, all of it lies between them
    p, rep, _ = analyze(core.std.Expr([core.resize.Bilinear(e, 1920, 1080)], 'x 18112 max 46144 min'), 'edges_clip', mode='edges')
    v = vals(rep)
    c.check('edges: overshoot only between the pixels', v['E1']['H_over'][1] < 0.01 and v['E2']['H_over'][1] > 2, str(v['E1']) + str(v['E2']))
    # a hard edge on the pixel border: known 14.1 %
    p, rep, _ = analyze(core.resize.Point(e, 1920, 1080), 'edges_point', mode='edges')
    c.check('edges: hard edge 14.1 %', abs(vals(rep)['E2']['H_over'][1] - 14.1) < 0.1, str(vals(rep)['E2']))
    # weave: each field of a full-bandwidth frame aliases, its edges change their width with the position
    good_e = core.resize.Lanczos(e, 1920, 1080, filter_param_a=12)
    v1 = vals(analyze(interlace(good_e), 'edges_weave', mode='edges', interlaced=1)[1])
    v2 = vals(analyze(interlace(field_filter(good_e)), 'edges_ff', mode='edges', interlaced=1)[1])
    span = lambda v: v['E4']['V_edge_width_px'][1] - v['E4']['V_edge_width_px'][0]
    c.check('edges: the field filter makes interlaced edges more even', span(v2) < 0.7 * span(v1), f'{span(v1):.2f} {span(v2):.2f}')
    c.check('edges: interlacing leaves H alone', all(abs(a - b) < 0.01 for a, b in zip(v1['E2']['H_over'], v2['E2']['H_over'])))
    v = vals(analyze(e, 'edges_same', mode='edges')[1])
    c.check('edges: other sizes are measured', all(np.isfinite(v['E2']['H_over'])))

    # limits parameter and the text report
    txt = os.path.join(SCRATCH, 'vs_limits.txt').replace('\\', '/')
    p, rep, _ = analyze(core.resize.Lanczos(src, 1920, 1080, filter_param_a=3), 'limits', limits='ring_max=50 ring_len_max=50', text=txt)
    expect(c, 'limits relax ringing', p, rep, passes=['C2', 'C4'])
    c.check('text report written', os.path.getsize(txt) > 2000 and open(txt).read().startswith('ScalerAnalyze report'))
    try:
        core.scaler.Analyze(good, limits='nonsense=1')
        c.check('unknown limit rejected', False)
    except vs.Error as e:
        c.check('unknown limit rejected', 'unknown name' in str(e))

    # overlay picture
    _, _, a = analyze(interlace(field_filter(good)), 'overlay', interlaced=1, overlay=1)
    f = a.get_frame(0); g = interlace(field_filter(good)).get_frame(0)
    pl = [np.asarray(f[i]).astype(float) / 64 for i in range(3)]
    diff = np.abs(pl[0] - np.asarray(g[0]) / 64)
    c.check('overlay draws in the free areas only', diff[:, 1660:].max() > 100 and diff[:690, :1290].max() == 0)
    save_png(os.path.join(SCRATCH, 'overlay.png'), *pl)
    return c.done()


if __name__ == '__main__':
    sys.exit(main())
