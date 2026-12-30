# Downscaling UHD -> HD: which filter to use

Open **[CudaConvolution_VS_Spline.html](CudaConvolution_VS_Spline.html)** (images in `images/`). It is a measured,
side-by-side comparison of downscale filters and interlace recipes for 3840x2160 -> 1920x1080, progressive and
interlaced. No decision has been taken yet.

Other downscale ratios are not covered: a first check showed that detail and moire carry over to other ratios, but the
halo and the clamp do not, so they need a study of their own.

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
  lines stay above 1 %. Both, and the EBU 3384 checks, read the pixel values; for the signal between the pixels see
  "Halo between the pixels".
- **Clamp NxM**: after the resize, each HD pixel is limited to the darkest and brightest UHD pixel in an NxM window
  around it. It removes the halo on the pixel values, not in the signal between the pixels, and decides per pixel; all
  other recipes are fixed filters.

## Candidates, progressive (UHD -> 1080p)

| candidate | detail at 0.9 (across / down) | moire | halo (pixel values) | ringing reaches | EBU 3384 fails |
|---|---|---|---|---|---|
| balanced + clamp 4x4 | 0.85 / 0.35 | 1.1 % | 0.0 % | 0.5 px | none |
| balanced, centre grid | 0.86 / 0.35 | 1.1 % | 9.8 % | 5.0 px | ringing, overshoot, cross ringing |
| balanced, top-left grid | 0.86 / 0.35 | 1.1 % | 9.0 % | 4.8 px | overshoot |
| Lanczos taps=20 + clamp 4x4 | 0.95 / 0.95 | 0.2 % | 0.0 % | 0.5 px | none |
| LanczosResize taps=20 | 1.00 / 1.00 | 0.2 % | 10.0 % | > 8 px | none |
| LinProg low-ringing (aimed at balanced) | 0.73 / 0.73 | 1.2 % | 7.8 % | 5.5 px | overshoot |
| Spline36Resize | 0.64 / 0.64 | 10.8 % | 7.4 % | 2.0 px | aliasing, top gratings, zone-plate moire |

## Candidates, interlaced (UHD 50p -> 1080i25)

Detail down is low for every recipe on purpose: the field filter removes vertical detail near the limit against line
twitter.

| candidate | detail at 0.9 (across) | moire | halo (pixel values) | ringing reaches | line flicker | EBU 3384 fails |
|---|---|---|---|---|---|---|
| balanced (top-left grid) | 0.86 | 0.9 % | 6.9 % | 4.3 px | 19.5 % | overshoot, ringing, cross ringing |
| balanced (top-left grid) + clamp 3x7 per field | 0.86 | 0.9 % | 0.0 % | 0.8 px | 21.9 % | none |
| Lanczos taps=20 + 9-tap field filter | 1.00 | 0.2 % | 10.0 % | > 8 px | 20.7 % | ringing, overshoot, cross ringing (+ colour fringe*) |
| Lanczos taps=20 + 9-tap field filter + clamp 4x6 per field | 0.95 | 0.2 % | 0.0 % | 1.0 px | 22.6 % | (colour fringe*) |
| Spline36 + 9-tap field filter | 0.64 | 8.3 % | 7.4 % | 2.5 px | 19.9 % | 1080i bandwidth, ringing, overshoot, cross ringing, zone-plate moire (+ colour fringe*) |

\* colour fringe: a fault of the test recipe (its field filter runs on luma only), not of the method.

## Halo between the pixels

The pixels are samples of a signal. Scaling again, D/A conversion or a waveform monitor that interpolates shows that
signal also between the pixels, where it can go higher than any pixel. The clamp limits the pixel values only: after an
ideal (sinc) reconstruction the overshoot is nearly as large as without it.

| filter | pixel values | reconstructed | with clamp 4x4: pixel values | with clamp 4x4: reconstructed |
|---|---|---|---|---|
| Spline36Resize | 7.4 % | 9.5 % | 0.0 % | 8.5 % |
| balanced, centre grid | 9.8 % | 10.0 % | 0.0 % | 9.4 % |
| LanczosResize taps=20 | 10.0 % | 10.0 % | 0.0 % | 9.7 % |

A 1-D calculation, not a measurement on rendered pictures: a black-to-white step scaled 2:1, worst of 16 edge
positions, in % of the step; balanced: the worse of across and down. Not calculated for the other recipes and the
per-field clamps (interlaced).

## What the measurements say

- No fixed filter wins all three of detail, moire and halo. Best fixed filter per category, progressive: detail and
  moire LanczosResize taps=20, halo Spline36Resize. Interlaced: detail and moire Lanczos taps=20 + 9-tap field filter,
  halo and line flicker balanced (top-left grid).
