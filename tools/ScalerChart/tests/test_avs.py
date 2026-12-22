"""AviSynth+ test: both filters through scripts read by ffmpeg. Frame properties are read at script level and written
to a text file; reports are compared with the VapourSynth build on identical input (pixel repeat is exact in both
hosts), and controlled cases made with AviSynth+'s own filters must pass or fail the rows they target.
usage: python -I tests/test_avs.py   (a Python with numpy and vapoursynth; ffmpeg with AviSynth+ input in PATH)"""
import json, os, subprocess, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
from common import DLL, FFMPEG, NOWIN, SCRATCH, Checks, avs_planes, vs_core

S = SCRATCH.replace('\\', '/')


def run(script, name):
    """runs one frame of the script; returns ffmpeg's error text ('' when fine)"""
    p = os.path.join(SCRATCH, f'avs_{name}.avs')
    open(p, 'w').write(f'LoadPlugin("{DLL}")\n' + script)
    o = subprocess.run([FFMPEG, '-v', 'error', '-i', p, '-frames:v', '1', '-f', 'null', '-'], capture_output=True, creationflags=NOWIN)
    return o.stderr.decode(errors='replace') if o.returncode else ''


def analyze(chain, name, args='', tail=''):
    rep = f'{S}/avs_{name}.json'
    if os.path.exists(rep): os.remove(rep)
    err = run(f'{chain}\nScalerAnalyze({args}{", " if args else ""}report="{rep}"){tail}\n', name)
    if err: raise RuntimeError(err[:1500])
    return json.load(open(rep))


def expect(c, label, rep, passes=(), fails=(), na=()):
    rows = {r['id']: r for r in rep['rows']}
    for want, ids in (('pass', passes), ('fail', fails), ('n/a', na)):
        for i in ids:
            v = '; '.join(f'{k}={x}' for k, x in list(rows[i]['values'].items())[:4] if not isinstance(x, list) or len(x) < 10)
            c.check(f'{label}: {i} {want}', rows[i]['result'] == want, f'got {rows[i]["result"]}: {v}'[:300])


def same_reports(a, b, rel=0.0, absol=1e-9):
    """row results equal and every number equal (rel = relative, absol = absolute tolerance)"""
    if [r['result'] for r in a['rows']] != [r['result'] for r in b['rows']]: return 'results differ'
    for ra, rb in zip(a['rows'], b['rows']):
        for k, va in ra['values'].items():
            vb = rb['values'].get(k)
            xa, xb = (va, vb) if isinstance(va, list) else ([va], [vb])
            for p, q in zip(xa, xb):
                if isinstance(p, (int, float)) and isinstance(q, (int, float)):
                    if abs(p - q) > rel * abs(p) + absol: return f'{ra["id"]}.{k}: {p} vs {q}'
                elif p != q: return f'{ra["id"]}.{k}: {p} vs {q}'
    return ''


