"""ScalerChart is bit-identical (16-bit 4:4:4) to the Python reference generator testpat.py for chart / zone / hyper at
2160p and 1080p, in VapourSynth and in AviSynth+. 2 frames per case (frames 0 and 37: the VT plate and the start phase
move). usage: python -I tests/test_chart_identity.py   (env SCALERCHART_PROTO = prototype folder)"""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
from common import proto_dir, vs_core, vs_planes, avs_planes, DLL, Checks

sys.path.insert(0, proto_dir())
import testpat as T

FRAMES = (0, 37)


def reference(mode, w, h, t, period=100):
    to16 = lambda p: np.clip(np.rint(p * 64), 0, 65535).astype(np.uint16)
    if mode == 'chart':
        Y, Cb, Cr = T.chart_static(w, h)
        Y = Y.copy(); r0, c0, z = T.vt_zone(w, h, t); Y[r0:r0 + z.shape[0], c0:c0 + z.shape[1]] = z
    else:
        Y = T.full_zone(w, h, t, period, mode == 'hyper'); Cb = Cr = np.full_like(Y, 512.0)
    return [to16(Y), to16(Cb), to16(Cr)]


def compare(c, label, got, ref):
    for p, (g, r) in enumerate(zip(got, ref)):
        d = np.abs(g.astype(np.int64) - r.astype(np.int64))
        c.check(f'{label} plane {p}', d.max() == 0, f'{int((d > 0).sum())} samples differ, max {int(d.max())}' if d.max() else '')


def main():
    c = Checks('chart identity')
    core = vs_core()
    for w, h in ((3840, 2160), (1920, 1080)):
        for mode in ('chart', 'zone', 'hyper'):
            clip = core.scaler.Chart(width=w, height=h, mode=mode, length=40, bits=16)
            vs = vs_planes(clip, max(FRAMES) + 1)
            script = (f'LoadPlugin("{DLL}")\nScalerChart(width={w}, height={h}, mode="{mode}", length=40, bits=16)'
                      f'.SelectEvery(40, {", ".join(map(str, FRAMES))})\n')
            av = avs_planes(script, w, h, len(FRAMES), name='ident.avs')
            for i, t in enumerate(FRAMES):
                ref = reference(mode, w, h, t)
                compare(c, f'VS  {mode} {h}p t={t}', vs[t], ref)
                compare(c, f'AVS {mode} {h}p t={t}', av[i], ref)
    return c.done()


if __name__ == '__main__':
    sys.exit(main())
