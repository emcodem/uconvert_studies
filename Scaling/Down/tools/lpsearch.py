"""Search kernels with DTL's LinProgResize solver (unchanged, imported from ext/LinProgResize) around balanced's
detail and aliasing with less ringing. Computes each kernel's response, overshoot and ringing; writes lpsearch.json.
usage: python -I lpsearch.py calib | sweep"""
import importlib.util, json, os, sys, time
from concurrent.futures import ProcessPoolExecutor
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location('lpr', os.environ.get('LINPROG_PY', os.path.join(HERE, 'LinProgResize', 'lp_resize_0.1.2.py')))
lpr = importlib.util.module_from_spec(spec); sys.modules['lpr'] = lpr; spec.loader.exec_module(lpr)

def tasks_for(support=6.0, kovrspl=16, f_pass=0.9, max_gain=1.02, alias_near=0.06, alias_far=0.01,
              ringing_max=0.02, impulse_tail_max=0.01, max_overshoot=0.10, smooth_weight=0.02, f_far=1.5):
    """the set-up of lpr.run_lp_filter, without its plotting and file output. f_far: where the alias limit reaches
    alias_far (the tool has 1.5 fixed; ours can end the slope closer to the HD limit)"""
    ov = int(kovrspl); dx = 1.0 / ov
    N_lp = int(round(support * ov)); x_lp = np.arange(N_lp + 1) * dx
    M = max(18, int(round(support * 4.5))); m = np.arange(M)
    B = np.cos(np.pi * (m[None, :] + 0.5) * x_lp[:, None] / support)
    B_d2 = -((np.pi * (m[None, :] + 0.5) / support) ** 2) * B
    def H_mat(freqs):
        cm = np.cos(np.pi * freqs[:, None] * x_lp[None, :]); cm[:, 1:] *= 2.0
        return dx * (cm @ B)
    H_pass = H_mat(np.linspace(0.0, f_pass, 60)); f_stop = np.linspace(1.0, 4.0, 140); H_stop = H_mat(f_stop)
    stop_bounds = np.where(f_stop <= f_far, alias_near - (alias_near - alias_far) * ((f_stop - 1.0) / (f_far - 1.0)), alias_far)
    H_0 = H_mat(np.array([0.0]))[0]
    W = np.zeros((N_lp + 1, N_lp + 1))
    for k in range(1, N_lp + 1):
        W[k, 0] = W[k, k] = 0.5 * dx; W[k, 1:k] = dx
    S_bas = W @ B
    p = dict(max_gain=max_gain, max_overshoot=max_overshoot, ringing_max=ringing_max, impulse_tail_max=impulse_tail_max, smooth_weight=smooth_weight)
    return [(z1, z2, ov, N_lp, M, B, B_d2, H_pass, H_stop, stop_bounds, H_0, S_bas, p)
            for z1 in np.linspace(0.85, 1.20, 8) for z2 in np.linspace(1.8, min(3.3, support - 0.5), 10)]

def metrics(h_half, ov=16):
    """h_half: kernel from 0 to support, step 1/ov, x in output pixels. Response at 0.5..0.95 of the limit, worst
    alias above 1.1, overshoot of the step, ringing after the first return, second positive lobe."""
    dx = 1.0 / ov; x = np.arange(len(h_half)) * dx
    h = h_half / (2 * dx * h_half.sum() - dx * h_half[0])
    f = np.linspace(0, 4, 801); cm = np.cos(np.pi * f[:, None] * x[None, :]); cm[:, 1:] *= 2
    H = dx * (cm @ h)
    full = np.concatenate([h[:0:-1], h]); S = np.cumsum(full) * dx; S = S[len(h) - 1:]          # step response from x = 0
    k = int(np.argmax(S)); over = S[k] - 1
    back = next((i for i in range(k, len(S)) if S[i] <= 1), len(S) - 1)
    ring = float(np.max(np.abs(S[back:] - 1))) if back < len(S) - 1 else 0.0
    r = h / h[0]; z = next((i for i in range(len(r)) if r[i] <= 0), None)
    pos2 = 0.0
    if z is not None:
        seg = r[z:]; p = next((i for i in range(len(seg)) if seg[i] > 0), None)
        if p is not None: pos2 = float(seg[p:].max())
    at = lambda u: float(np.interp(u, f, H))
    return {'r50': at(0.5), 'r70': at(0.7), 'r90': at(0.9), 'r95': at(0.95), 'peak': float(H[f <= 1].max()),
            'alias': float(np.abs(H[f >= 1.1]).max()), 'over': over * 100, 'ring': ring * 100, 'pos2': pos2 * 100}

def solve(params):
    with ProcessPoolExecutor(max_workers=os.cpu_count()) as ex:
        res = [r for r in ex.map(lpr._solve_single, tasks_for(**params)) if r is not None]
    if not res: return None
    _, h, z1, z2 = min(res, key=lambda t: t[0])
    return h

if __name__ == '__main__':
    if sys.argv[1] == 'calib':
        dtl = json.load(open(os.path.join(HERE, 'linprog', 'dtl_kernel_20520344.json')))['impulse']
        n = len(dtl) // 2; print('DTL example kernel', {k: round(v, 3) for k, v in metrics(np.array(dtl[n:])).items()})
        t = time.time(); h = solve(dict(support=6.0)); print('one solve', round(time.time() - t, 1), 's', h is not None and {k: round(v, 3) for k, v in metrics(h).items()})
    if sys.argv[1] in ('sweep', 'sweep2', 'sweep3', 'sweep4'):
        import itertools
        out = json.load(open(os.path.join(HERE, 'lpsearch.json'))) if sys.argv[1] != 'sweep' else []
        grid = {'sweep': itertools.product((0.75, 0.85, 0.92), (1.02, 1.06), (0.06, 0.12), (0.01, 0.025), (0.10, 0.13), (0.01,), (1.5,)),
                'sweep2': itertools.product((0.88, 0.95), (1.02, 1.05), (0.3, 0.45, 0.6), (0.02,), (0.12,), (0.01, 0.025, 0.04), (1.5,)),
                'sweep3': itertools.product((0.85, 0.9), (1.02,), (0.4, 0.6), (0.02,), (0.12,), (0.01, 0.025, 0.04, 0.06), (1.15, 1.2)),
                'sweep4': itertools.product((0.9, 0.95), (1.02,), (0.6,), (0.03, 0.05, 0.08), (0.12,), (0.06, 0.1, 0.15), (1.15,))}[sys.argv[1]]
        for fp, mg, an, rm, mo, it, ff in grid:
            prm = dict(support=6.0, f_pass=fp, max_gain=mg, alias_near=an, alias_far=0.01, ringing_max=rm, impulse_tail_max=it, max_overshoot=mo, f_far=ff)
            h = solve(prm)
            if h is None: print('none', prm, flush=True); continue
            m = metrics(h); out.append({'params': prm, 'm': m, 'h': h.tolist()})
            print(' '.join(f'{k} {v:.3g}' for k, v in prm.items() if k in ('f_pass', 'ringing_max', 'impulse_tail_max', 'f_far')), '|', ' '.join(f'{k} {v:.3f}' for k, v in m.items()), flush=True)
        json.dump(out, open(os.path.join(HERE, 'lpsearch.json'), 'w'))
