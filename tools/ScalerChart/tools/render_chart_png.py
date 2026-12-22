"""Renders a ScalerChart frame as an 8-bit RGB PNG (BT.709 limited range to full-range R'G'B'), for documentation.
usage: python -I tools/render_chart_png.py out.png [width height mode frame]   (needs vapoursynth and numpy)"""
import os, struct, sys, zlib
import numpy as np
import vapoursynth as vs

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DLL = os.environ.get('SCALERCHART_DLL', os.path.join(ROOT, 'build', 'ScalerChart.dll'))


def main():
    out = sys.argv[1]
    w, h = (int(sys.argv[2]), int(sys.argv[3])) if len(sys.argv) > 3 else (1920, 1080)
    mode = sys.argv[4] if len(sys.argv) > 4 else 'chart'
    n = int(sys.argv[5]) if len(sys.argv) > 5 else 0
    core = vs.core
    core.std.LoadPlugin(DLL)
    f = core.scaler.Chart(width=w, height=h, mode=mode, length=n + 1).get_frame(n)
    y, u, v = (np.asarray(f[i]).astype(float) / 64 for i in range(3))
    Y = (y - 64) / 876; Pb = (u - 512) / 896; Pr = (v - 512) / 896
    r = Y + 1.5748 * Pr; b = Y + 1.8556 * Pb; g = (Y - 0.2126 * r - 0.0722 * b) / 0.7152
    rgb = (np.clip(np.stack([r, g, b], -1), 0, 1) * 255 + 0.5).astype(np.uint8)
    raw = b''.join(b'\x00' + rgb[i].tobytes() for i in range(h))
    chunk = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    with open(out, 'wb') as fp:
        fp.write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0))
                 + chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b''))


if __name__ == '__main__':
    main()
