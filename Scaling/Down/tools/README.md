# Downscale study scripts

The scripts behind the measurements of [../study/CudaConvolution_VS_Spline.html](../study/CudaConvolution_VS_Spline.html).
Python 3 with numpy; renders go through AviSynth+ and ffmpeg.

| file | what it does |
|---|---|
| `testpat.py` | our test patterns (EBU Tech 3384 style chart, circular and hyperbolic zone plates), computed in floating point |
| `recipes.py` | every filter / interlace recipe of the study as AviSynth+ calls |
| `ar.avsi` | the anti-ringing clamp (`ARClamp`) used by the clamp recipes |
| `sa_run.py` | runs every recipe through ScalerChart -> recipe -> ScalerAnalyze (filters in `tools/ScalerChart`) |
| `ebu3384.py` | the hand-made EBU Tech 3384 measurements, on our chart (`gen`) or on EBU's own pattern files |
| `r103.py` | EBU R 103 signal range: levels next to a full black-to-white edge, and share of a real picture outside the nominal / preferred / total range, source against output |
| `lpsearch.py` | kernel search with DTL's LinProgResize solver (https://github.com/DTL2020/LinProgResize) |
| `linprog/*.json` | DTL's example kernel and the low-ringing kernel found by `lpsearch.py` |
| `grid_top_left.json` | CudaConvolution preset: `balanced` on the top-left sample grid |

Plugins are found through environment variables, or by name on the search path:
`CUDACONV_DLL` (mvtools CudaConvolution), `FMTCONV_DLL` (fmtconv), `FFMS2_DLL` (ffms2), `SCALERCHART_DLL`,
`LINPROG_PY` (DTL's `lp_resize_*.py`). `r103.py picture` needs the EBU UHD-1 test sequence "park dancers" (not part of this
repository): set `R103_CLIP`. `ebu3384.py 1080|2160` needs EBU's pattern files, which are not part of this
repository: download them from EBU and set `EBU3384_1080` / `EBU3384_2160`.
