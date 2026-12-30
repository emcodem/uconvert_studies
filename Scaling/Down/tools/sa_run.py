"""Run every study recipe through ScalerAnalyze (tools/ScalerChart in this repository): exact ScalerChart source -> recipe ->
ScalerAnalyze. Sets:
  gen      2160p chart; PROG recipes -> 1080p, INTER recipes -> 1080i
  gen1080  1080p chart; INTER recipes -> 1080i
  zone     circular zone plate 2160p; PROG + INTER
  hyper    hyperbolic zone plate 2160p; PROG + INTER
  edges    edges and thin lines at 16 positions between two pixels, 2160p; PROG + INTER
Reports go to sa/<set>_<nn>.json, the summary to sa_results.json.
usage: python -I sa_run.py [gen|gen1080|zone|hyper|edges|all] [recipe substring]
4 recipes at a time."""
import json, os, subprocess, sys, time
from concurrent.futures import ThreadPoolExecutor
HERE = os.path.dirname(os.path.abspath(__file__)).replace('\\', '/')
sys.path.insert(0, HERE)
from recipes import PROG, INTER, DLL, FMTC, AR, call  # noqa: E402

SA = os.environ.get('SCALERCHART_DLL', 'ScalerChart.dll')
OUT = f'{HERE}/sa'
NOWIN = 0x08000000
os.makedirs(OUT, exist_ok=True)


def run(which, idx, name, tmpl, inter):
    w0, h0 = (1920, 1080) if which == 'gen1080' else (3840, 2160)
    mode = which if which in ('zone', 'hyper', 'edges') else 'chart'
    nf = 2 if mode != 'chart' else 8
    rep = f'{OUT}/{which}_{idx:02d}.json'
    txt = f'{OUT}/{which}_{idx:02d}.txt'
    for p in (rep, txt):
        if os.path.exists(p): os.remove(p)
    s = (f'LoadPlugin("{SA}")\nLoadPlugin("{DLL}")\nLoadPlugin("{FMTC}")\nImport("{AR}")\n'
         f'ScalerChart(width={w0}, height={h0}, mode="{mode}", length={nf}, bits=16)\n'
         f'{call(tmpl, W0=w0, H0=h0)}\n'
         f'ScalerAnalyze(src_width={w0}, src_height={h0}, mode="{mode}", interlaced={"true" if inter else "false"}, '
         f'report="{rep}", text="{txt}")\n')
    p = f'{OUT}/{which}_{idx:02d}.avs'
    open(p, 'w').write(s)
    o = subprocess.run(['ffmpeg', '-v', 'error', '-i', p, '-frames:v', '1', '-f', 'null', '-'],
                       capture_output=True, creationflags=NOWIN)
    if o.returncode or not os.path.exists(rep):
        print('  FAILED', o.stderr.decode(errors='replace')[:800]); return None
    return json.load(open(rep))


def main():
    sets = sys.argv[1] if len(sys.argv) > 1 else 'all'
    flt = sys.argv[2] if len(sys.argv) > 2 else ''
    sets = ['gen', 'gen1080', 'zone', 'hyper', 'edges'] if sets == 'all' else [sets]
    path = f'{HERE}/sa_results.json'
    res = json.load(open(path)) if os.path.exists(path) else {}
    for which in sets:
        recs = [] if which == 'gen1080' else [(n, t['full'], False) for n, t in PROG.items()]
        recs += [(n, t['full'], True) for n, t in INTER.items()]
        d = res.setdefault(which, {})
        jobs = [(i, *rec) for i, rec in enumerate(recs) if not flt or flt in rec[0]]
        t0 = time.time()
        with ThreadPoolExecutor(4) as ex:
            reports = list(ex.map(lambda j: run(which, *j), jobs))
        for (i, n, t, inter), r in zip(jobs, reports):
            if r is None: continue
            d[n] = {'inter': inter, 'conversion': r['conversion'], 'summary': r['summary'],
                    'rows': {row['id']: {'result': row['result'], 'values': row.get('values', {})} for row in r['rows']}}
            print(f'{which:7s} {n:50s} {r["summary"]["pass"]:2d} pass {r["summary"]["fail"]:2d} fail  '
                  f'{",".join(r["summary"]["failed"])}', flush=True)
        json.dump(res, open(path, 'w'), indent=1)
        print(f'{which}: {time.time() - t0:.0f} s', flush=True)


if __name__ == '__main__':
    main()