def main():
    c = Checks('AviSynth+')

    # ScalerChart frame properties, and the analyzer's properties at script level
    txt = f'{S}/avs_props.txt'
    err = run(f'''c = ScalerChart(width=1920, height=1080, length=2, bits=10, subsampling="420")
current_frame = 0
s = string(propGetInt(c, "_ColorRange")) + " " + string(propGetInt(c, "_Matrix")) + " " + string(propGetInt(c, "_Primaries")) + " " + \\
    string(propGetInt(c, "_Transfer")) + " " + string(propGetInt(c, "_FieldBased")) + " " + string(propGetInt(c, "_ChromaLocation")) + " " + \\
    propGetString(c, "ScalerChart_Mode") + " " + string(c.BitsPerComponent) + " " + string(c.Is420)
a = PointResize(c, 3840, 2160).ScalerAnalyze(src_width=1920, src_height=1080)
s = s + " " + propGetString(a, "SA_Conversion") + " " + string(propGetInt(a, "SA_G3")) + " " + string(propGetAsArray(a, "SA_G7_h")[0]) + \\
    " " + string(StrLen(propGetString(a, "SA_Report")) > 1000)
WriteFileStart(BlankClip(length=1, width=64, height=64), "{txt}", "s")
''', 'props')
    got = open(txt).read().split() if not err else [err[:300]]
    c.check('ScalerChart properties: limited, BT.709, progressive, left-sited chroma, mode, 10-bit 4:2:0',
            got[:9] == ['1', '1', '1', '1', '0', '0', 'chart', '10', 'true'], ' '.join(got[:9]))
    c.check('ScalerAnalyze properties readable in a script (conversion, row result, numbers, JSON)',
            got[9:] == ['1080p', 'to', '2160p', '0', '100.000000', 'true'], ' '.join(got[9:]))

    # identical input in both hosts -> identical report and overlay picture
    core = vs_core()
    hd_vs = core.scaler.Chart(width=1920, height=1080, length=8)
    vs_rep_path = f'{S}/avs_cross_vs.json'
    vs_clip = core.scaler.Analyze(core.resize.Point(hd_vs, 3840, 2160), src_width=1920, src_height=1080, report=vs_rep_path, overlay=1)
    vs_frame = [np.asarray(vs_clip.get_frame(0)[i]).copy() for i in range(3)]
    vs_rep = json.load(open(vs_rep_path))
    chain = 'ScalerChart(width=1920, height=1080, length=8).PointResize(3840, 2160)'
    avs_rep = analyze(chain, 'cross', 'src_width=1920, src_height=1080')
    d = same_reports(avs_rep, vs_rep)
    c.check('identical input: AviSynth+ report == VapourSynth report', not d, d)
    pic = avs_planes(f'LoadPlugin("{DLL}")\n{chain}.ScalerAnalyze(src_width=1920, src_height=1080, overlay=true)\n', 3840, 2160, 1, name='avs_ov.avs')[0]
    c.check('identical input: overlay pictures equal in both hosts', all(np.array_equal(a, b) for a, b in zip(pic, vs_frame)))
    c.check('overlay draws something', int(np.abs(pic[0].astype(int) - np.asarray(core.resize.Point(hd_vs, 3840, 2160).get_frame(0)[0]).astype(int)).max()) > 1000)

    # float: host float convention in and out, same results as 16-bit
    rf = analyze('ScalerChart(width=1920, height=1080, length=8, bits=32).PointResize(3840, 2160)', 'float', 'src_width=1920, src_height=1080',
                 tail='.ConvertBits(16)')   # ffmpeg reads no float YUV
    d = same_reports(rf, avs_rep, rel=1e-3, absol=0.01)   # 16-bit holds 1/64 code steps
    c.check('32-bit float clip: same report as 16-bit within 0.01 code (AviSynth+ float convention)', not d, d)

    # controlled cases, 2160p chart
    src = 'ScalerChart(length=8)'
    rep = analyze(f'{src}.LanczosResize(1920, 1080, taps=12)', 'sharp')
    c.check('2160p to 1080p recognised', rep['conversion'] == '2160p to 1080p')
    expect(c, 'Lanczos 12 taps', rep, passes=['G2', 'G8', 'U3', 'U4', 'U5', 'U6', 'K2', 'K3', 'Z3', 'R11'], na=['G3', 'G4', 'X1'])
    expect(c, 'bilinear', analyze(f'{src}.BilinearResize(1920, 1080)', 'bilinear'), fails=['G2', 'G8'])
    usm = ('a = LanczosResize(1920, 1080, taps=12)\n'      # wide unsharp mask: rings 2 to 8 pixels from an edge
           'Expr(a, a.BicubicResize(480, 270).BicubicResize(1920, 1080), "x x y - 0.6 * +")')
    expect(c, 'wide unsharp mask', analyze(f'{src}\n{usm}', 'sharpen'), fails=['C2', 'C4'])
    expect(c, 'luma +5 codes', analyze(f'{src}.LanczosResize(1920, 1080, taps=12).Levels(0, 1.0, 65535, 320, 65535 + 320, coring=false)', 'level'), fails=['U3'])
    expect(c, 'one frame late', analyze(f'{src}.LanczosResize(1920, 1080, taps=12).Trim(1, 0)', 'late'), fails=['U4'])
    weave = 'SeparateFields().SelectEvery(4, 0, 3).Weave()'
    expect(c, 'weave', analyze(f'{src}.LanczosResize(1920, 1080, taps=12).AssumeTFF().{weave}', 'weave', 'interlaced=true'),
           fails=['G4', 'C7'], passes=['U1', 'U4'], na=['G2'])
    r4 = analyze(f'{src}.LanczosResize(1920, 1080, taps=12).Blur(0, 1).AssumeTFF().{weave}', 'blur_weave', 'interlaced=true')
    expect(c, 'vertical blur + weave', r4, passes=['C7', 'U4'])

    # 1080p chart: 4:2:0 10-bit, up to 2160p and interlaced
    hd = 'ScalerChart(width=1920, height=1080, length=8, bits=10, subsampling="420")'
    rep = analyze(f'{hd}.LanczosResize(3840, 2160, taps=12)', 'up420', 'src_width=1920, src_height=1080')
    expect(c, '10-bit 4:2:0 up to 2160p', rep, passes=['U1', 'U3', 'U4', 'K2', 'G3'], na=['G2', 'G4'])
    rep = analyze(f'{hd}.AssumeTFF().{weave}', 'hd_weave', 'src_width=1920, src_height=1080, interlaced=true')
    expect(c, '1080p to 1080i weave, 4:2:0', rep, fails=['G4', 'G6', 'C7'], passes=['U1', 'U4'])

    # zone plate
    rep = analyze('ScalerChart(mode="zone", length=2).LanczosResize(1920, 1080, taps=12)', 'zone', 'mode="zone"')
    expect(c, 'zone plate Lanczos 12', rep, passes=['M1', 'M2'], na=['M3', 'G2'])
    expect(c, 'zone plate bilinear', analyze('ScalerChart(mode="zone", length=2).BilinearResize(1920, 1080)', 'zone_bl', 'mode="zone"'), fails=['M2'])

    # match, text report, limits, errors
    ref = f'{S}/avs_sharp.json'
    expect(c, 'match same', analyze(f'{src}.LanczosResize(1920, 1080, taps=12)', 'match', f'match="{ref}"'), passes=['X1'])
    t = f'{S}/avs_report.txt'
    analyze(f'{src}\n{usm}', 'text', f'text="{t}", limits="ring_max=50 ring_len_max=50"')
    c.check('text report written', open(t).read().startswith('ScalerAnalyze report'))
    expect(c, 'limits relax ringing', json.load(open(f'{S}/avs_text.json')), passes=['C2', 'C4'])
    expect(c, 'Spline64 up to 2160p (images)', analyze(f'{hd}.Spline64Resize(3840, 2160)', 'up_spline64', 'src_width=1920, src_height=1080'), fails=['G3'])
    e = run(f'{src}.ScalerAnalyze(limits="nonsense=1")', 'err').splitlines()[0]
    c.check('unknown limit rejected with a message', 'unknown name' in e, e[:200])
    e = run('ScalerChart(bits=8)', 'err2').splitlines()[0]
    c.check('8-bit chart rejected with a message', 'ScalerChart' in e, e[:200])
    return c.done()


if __name__ == '__main__':
    sys.exit(main())
