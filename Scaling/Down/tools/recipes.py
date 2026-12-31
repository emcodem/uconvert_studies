"""Recipes for the UHD -> HD downscale study. Each recipe: AviSynth call templates
'h' (width only, height kept), 'v' (height only, width kept) and 'full' (both), {W} {H} = target size."""
import os as _o
_D = _o.path.dirname(_o.path.abspath(__file__)).replace('\\', '/')
DLL = _o.environ.get('CUDACONV_DLL', 'CudaConvolution.dll')     # mvtools CudaConvolution plugin
G = _D
FMTC = _o.environ.get('FMTCONV_DLL', 'fmtconv.dll')
AR = _D + '/ar.avsi'
import json as _json, os as _os
_LP = _json.load(open(_os.path.join(_os.path.dirname(_os.path.abspath(__file__)), 'linprog', 'dtl_kernel_20520344.json')))
LPK = ', '.join(f'{v:.7f}' for v in _LP['impulse'])
SPLIT = '.AssumeTFF().SeparateFields().SelectEvery(4, 0, 3).Weave()'
TAPS9 = [43, -195, -765, 4211, 9796, 4211, -765, -195, 43]          # 9-tap vertical field filter
GC9 = '.GeneralConvolution(matrix="' + '  '.join(' '.join(str(t) if c == 4 else '0' for c in range(9)) for t in TAPS9) + '", luma=true, chroma=true)'

def cc(extra=''):
    return f'CudaConvolution(width={{W}}, height={{H}}{extra}, cpu=true)'
def same(call):          # one call scales both axes; h / v are the same call with one axis kept
    return {'h': call.replace('{H}', '{H0}'), 'v': call.replace('{W}', '{W0}'), 'full': call}

PROG = {
  'balanced, centre grid':    same(cc(', scan="progressive"')),
  'balanced, top-left grid':  same(cc(f', scan="progressive", preset="{G}/grid_top_left.json"')),
  'Spline36Resize':           same('Spline36Resize({W}, {H})'),
  'LanczosResize (3)':        same('LanczosResize({W}, {H})'),
  'LanczosResize taps=20':    same('LanczosResize({W}, {H}, taps=20)'),
  'UserDefined2Resize default': same('UserDefined2Resize({W}, {H})'),
  'UserDefined2Resize b=80 c=-20': same('UserDefined2Resize({W}, {H}, b=80, c=-20)'),
  'UserDefined2Resize b=80 c=-20 s=4': same('UserDefined2Resize({W}, {H}, b=80, c=-20, s=4)'),
  'LinProgResize (DTL example kernel)': same('fmtc_resample(w={W}, h={H}, kernel="impulse", impulse=[' + LPK + '], kovrspl=16, cnorm=true)'),
  'LinProg low-ringing (aimed at balanced)': same(_json.load(open(_os.path.join(_os.path.dirname(_os.path.abspath(__file__)), 'linprog', 'lp_lowring.json')))['call_full']),
  'SinPowerResize p=2.5 (default)': same('SinPowerResize({W}, {H}, p=2.5)'),
}
def ud2route(bc, lines):
    return {'h': f'UserDefined2Resize({{W}}, {{H0}}, {bc}, s=3)',
            'v': f'UserDefined2Resize({{W0}}, {lines}, {bc}, s=3).SincLin2Resize({{W0}}, {{H}})' + SPLIT,
            'full': f'UserDefined2Resize({{W}}, {lines}, {bc}, s=3).SincLin2Resize({{W}}, {{H}})' + SPLIT}
def chain(resize, post):
    return {'h': f'{resize}({{W}}, {{H0}})', 'v': f'{resize}({{W0}}, {{H}})' + post + SPLIT, 'full': f'{resize}({{W}}, {{H}})' + post + SPLIT}
