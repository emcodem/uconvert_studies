# Downscaling UHD -> HD: which filter to use

Open **[CudaConvolution_VS_Spline.html](CudaConvolution_VS_Spline.html)** (images in `images/`). It is a measured,
side-by-side comparison of CudaConvolution `balanced`, Spline36 and a long Lanczos for 3840x2160 -> 1920x1080, progressive and
interlaced. 23 other recipes were tested and dropped (last section of the page). No decision has been taken yet.

Other downscale ratios are not covered: a first check showed that detail and moire carry over to other ratios, but the
halo does not, so they need a study of their own.

## Directions

| direction | source | output | factor |
|---|---|---|---|
| UHD -> 1080p, progressive | 3840x2160 | 1920x1080 | 2 |
| UHD 50p -> 1080i25, interlaced | 3840x2160 50p | 1920x1080 25i (TFF) | 2, no frame-rate conversion |

## Terms

- **HD limit**: the finest pattern 1920x1080 can hold, one pixel light, one pixel dark. Numbers like 0.9 are
  fractions of it (0.9 = stripes 1.1 HD pixels wide).
- **Detail kept**: share of a stripe pattern's contrast that survives, across (vertical stripes) / down.
- **Moire**: what is left of patterns too fine for HD, on a circular zone plate.
- **Halo**: overshoot next to a hard edge, worst direction. **Ringing reaches**: how far from the edge the echo
  lines stay above 1 %. Both, and the EBU 3384 checks, read the pixel values (the checks at one edge position only); for the signal between the pixels see
  "Halo between the pixels".

## Candidates, progressive (UHD -> 1080p)

| candidate | detail at 0.9 (across / down) | moire | halo (pixel values) | ringing reaches | EBU 3384 fails |
|---|---|---|---|---|---|
| balanced, centre grid | 0.86 / 0.35 | 1.1 % | 9.8 % | 5.0 px | ringing, overshoot, cross ringing |
| balanced, top-left grid | 0.86 / 0.35 | 1.1 % | 9.0 % | 4.8 px | overshoot |
| LanczosResize taps=20 | 1.00 / 1.00 | 0.2 % | 10.0 % | 8.0 px | none |
| Spline36Resize | 0.64 / 0.64 | 10.8 % | 7.4 % | 2.0 px | aliasing, top gratings, zone-plate moire |

## Candidates, interlaced (UHD 50p -> 1080i25)

Detail down is low for every recipe on purpose: the field filter removes vertical detail near the limit against line
twitter.

| candidate | detail at 0.9 (across) | moire | halo (pixel values) | ringing reaches | line flicker | EBU 3384 fails |
|---|---|---|---|---|---|---|
| balanced (top-left grid) | 0.86 | 0.9 % | 6.9 % | 4.3 px | 19.5 % | overshoot, ringing, cross ringing |
| Lanczos taps=20 + 9-tap field filter | 1.00 | 0.2 % | 10.0 % | 8.0 px | 20.7 % | ringing, overshoot, cross ringing (+ colour fringe*) |
| Spline36 + 9-tap field filter | 0.64 | 8.3 % | 7.4 % | 2.5 px | 19.9 % | 1080i bandwidth, ringing, overshoot, cross ringing, zone-plate moire (+ colour fringe*) |

\* colour fringe: a fault of the test recipe (its field filter runs on luma only), not of the method.

## Halo between the pixels

The pixels are samples of a signal. The next scaler, for example a UHD TV that scales HD up, computes new
pixels from that signal, also between the old ones, where it can go higher than any pixel. There all
candidates are close together (measured after an ideal, sinc, reconstruction).

| candidate | overshoot: pixel values | reconstructed | ringing after it: pixel values | reconstructed | ringing reaches: pixel values | reconstructed |
|---|---|---|---|---|---|---|
| balanced, centre grid | 9.8 % | 10.0 % | 4.8 % | 5.2 % | 5.0 px | 10.0 px |
| balanced, top-left grid | 9.0 % | 10.8 % | 4.5 % | 6.0 % | 4.9 px | 9.4 px |
| LanczosResize taps=20 | 10.0 % | 10.0 % | 5.3 % | 5.5 % | 8.0 px | 11.1 px |
| Spline36Resize | 7.4 % | 9.5 % | 1.5 % | 4.6 % | 2.3 px | 10.1 px |

Measured on the rendered output: a hard step, worst of 16 edge positions within one HD pixel, the worse of across and
down, in % of the step. The hard edge of the UHD source itself overshoots by 14 % when it is reconstructed the same way.
Interlaced, inside one field, the overshoot down is about 13 % for all three candidates. The page also has the values in
linear light and how much an edge changes its width with its position.

## What the measurements say

- No filter wins all three of detail, moire and halo. Best per category, progressive: detail and
  moire LanczosResize taps=20, halo Spline36Resize. Interlaced: detail and moire Lanczos taps=20 + 9-tap field filter,
  halo and line flicker balanced (top-left grid).
- Spline36 is the only candidate with clear moire (fine regular patterns: brick, fabric, grilles, small print).
- On paper Lanczos taps=20 leads over balanced: more detail (across and down), less moire, about the same halo. Its
  price: its faint ringing reaches 8 HD pixels from a hard edge on the pixel values (balanced 5), and it is a long filter
  (80 UHD pixels per HD pixel and axis). Not yet judged by eye.
- That Lanczos taps=20 passes every EBU 3384 check says little about its halo: the checks read the pixels at one edge
  position, where it overshoots by 1.0 %; at the worst position it is 10.0 % (Spline36: 1.7 % and 7.4 %). ScalerAnalyze
  now also reports the signal between the pixels (row C8, no limit yet): 9.4 % and 8.9 %.
