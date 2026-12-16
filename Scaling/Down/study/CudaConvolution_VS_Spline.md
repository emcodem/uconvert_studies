# Downscaling: CudaConvolution vs Spline and other AviSynth+ resizers

Open **[CudaConvolution_VS_Spline.html](CudaConvolution_VS_Spline.html)** (images in `images/`). It is a measured,
side-by-side comparison of video downscalers and interlace recipes, made to choose the downscale filter of UConvert.
No decision has been taken yet.

## Directions

| direction | source | output | factor |
|---|---|---|---|
| UHD &rarr; 1080p, progressive | 3840x2160 | 1920x1080 | 2 |
| UHD 50p &rarr; 1080i25, interlaced | 3840x2160 50p | 1920x1080 25i (TFF) | 2, no frame-rate conversion |

Interlacing = `AssumeTFF().SeparateFields().SelectEvery(4, 0, 3).Weave()` after the vertical filter. Today UConvert
has two paths: interlaced output at an integer factor on the GPU is scaled and interlaced in one CudaConvolution call
(former `balanced` tables); everything else (non-integer ratios, frame-rate conversion, 4:2:0, progressive output,
crop, CPU) runs Spline36 and then a 9-tap field filter.

## Filters

- CudaConvolution `balanced`, centre grid and top-left grid; the former balanced tables (factor 2)
- Spline36Resize, LanczosResize (3 taps) and taps=20
- UserDefined2Resize (default, and b=80 c=-20), SinPowerResize p=2.5 and p=2
- Interlaced recipes: Spline36 + weave (no field filter), Spline36 + 9-tap field filter, Lanczos taps=20 + 9-tap,
  Spline36 + Blur(0,1), and two UserDefined2 -> 583 lines + SincLin2 routes (the recipes recommended on Doom9)

All renders: AviSynth+, CPU, luma 16 bit.

## Test material

- News graphic (text, small print, bars, boxes) drawn at high resolution; a zone plate up to the UHD limit
- Castle bricks and a dancer from a UHD camera clip: EBU UHD-1 test sequence "park dancers", frame 160
- Knitted mesh from a real UHD clip, and stripes too fine for HD, for the "moire in motion" view

## What the page shows

- **Good and bad sides**: one row per filter with the same test card scaled by it (2x, pixels not smoothed): bricks,
  zone plate (false rings = aliasing, early fading = lost detail), news graphic (halos). "Moire in motion" pans a
  card by one UHD pixel per frame; for interlaced rows field by field, and "fields at 50 per second" shows line twitter.
- **Halo at a hard edge**: edge strips and the worst halo per filter.
- **How to read the numbers**, then **progressive** and **interlaced** result tables, each with an eye test (dancers).

## Main results

Progressive, UHD -> 1080p (response at 0.5 / 0.7 / 0.9 of the HD Nyquist limit, 1.00 = all; aliasing = strongest
leftover above 1.1x; halo = edge overshoot mean / worst, %):

| recipe | H response | V response | aliasing | H halo | V halo |
|---|---|---|---|---|---|
| balanced, centre grid | 1.00 / 1.00 / 0.86 | 1.00 / 0.99 / 0.35 | 0.033 | 5.7 / 9.8 | 7.1 / 8.8 |
| balanced, top-left grid | 1.00 / 1.00 / 0.86 | 1.00 / 0.99 / 0.35 | 0.034 | 6.9 / 7.0 | 8.9 / 9.0 |
| Spline36Resize | 0.99 / 0.90 / 0.64 | same | 0.280 | 4.6 / 7.4 | 4.5 / 7.4 |
| LanczosResize (3) | 1.01 / 0.93 / 0.67 | same | 0.289 | 5.0 / 8.2 | 4.9 / 8.2 |
| LanczosResize taps=20 | 1.00 / 1.00 / 1.00 | same | 0.006 | 5.6 / 10.0 | 5.5 / 10.0 |

- Spline36 and Lanczos3 alias strongly (0.28-0.29): moire visible in the "moire in motion" view.
- Lanczos taps=20 has the cleanest response and the most ringing among the non-sharpening filters (10 %).
- `balanced` vertical is softer at 0.9 (0.35) than horizontal (0.86) and rings about 9 %.

Interlaced, UHD 50p -> 1080i25 (H response at 0.5 / 0.9; V frame response at 0.3 / 0.5 / 0.7; field alias = detail
between 0.55 and 1x frame Nyquist still inside one field, i.e. line twitter; flicker = field difference at a hard
edge, %):

| recipe | H resp | V frame | field alias | H halo | V halo (per field) | flicker |
|---|---|---|---|---|---|---|
| balanced (top-left grid) | 1.00 / 0.86 | 0.95 / 0.69 / 0.29 | 0.54 | 6.9 / 7.0 | 3.6 / 4.9 | 19.5 |
| former balanced tables (factor 2) | 1.00 / 0.84 | 0.95 / 0.70 / 0.30 | 0.55 | 7.0 / 7.0 | 3.6 / 4.7 | 19.7 |
| Spline36 + weave (no field filter) | 0.99 / 0.64 | 1.00 / 0.99 / 0.90 | 0.98 | 4.6 / 7.4 | 2.7 / 7.4 | 40.1 |
| Spline36 + 9-tap (separate path) | 0.99 / 0.64 | 0.95 / 0.69 / 0.27 | 0.54 | 4.6 / 7.4 | 3.4 / 4.7 | 19.9 |
| Lanczos taps=20 + 9-tap | 1.00 / 1.00 | 0.95 / 0.70 / 0.30 | 0.55 | 5.6 / 10.0 | 3.2 / 4.6 | 20.7 |
| Spline36 + Blur(0,1) | 0.99 / 0.64 | 0.79 / 0.50 / 0.19 | 0.37 | 4.6 / 7.4 | 0.4 / 1.1 | 15.3 |

- All recipes with a field filter keep about 0.54 field alias and 20 % flicker; no field filter doubles the flicker.
- The UserDefined2 -> 583 lines routes remove twitter but are very soft vertically (0.12 / 0.07 at 0.5).
- Blur(0,1) has the least flicker of the sharp-H recipes (15 %) but V 0.50 at 0.5.

## Open decisions

No decision has been taken for downscaling yet.

1. Scaler for progressive output (UConvert separate path): Spline36 (today) / Lanczos taps=20 / balanced.
2. Scaler for interlaced output: Spline36 / Lanczos taps=20 / balanced (one filter for scale and field low-pass).
3. Change the progressive vertical filter of `balanced` (softer at 0.9, about 9 % halo)? The horizontal one?
4. Field filter strength: keep 9-tap level (about 20 % flicker, 0.54 field alias) or softer (Blur-like)?
5. If taps=20 wins: GPU cost at UHD -> HD, behaviour at picture and pillarbox edges.
6. Not measured: HD -> 720p / 576p progressive and HD -> 576i (non-integer ratios).
