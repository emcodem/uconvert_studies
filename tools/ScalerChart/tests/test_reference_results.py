"""ScalerAnalyze reproduces the reference results (ebu3384_gen.json: 2160p chart, ebu3384_gen1080.json: 1080p chart)
for every recipe, within rounding. The recipes (scaler calls) and their plugins come from the prototype folder
(SCALERCHART_PROTO): recipes.py there defines PROG / INTER and the plugin paths. Each recipe runs in AviSynth+ on
the same input the reference measured (8 frames): the reference chart files testpat/chart_2160.mkv / chart_1080.mkv,
decoded with the ffms2 plugin named in ebu3384.py. ScalerAnalyze writes its JSON report, and the report's "prototype"
block is compared number by number: equal within one unit of the reference's last decimal.
1080p chart: the reference measured the gratings with a rounded band step (0.0337 instead of 0.03365 cycles per
pixel), which lowers the fitted amplitudes slightly. There the test runs the reference's own gratings() on the same output
frame twice: with 0.0337 it must give the reference numbers (same input), with the exact step ScalerAnalyze's numbers.
--chart: use ScalerChart as the source instead (the exact chart). The reference files went through an unintended
colour-matrix conversion when they were encoded, so the chroma numbers then differ; everything else must still match.
zone / hyper: the moire measurement (zoneplate.json) on the reference zone_2160.mkv / hyper_2160.mkv, 2 source frames.
usage: python -I tests/test_reference_results.py [gen|gen1080|zone|all] [--chart] [recipe-number ...]"""
import json, os, subprocess, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from common import proto_dir, DLL, FFMPEG, NOWIN, SCRATCH, Checks

P = proto_dir()
sys.path.insert(0, P)
import recipes as R   # noqa: E402
import ebu3384 as E   # noqa: E402


def decimals(x):
    s = repr(float(x))
    return len(s.split('.')[1]) if '.' in s and 'e' not in s else 0


def compare(ref, got, path=''):
    """yields (path, ref, got, ok)"""
    if isinstance(ref, dict):
        for k, v in ref.items():
            if k not in got:
                yield (f'{path}.{k}', v, None, False); continue
            yield from compare(v, got[k], f'{path}.{k}')
    elif isinstance(ref, list):
        if not isinstance(got, list) or len(got) != len(ref):
            yield (path, ref, got, False); return
        for i, (a, b) in enumerate(zip(ref, got)):
            yield from compare(a, b, f'{path}[{i}]')
    elif isinstance(ref, bool):
        yield (path, ref, got, ref == got)
    else:
        if got is None:
            yield (path, ref, got, False); return
        tol = 10.0 ** -max(decimals(ref), 1) * 1.0001
        yield (path, ref, got, abs(float(ref) - float(got)) <= tol)


def run_case(which, idx, name, tmpl, inter, use_chart):
    w0, h0 = (1920, 1080) if which == 'gen1080' else (3840, 2160)
    mode = which if which in ('zone', 'hyper') else 'chart'
    nf = 2 if mode != 'chart' else 8
    rep = os.path.join(SCRATCH, f'ref_{which}_{idx:02d}.json').replace('\\', '/')
    if os.path.exists(rep): os.remove(rep)
    call = R.call(tmpl, W0=w0, H0=h0)
    if use_chart:
        src = f'ScalerChart(width={w0}, height={h0}, mode="{mode}", length={nf}, bits=16)'
    else:
        idxf = os.path.join(SCRATCH, f'{which}.ffindex').replace('\\', '/')
        src = (f'LoadPlugin("{E.FF2}")\nFFVideoSource("{E.SRCF[which]}", cachefile="{idxf}", threads=1)'
               f'.Trim(0, {nf - 1}).ConvertToYUV444().ConvertBits(16)')
    script = (f'LoadPlugin("{DLL}")\nLoadPlugin("{R.DLL}")\nLoadPlugin("{R.FMTC}")\nImport("{R.AR}")\n'
              f'{src}.{call}'
              f'.ScalerAnalyze(src_width={w0}, src_height={h0}, mode="{mode}", interlaced={"true" if inter else "false"}, report="{rep}")\n')
    p = os.path.join(SCRATCH, f'ref_{which}.avs')
    open(p, 'w').write(script)
    o = subprocess.run([FFMPEG, '-v', 'error', '-i', p, '-frames:v', '1', '-f', 'null', '-'], capture_output=True, creationflags=NOWIN)
    if o.returncode or not os.path.exists(rep):
        return None, o.stderr.decode(errors='replace')[:1500]
    return json.load(open(rep)), ''