INTER = {
  'balanced (top-left grid)':          same(cc()),
  'Spline36 + weave':                  chain('Spline36Resize', ''),
  'Spline36 + 9-tap field filter': chain('Spline36Resize', GC9),
  'Lanczos taps=20 + 9-tap field filter': chain('LanczosResize', GC9),
  'Spline36 + Blur(0,1)':              chain('Spline36Resize', '.Blur(0, 1)'),
  'UD2 80/-20 s3 -> 583 lines + SincLin2': ud2route('b=80, c=-20', 583),
  'UD2 95/-10 s3 -> 583 lines + SincLin2': ud2route('b=95, c=-10', 583),
}
INTER['Lanczos taps=20 + 9-tap field filter'] = {k: v.replace('LanczosResize({W}, {H0})', 'LanczosResize({W}, {H0}, taps=20)').replace('LanczosResize({W0}, {H})', 'LanczosResize({W0}, {H}, taps=20)').replace('LanczosResize({W}, {H})', 'LanczosResize({W}, {H}, taps=20)') for k, v in INTER['Lanczos taps=20 + 9-tap field filter'].items()}

def call(t, W=1920, H=1080, W0=3840, H0=2160):
    return t.replace('{W}', str(W)).replace('{H}', str(H)).replace('{W0}', str(W0)).replace('{H0}', str(H0))

LPC = 'fmtc_resample(w={w}, h={h}, kernel="impulse", impulse=[' + LPK + '], kovrspl=16, cnorm=true)'
def lp(w, h): return LPC.replace('{w}', w).replace('{h}', h)
def lpchain(post):
    return {'h': lp('{W}', '{H0}'), 'v': lp('{W0}', '{H}') + post + SPLIT, 'full': lp('{W}', '{H}') + post + SPLIT}
INTER['LinProg + weave'] = lpchain('')
INTER['LinProg + 9-tap field filter'] = lpchain(GC9)
INTER['LinProg + Blur(0,1)'] = lpchain('.Blur(0, 1)')
INTER['LinProg -> 583 lines + SincLin2'] = {'h': lp('{W}', '{H0}'),
    'v': lp('{W0}', '583') + '.SincLin2Resize({W0}, {H})' + SPLIT, 'full': lp('{W}', '583') + '.SincLin2Resize({W}, {H})' + SPLIT}
INTER['LinProg + Blur(0,0.5)'] = lpchain('.Blur(0, 0.5)')
INTER['LinProg H + Spline36 V + 9-tap field filter'] = {'h': lp('{W}', '{H0}'), 'v': 'Spline36Resize({W0}, {H})' + GC9 + SPLIT,
    'full': lp('{W}', '{H0}') + '.Spline36Resize({W}, {H})' + GC9 + SPLIT}

# anti-ringing clamps (content-adaptive: tested as an exception to the fixed-filter rule)
def arc(t, inter=False, **kw):
    """wrap every axis template of recipe t in ARClamp; kw = ARClamp options"""
    o = ''.join(f', {k}={str(v).lower() if isinstance(v, bool) else (chr(34) + v + chr(34) if isinstance(v, str) else v)}' for k, v in kw.items())
    size = {'h': ('{W}', '{H0}'), 'v': ('{W0}', '{H}'), 'full': ('{W}', '{H}')}
    r = {}
    for k, inner in t.items():
        split = inter and ('SeparateFields' in inner or inner.startswith('CudaConvolution')) and k != 'h'
        r[k] = f'ARClamp("""{inner}""", {size[k][0]}, {size[k][1]}{o}, split={str(split).lower()})'
    return r
PROG_AR = {
  'balanced + Doom9 non-ringing (Gauss window)': arc(PROG['balanced, centre grid'], mode='gauss'),
  'balanced + clamp to source 2x2': arc(PROG['balanced, centre grid']),
  'balanced + clamp to source 4x4': arc(PROG['balanced, centre grid'], ex=1, ey=1),
  'Lanczos taps=20 + clamp to source 4x4': arc(PROG['LanczosResize taps=20'], ex=1, ey=1),
}
INTER_AR = {
  'balanced + clamp to source': arc(INTER['balanced (top-left grid)'], True, tl=True, ey=2),
  'Lanczos taps=20 + 9-tap + wide clamp': arc(INTER['Lanczos taps=20 + 9-tap field filter'], True, ex=1, ey=2),
}
PROG.update(PROG_AR); INTER.update(INTER_AR)

# stock resizer of balanced's length (audit 2026-12-31): 36 taps per axis at 2:1, balanced has 34 across / 38 down
PROG['LanczosResize taps=9'] = same('LanczosResize({W}, {H}, taps=9)')
INTER['Lanczos taps=9 + 9-tap field filter'] = {k: v.replace('taps=20', 'taps=9') for k, v in INTER['Lanczos taps=20 + 9-tap field filter'].items()}
