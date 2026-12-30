# ScalerChart and ScalerAnalyze

Two filters in one plugin, for AviSynth+ and VapourSynth, for testing video scalers and interlacers with the
patterns of EBU Tech 3384 ("Test Patterns - Scaling and Interlacing 1080p & 2160p",
https://tech.ebu.ch/publications/tech3384):

- **ScalerChart** (source filter) draws every element of the document at any size and frame count: 10 / 12 / 14 /
  16-bit integer or 32-bit float, 4:4:4 / 4:2:2 / 4:2:0, BT.709 limited range. Every sample is computed in double
  precision and rounded once; no 8-bit steps, no dither.
- **ScalerAnalyze** takes the scaler's output of that chart, measures every statement of the document and gives
  pass / fail with the measured numbers: frame properties, a JSON or text report, and optionally an overlay picture.

[CHECKLIST.md](CHECKLIST.md) lists every statement of the document, the chart element, how it is measured, the pass
rule and where our chart deliberately differs from the document's files (and why).
[docs/chart_guide/index.html](docs/chart_guide/index.html) is a picture of the chart with every test area
marked, what the document asks for there and how ScalerAnalyze judges it (open it in a browser;
`tools/render_chart_png.py` renders its picture).

## Building

CMake 3.16 or later and a C++17 compiler. One DLL / shared object serves both hosts.

Windows (Visual Studio build tools, Ninja):

```
build.cmd
```

`build.cmd` sets up the x64 compiler environment (pass another `vcvars64.bat` path as the argument if needed), configures
`build/` once and builds at low priority. The result is `build/ScalerChart.dll`.

Linux / other:

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

The result is `build/ScalerChart.so` (builds without warnings with GCC 15; not yet run in a Linux host). The build uses strict floating point (`/fp:precise`, `-ffp-contract=off`,
no fast-math): the chart is bit-identical across hosts and platforms only with these.

Loading: AviSynth+ `LoadPlugin("ScalerChart.dll")` (or the auto-load folder); VapourSynth
`core.std.LoadPlugin("ScalerChart.dll")`, namespace `scaler`. AviSynth+ 3.7.3 or later (frame properties);
VapourSynth API 4.

## ScalerChart

| AviSynth+ | VapourSynth | Default | Meaning |
|---|---|---|---|
| `ScalerChart(...)` | `core.scaler.Chart(...)` | | |
| `width`, `height` | same | 3840, 2160 | frame size; any size from 16, even where the subsampling needs it |
| `mode` | same | `"chart"` | `"chart"`: the full test chart; `"zone"`: circular zone plate over the frame; `"hyper"`: hyperbolic zone plate; `"edges"`: hard edges and thin lines at 16 positions between two pixels, both directions |
| `length` | same | 50 | frames |
| `fps_num`, `fps_den` | `fpsnum`, `fpsden` | 50, 1 | frame rate |
| `bits` | same | 16 | 10, 12, 14, 16 (integer) or 32 (float) |
| `subsampling` | same | `"444"` | `"444"`, `"422"`, `"420"`; chroma left-sited, 4:2:0 between lines |
| `period` | same | 100 | zone / hyper: frames per cycle of the start phase |

Layout (units of width / 1920, so 1 unit is 1 pixel at 1080p and 2 pixels at 2160p): four crosses (black, white,
and two with a thin inner line) on mid grey, four colour squares (white and the BT.709 primaries, with small squares
of the others inside), 12 horizontal and 12 vertical sine gratings, band k at k x 6.73 % of the chart's own limit
(the even bands are the document's Table 1), and the moving vertical-temporal zone plate (0 to 0.5 cycles per
1080 line upwards, 0 to 25 Hz to the right at 50 frames/s). Details and positions: CHECKLIST.md, "Chart layout".

Levels are 10-bit codes in this README whatever the bit depth: black 64, grey 512, white 940. Integer formats hold
`code x 2^(bits - 10)`. Float follows each host's own convention:

| Host | Y | Cb, Cr |
|---|---|---|
| AviSynth+ | code / 1020 | (code - 512) / 1020 |
| VapourSynth | (code - 64) / 876 | (code - 512) / 896 |

Frame properties: `_ColorRange` 1 (limited), `_Matrix`, `_Primaries`, `_Transfer` 1 (BT.709), `_FieldBased` 0,
`_ChromaLocation` 0 (left) when subsampled, `ScalerChart_Mode`; VapourSynth also `_DurationNum` / `_DurationDen`.

## ScalerAnalyze

Put it right after the scaler under test, on a clip made from ScalerChart (or from a file of it):

```
# AviSynth+: 2160p chart to 1080i, one frame is enough to get the report
ScalerChart(length=8)
MyScaler(1920, 1080)                     # the system under test, output woven fields
ScalerAnalyze(interlaced=true, report="out.json", text="out.txt", overlay=true)
```

```python
# VapourSynth
c = core.scaler.Chart(length=8)
out = my_scaler(c)
res = core.scaler.Analyze(out, report='out.json')
print(res.get_frame(0).props['SA_Failed'])
```

The analyzer reads the first frames it needs (8 source frames for the chart, 2 for zone / hyper / edges; an interlaced
output frame holds two source frames), computes the report once, writes the files and attaches the properties to
every frame. The picture passes through unchanged unless `overlay` is set.

| AviSynth+ | VapourSynth | Default | Meaning |
|---|---|---|---|
| clip | `clip` | | the scaler's output: planar YUV or Y, any bit depth, any subsampling |
| `src_width`, `src_height` | same | 3840, 2160 | size of the chart the output was made from |
| `mode` | same | `"chart"` | the chart's mode: `"chart"`, `"zone"`, `"hyper"`, `"edges"` |
| `period` | same | 100 | the chart's period (zone / hyper) |
| `source` | same | none | the source clip itself (for example a decoded chart file); without it the analyzer generates the chart |
| `src_subsampling` | same | as the clip | chroma of the generated source: `"444"`, `"422"`, `"420"` (when the scaler was fed a different format than it outputs) |
| `interlaced` | same | false | the output frames are woven fields |
| `tff` | same | true | top field first |
| `frames` | same | 8 / 2 | source frames to measure |
| `temporal` | same | false | the system is meant to filter temporally (changes Z3's rule) |
| `report` | same | none | JSON report path |
| `text` | same | none | text report path |
| `match` | same | none | a previous JSON report: every number is compared with it (row X1) |
| `overlay` | same | false | draw the result list and the grating plots into the free areas of the picture |
| `limits` | same | none | changed pass limits, `"name=value name=value"` (below) |

The conversion is recognised from the sizes: 2160p to 1080p, 2160p to 1080i, 1080p to 1080i, 1080p to 2160p;
anything else is measured and reported as "other".

### Pass limits

Where the document gives a number, the rule uses it. Where it gives only a direction ("significant reduction",
"little or no aliasing") the limit is a proposed default; all can be changed with `limits`:

| Name | Default | Rows | Meaning |
|---|---|---|---|
| `passband_lo`, `passband_hi` | 90, 110 | R3, M1 | passband response, % |
| `alias_from`, `alias_max` | 115, 2 | G2 | bands from this % of the output limit keep at most this % |
| `up_min`, `up_image_max` | 95, 2 | G3 | upscaling: every band at least, every image at most, % |
| `kell_lo`, `kell_hi` | 0.55, 0.7 | G4, G5 | V / H ratio of the 50 % points; set by a viewing test on footage, see [docs/kell_factor.md](docs/kell_factor.md) |
| `h_min` | 95 | G6 | 1080p to 1080i: horizontal response, every band, % |
| `vroll_lo`, `vroll_hi` | 3, 5 | G6 | first Table-1 grating below 90 % vertically |
| `twitter_max` | 25 | G8 | interlaced: V response at the 80.8 % band, % |
| `ring_max`, `ring_len_max` | 5, 4 | C2, C4, C6 | ringing % of the step; ring length, output pixels |
| `thin_lo`, `thin_hi` | 80, 115 | C5 | inner-line contrast, % |
| `flicker_max` | 25 | C7 | line flicker at horizontal edges, % of the step |
| `vt_dv_max` | 0.02 | Z3 | onset difference left - right, cycles per frame line |
| `chroma_offset_max` | 0.25 | K2 | chroma timing, output pixels |
| `chroma_mismatch_max` | 5 | K2 | luma vs luma predicted from chroma, % |
| `chroma_ring_max` | 10 | K3 | chroma ringing, % of the step |
| `level_tol`, `colour_tol` | 1, 1 | U3, U6 | levels, codes; colours, % of R'G'B' |
| `zp_alias_max`, `zp_alias2_max`, `zp_twit_max` | 2, 2, 40 | M2, M3 | moire plates, % |
| `match_grat`, `match_ring`, `match_px`, `match_zone`, `match_other` | 2, 1, 0.1, 0.03, 1 | X1 | match tolerances |

### Frame properties

| Property | Type | Content |
|---|---|---|
| `SA_Pass` | int | 1 when no row failed |
| `SA_Failed` | string | failed row IDs, comma-separated |
| `SA_Conversion` | string | for example `2160p to 1080i` |
| `SA_Report` | string | the whole JSON report |
| `SA_<ID>` | int | result of row `<ID>` (CHECKLIST.md): 1 pass, 0 fail, -1 info, -2 n/a |
| `SA_<ID>_<name>` | float array / string | every number of the row, for example `SA_G7_h` (12 values), `SA_K2_dx` |

AviSynth+ scripts can read them at script level, for example
`current_frame = 0` then `propGetString(last, "SA_Failed")`.

### Report format

JSON, UTF-8:

```
{
  "tool": "ScalerAnalyze", "format": "1",
  "conversion": "2160p to 1080i",
  "chart_mode": ..., "chart_size": ..., "source": ..., "output_size": ..., "scan": ..., "output_frames_measured": ...,
  "thresholds": { "passband_lo": 90, ... },
  "summary": { "pass": n, "fail": n, "info": n, "na": n, "failed": ["C7", ...] },
  "rows": [
    { "id": "G2", "section": "2.2.1", "title": "...", "result": "pass", "rule": "...", "note": "...",
      "values": { "alias_h": 0.21, "alias_v": 0.11 } },
    ...
  ],
  "prototype": { ... }
}
```

`result` is `pass`, `fail`, `info` (reported, not judged) or `n/a` (does not apply to this conversion, or nothing to
measure). Values are numbers, arrays or strings. `prototype` holds the numbers in the form and rounding of the
earlier study (gratings, crosses, double lines, chroma, VT plate; for zone / hyper the moire split), for comparison
with older results. The text report has the same content, one row per block.

The overlay draws the row list (green pass, red fail, white info) into the free strip right of the gratings, and bar
plots of the H and V grating responses below the zone plate.

## Tests

The tests need Python with numpy (and the vapoursynth module for the VapourSynth parts) and an ffmpeg that reads
AviSynth+ scripts; run them with `python -I`. `SCALERCHART_DLL` overrides the plugin path.

```
python -I tests/test_vs.py                  # VapourSynth: every row with controlled cases
python -I tests/test_avs.py                 # AviSynth+: properties, cross-host identity, controlled cases
python -I tests/test_chart_identity.py      # needs SCALERCHART_PROTO: bit identity with the prototype generator
python -I tests/test_reference_results.py   # needs SCALERCHART_PROTO: the reference results, every recipe
```

CHECKLIST.md, "Tests", says which test covers what.