def output_luma(which, tmpl):
    """frame 0 luma (10-bit codes) of the recipe's output, as the reference read it"""
    import numpy as np
    w0, h0 = (3840, 2160) if which == 'gen' else (1920, 1080)
    idxf = os.path.join(SCRATCH, f'{which}.ffindex').replace('\\', '/')
    script = (f'LoadPlugin("{R.DLL}")\nLoadPlugin("{R.FMTC}")\nImport("{R.AR}")\nLoadPlugin("{E.FF2}")\n'
              f'FFVideoSource("{E.SRCF[which]}", cachefile="{idxf}", threads=1).Trim(0, 7).ConvertToYUV444().ConvertBits(16)'
              f'.{R.call(tmpl, W0=w0, H0=h0)}.ConvertToY()\n')
    p = os.path.join(SCRATCH, 'ref_luma.avs')
    open(p, 'w').write(script)
    o = subprocess.run([FFMPEG, '-v', 'error', '-i', p, '-frames:v', '1', '-f', 'rawvideo', '-pix_fmt', 'gray16le', '-'],
                       capture_output=True, creationflags=NOWIN)
    return np.frombuffer(o.stdout, '<u2').astype(float).reshape(1080, 1920) / 64


def main():
    args = [a for a in sys.argv[1:] if a != '--chart']
    use_chart = '--chart' in sys.argv
    which_arg = args[0] if args and not args[0].isdigit() else 'all'
    only = {int(x) for x in args if x.isdigit()}
    c = Checks('reference results')
    E.SRCF['zone'] = os.path.join(P, 'testpat', 'zone_2160.mkv').replace('\\', '/')
    E.SRCF['hyper'] = os.path.join(P, 'testpat', 'hyper_2160.mkv').replace('\\', '/')
    zp = json.load(open(os.path.join(P, 'zoneplate.json')))
    for which, fname in (('gen', 'ebu3384_gen.json'), ('gen1080', 'ebu3384_gen1080.json'), ('zone', None), ('hyper', None)):
        if which_arg not in ('all', which) and not (which_arg == 'zone' and which == 'hyper'): continue
        if fname:
            ref_all = json.load(open(os.path.join(P, fname)))
        else:
            ref_all = {n: e[which] for n, e in zp.items() if which in e}
        recs = ([(n, t['full'], False) for n, t in R.PROG.items()] if which != 'gen1080' else []) + \
               [(n, t['full'], True) for n, t in R.INTER.items()]
        for idx, (name, tmpl, inter) in enumerate(recs):
            if only and idx not in only: continue
            if name not in ref_all: continue
            got, err = run_case(which, idx, name, tmpl, inter, use_chart)
            label = f'{which} #{idx:02d}'
            if got is None:
                c.check(label, False, 'run failed: ' + err.replace('\n', ' ')[:400]); continue
            res = list(compare(ref_all[name], got['prototype']))
            bad = [r for r in res if not r[3]]
            if which == 'gen1080' and bad and all(p.startswith(('.grat_h', '.grat_v')) for p, *_ in bad):
                f = output_luma(which, tmpl)
                rh, rv = E.gratings(f, 12, 0.0337)
                eh, ev = E.gratings(f, 12, 0.0673 / 2)
                same_input = list(compare({'h': ref_all[name]['grat_h'], 'v': ref_all[name]['grat_v']}, {'h': rh, 'v': rv}))
                same_port = list(compare({'h': [float(x) for x in eh], 'v': [float(x) for x in ev]},
                                         {'h': got['prototype']['grat_h'], 'v': got['prototype']['grat_v']}))
                ok = all(r[3] for r in same_input) and all(r[3] for r in same_port)
                c.check(f'{label} gratings via the reference code (rounded step = reference, exact step = ours)', ok,
                        '' if ok else f'input {[r for r in same_input if not r[3]][:3]} port {[r for r in same_port if not r[3]][:3]}')
                bad = [r for r in bad if not r[0].startswith(('.grat_h', '.grat_v'))]
            c.check(f'{label} ({len(res)} numbers)', not bad,
                    '; '.join(f'{p}: ref {a} got {b}' for p, a, b, _ in bad[:6]) + (' ...' if len(bad) > 6 else ''))
    return c.done()


if __name__ == '__main__':
    sys.exit(main())