- Spline36 is the only candidate with clear moire (fine regular patterns: brick, fabric, grilles, small print).
- On paper Lanczos taps=20 leads over balanced: more detail (across and down), less moire, about the same halo, and it
  passes every EBU 3384 check. Its price: its faint ringing reaches more than 8 HD pixels from a hard edge
  (balanced about 5), and it is a long filter (80 UHD pixels per HD pixel and axis). Not yet judged by eye.
- The clamp removes the halo of either filter on the pixel values and keeps detail and moire about as they were. The
  signal between the pixels still overshoots by 8.5-9.7 % (without the clamp 9.5-10.0 %), and the clamp decides per pixel.

## Signal range (EBU R 103 v3.0)

Halo is in % of the edge's own step, so whether it leaves the legal range depends on the step: an edge that ends at
white or black carries its overshoot beyond it. R 103 ranges, for Y and R, G, B alike: nominal 0 to 100 %
(8 bit 16-235), preferred -5 to 105 % (5-246), total -6.8 to 109 % (1-254, beyond it the signal clips).
Tolerance: up to 1 % of the picture may overshoot the nominal range into the headroom, and up to 1 % may be outside
the preferred range (R 103 states the 1 % for the preferred range; for the nominal range the same figure is applied
here). The total range and the no-video codes beyond it (8 bit 0 and 255) have no tolerance: exact limits.
All levels here are pixel values, as rendered or after the R 103 filter, not the signal between the pixels: there a
full edge exceeds 105 % even with the clamp (see "Halo between the pixels").
The page grades each level in four steps: nominal, within 1 % of the nominal range (-1 to 101 %), in the headroom,
outside preferred or clipped. The 1 % level margin is the grading of this study, not a figure from R 103.

| candidate | full black-to-white edge: highest / lowest | after the R 103 filter | real picture: Y outside preferred |
|---|---|---|---|
| source (UHD) | | | none |
| balanced + clamp 4x4 | 100.0 / 0.0 % | 100.0 / 0.0 % | none |
| balanced, centre grid | 109.8 / -9.8 % (clips) | 100.9 / -0.9 % | 0.10 % |
| balanced, top-left grid | 109.0 / -8.9 % (clips) | 100.7 / -0.6 % | 0.11 % |
| Lanczos taps=20 + clamp 4x4 | 100.0 / 0.0 % | 100.0 / 0.0 % | none |
| LanczosResize taps=20 | 110.0 / -10.0 % (clips) | 100.7 / -0.7 % | 0.10 % |
| LinProg low-ringing (aimed at balanced) | 107.8 / -7.8 % (clips below black) | 101.3 / -1.3 % | 0.078 % |
| Spline36Resize | 107.4 / -7.4 % (clips below black) | 101.1 / -1.1 % | 0.058 % |

- Every fixed candidate leaves the preferred range on a full-swing edge (limit: 5 % overshoot per step; clipping from
  about 9 %, 7 % on the black side). The pixel values of the clamp variants stay inside the nominal range.
- Measured the R 103 way nothing fails: its measurement filter averages the halo away, and the pixels concerned are far
  below the 1 % of the picture R 103 tolerates.
- Real picture: one frame, "park dancers" with the news graphic; share of the pixels, source against output.
- R 103 advises against legalising before all processing is done, so no clip to the nominal range is proposed.

## What the page shows

- **Which filter to use**: the candidate tables above, graded green / yellow / red, and what they mean.
- One folded section per question: fine detail, moire (zone plate, moire made visible x8), halo at hard edges,
  signal range against EBU R 103, interlaced output (Kell factor, line flicker), EBU Tech 3384 statement by statement.
- **All recipes**: good and bad sides and test cards for every filter measured, including the ones that are not
  candidates (Lanczos3, UserDefined2, SinPowerResize, DTL's LinProgResize example kernel, other interlace routes).
- **Side studies**: the anti-ringing clamp (window size, a Doom9 variant) and DTL's computed kernels.

The EBU Tech 3384 test chart was built from the document's text by our own generator; the pattern files EBU offers
were not used.

Camera crops (castle wall, dancers): frame 160 of the EBU UHD-1 test sequence "park dancers", courtesy of the EBU.

## Code

- Study scripts (patterns, recipes, clamp, LinProg kernels, EBU checks): [../tools](../tools/README.md)
- ScalerChart / ScalerAnalyze, AviSynth+ and VapourSynth filters that draw the EBU Tech 3384 chart and check a scaler
  against every statement of the document: [../../../tools/ScalerChart](../../../tools/ScalerChart/README.md)

## Open decisions

1. Progressive filter: balanced, LanczosResize taps=20, or one of them with the clamp.
2. Interlaced recipe: the same choice, plus the field filter.
3. Is the long, faint ringing of Lanczos taps=20 visible on graphics and text (eye test)? Picture borders not checked.
4. Clamp: keep it to the study or use it (it decides per pixel and limits only the pixel values).
5. Other downscale ratios: separate study.