- Spline36's shorter ringing holds on the pixel values only; reconstructed it reaches as far as that of Lanczos taps=20.

## Tested, not kept

- **Anti-ringing clamp** (each HD pixel limited to the darkest and brightest UHD pixel around it): it removes the halo on
  the pixel values only. Between the pixels the overshoot is still 9.7 % (10.0 % without the clamp, Lanczos taps=20), the
  width of an edge changes four times as much with its position (0.49 against 0.12 HD pixels), so moving edges may pulse
  (not checked by eye), and it decides per pixel.
- **DTL's filters** (UserDefined2Resize, SinPowerResize, LinProgResize) allow one stronger overshoot and let almost nothing ring
  after it. That works: between the pixels UserDefined2 b=80 c=-20 s=4 rings 0.7 % and ends after 2.5 HD pixels (balanced 5.2 %,
  10 pixels). The price is fine detail (0.15 left at 0.9 of the HD limit, LinProgResize 0.50, balanced 0.86 across and 0.35 down) and a larger
  first overshoot (12.5 %, balanced 10.0 %).
- **The other recipes** (Lanczos3, other interlace routes): in the same table on the page, with the numbers and the reason.
- **The bad sides, shown**: the page has curves and pictures of each fault next to a filter that was kept (too soft, moire,
  halo, uneven edges with the clamp, line twitter), and good and bad sides with a test card for every dropped recipe.
- **An idea for later**: a 20-tap kernel computed with DTL's linear programming method on the signal between the pixels. Detail
  like Spline36 (1.02 / 0.65 at 0.7 / 0.9), moire 1.4 % instead of 10.8 %, halo between the pixels 9.2 % (Spline36 9.5 %);
  more halo and ringing on the pixel values (8.9 / 4.8 %, Spline36 7.4 / 1.5 %) and more coarse moire (1.5 %, Spline36 0.3 %).
  Test patterns only, no pictures, not interlaced.

## Signal range (EBU R 103 v3.0)

Halo is in % of the edge's own step, so whether it leaves the legal range depends on the step: an edge that ends at
white or black carries its overshoot beyond it. R 103 ranges, for Y and R, G, B alike: nominal 0 to 100 %
(8 bit 16-235), preferred -5 to 105 % (5-246), total -6.8 to 109 % (1-254, beyond it the signal clips).
Tolerance: up to 1 % of the picture may overshoot the nominal range into the headroom, and up to 1 % may be outside
the preferred range (R 103 states the 1 % for the preferred range; for the nominal range the same figure is applied
here). The total range and the no-video codes beyond it (8 bit 0 and 255) have no tolerance: exact limits.
All levels here are pixel values, as rendered or after the R 103 filter, not the signal between the pixels: there a
full edge reaches about 110 % with every progressive candidate (see "Halo between the pixels").
The page grades each level in four steps: nominal, within 1 % of the nominal range (-1 to 101 %), in the headroom,
outside preferred or clipped. The 1 % level margin is the grading of this study, not a figure from R 103.

| candidate | full black-to-white edge: highest / lowest | after the R 103 filter | real picture: Y outside preferred |
|---|---|---|---|
| source (UHD) | | | none |
| balanced, centre grid | 109.8 / -9.8 % (clips) | 100.9 / -0.9 % | 0.10 % |
| balanced, top-left grid | 109.0 / -8.9 % (clips) | 100.7 / -0.6 % | 0.11 % |
| LanczosResize taps=20 | 110.0 / -10.0 % (clips) | 100.7 / -0.7 % | 0.10 % |
| Spline36Resize | 107.4 / -7.4 % (clips below black) | 101.1 / -1.1 % | 0.058 % |

- Every candidate leaves the preferred range on a full-swing edge (limit: 5 % overshoot per step; clipping from
  about 9 %, 7 % on the black side).
- Measured the R 103 way nothing fails: its measurement filter averages the halo away, and the pixels concerned are far
  below the 1 % of the picture R 103 tolerates.
- Real picture: one frame, "park dancers" with the news graphic; share of the pixels, source against output.
- R 103 advises against legalising before all processing is done, so no clip to the nominal range is proposed.

## What the page shows

- **Which filter to use**: the candidate tables above, graded green / yellow / red, and what they mean.
- One folded section per question: fine detail, moire (zone plate, moire made visible x8), halo at hard edges,
  signal range against EBU R 103, interlaced output (Kell factor, line flicker), EBU Tech 3384 statement by statement.
- **The candidates one by one**: good and bad sides and test cards.
- **Tested, not kept**: the clamp and the 23 dropped recipes, with the reason and the faults shown.

The EBU Tech 3384 test chart was built from the document's text by our own generator; the pattern files EBU offers
were not used.

Camera crops (castle wall, dancers): frame 160 of the EBU UHD-1 test sequence "park dancers", courtesy of the EBU.

## Code

- Study scripts (patterns, recipes, computed kernels, EBU checks): [../tools](../tools/README.md)
- ScalerChart / ScalerAnalyze, AviSynth+ and VapourSynth filters that draw the EBU Tech 3384 chart and check a scaler
  against every statement of the document: [../../../tools/ScalerChart](../../../tools/ScalerChart/README.md)

## Open decisions

1. Progressive filter: balanced, LanczosResize taps=20 or Spline36.
2. Interlaced recipe: the same choice, plus the field filter.
3. Is the long, faint ringing of Lanczos taps=20 visible on graphics and text (eye test)? Picture borders not checked.
4. Other downscale ratios: separate study.
