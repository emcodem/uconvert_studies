"""Shared helpers for the tests: locate the plugin, render clips through VapourSynth (Python API) and AviSynth+
(script read by ffmpeg), without visible console windows."""
import os, subprocess, sys
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
DLL = os.environ.get('SCALERCHART_DLL', os.path.join(ROOT, 'build', 'ScalerChart.dll')).replace('\\', '/')
FFMPEG = os.environ.get('FFMPEG', 'ffmpeg')
NOWIN = 0x08000000 if os.name == 'nt' else 0
SCRATCH = os.environ.get('SCALERCHART_SCRATCH', os.path.join(ROOT, 'build', 'test_out'))
os.makedirs(SCRATCH, exist_ok=True)


def proto_dir():
    """Folder of the Python reference prototypes (testpat.py, ebu3384.py, recipes.py), from SCALERCHART_PROTO."""
    d = os.environ.get('SCALERCHART_PROTO')
    if not d or not os.path.isdir(d):
        raise SystemExit('set SCALERCHART_PROTO to the folder with the reference prototypes')
    return d


def avs_planes(script, w, h, frames, pix_fmt='yuv444p16le', name='t.avs'):
    """Run an AviSynth+ script through ffmpeg; returns a list of frames, each a list of planes (uint16 / float32)."""
    p = os.path.join(SCRATCH, name)
    with open(p, 'w') as f:
        f.write(script)
    o = subprocess.run([FFMPEG, '-v', 'error', '-i', p, '-frames:v', str(frames), '-f', 'rawvideo', '-pix_fmt', pix_fmt, '-'],
                       capture_output=True, creationflags=NOWIN)
    if o.returncode:
        raise RuntimeError(o.stderr.decode(errors='replace')[:2000])
    return split_raw(o.stdout, w, h, pix_fmt)


def split_raw(buf, w, h, pix_fmt):
    dt = np.float32 if pix_fmt.startswith('gbrpf') or 'f32' in pix_fmt else np.dtype('<u2')
    a = np.frombuffer(buf, dt)
    sx, sy = {'444': (0, 0), '422': (1, 0), '420': (1, 1)}.get(pix_fmt[3:6], (0, 0)) if pix_fmt.startswith('yuv') else (0, 0)
    if pix_fmt.startswith('gray'):
        sizes = [(h, w)]
    else:
        sizes = [(h, w), (h >> sy, w >> sx), (h >> sy, w >> sx)]
    per = sum(a * b for a, b in sizes)
    out = []
    for i in range(len(a) // per):
        fr, o = [], i * per
        for (ph, pw) in sizes:
            fr.append(a[o:o + ph * pw].reshape(ph, pw)); o += ph * pw
        out.append(fr)
    return out


def vs_core():
    import vapoursynth as vs
    core = vs.core
    if not hasattr(core, 'scaler'):
        core.std.LoadPlugin(DLL)
    return core


def vs_planes(clip, frames):
    out = []
    for n in range(frames):
        f = clip.get_frame(n)
        out.append([np.asarray(f[i]).copy() for i in range(f.format.num_planes)])
    return out


class Checks:
    """Collects named pass / fail results and prints a summary."""
    def __init__(self, title):
        self.title, self.items = title, []

    def check(self, name, ok, detail=''):
        self.items.append((name, bool(ok), detail))
        print(f"  {'PASS' if ok else 'FAIL'}  {name}" + (f"  ({detail})" if detail else ''), flush=True)

    def done(self):
        bad = [n for n, ok, _ in self.items if not ok]
        print(f'{self.title}: {len(self.items) - len(bad)} / {len(self.items)} passed', flush=True)
        return 1 if bad else 0
