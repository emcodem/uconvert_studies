# Upscaling: CudaConvolution vs Spline and other AviSynth+ resizers

Open **[CudaConvolution_VS_Spline.html](CudaConvolution_VS_Spline.html)** (images in `images/`). It is a measured,
side-by-side comparison of video upscalers, made to choose the upscale filter of UConvert.

## Directions

| switch on the page | source | output | factor |
|---|---|---|---|
| 576p &rarr; 1080p | 720x576, 16:9 anamorphic, BT.601 | 1920x1080 | 2.67 H, 1.875 V |
| 720p &rarr; 1080p | 1280x720 | 1920x1080 | 1.5 |
| 1080p &rarr; 2160p | 1920x1080 | 3840x2160 | 2 |

All progressive. SD is converted from BT.601 to BT.709 after the scaler with the same call for every filter
(`z_ConvertFormat`, 4:4:4 16 bit), so colour does not differ between filters.

## Filters

- CudaConvolution `balanced` (one long windowed sinc for every upscale), centre grid and top-left grid
- Spline36Resize, Spline64Resize
- LanczosResize taps 3, 20 and 64 (taps=64 = the long sinc recommended on Doom9 for upscaling; used as the near-ideal
  reference)
- BicubicResize b=0 c=0.5 and default (1/3, 1/3)
- SinPowerResize and UserDefined2Resize: downscale filters, shown with numbers only (no pictures)

All renders: AviSynth+, CPU, 16 bit.

## What the page shows

- **Good and bad sides**: one row per filter with the same test card scaled by it (1:1, zoom 2x, and a pan of one
  source pixel per frame that shows shimmer). The card: a news graphic (text, small print, bars, thin boxes, diagonal
  lines) drawn at high resolution and reduced to the source size, a zone plate up to 0.95 of the source limit, a
  Siemens star, and a castle wall and a dancer from a UHD camera clip (EBU UHD-1 test sequence "park dancers",
  frame 160). The "original" is the same card made directly at the output size.
- **Halo at a hard edge**: edge and 1-px line response curves, edge strips with the halo enlarged, overshoot and how
  far the ringing reaches.
- **Detail and imaging**: how much fine source detail survives, and the leftover of the source pixel grid (imaging),
  over frequency.
- **Side by side**: 7 crops at 3x with blink, and "difference x4" against LanczosResize taps=64 with the RMS
  difference.
- **All numbers**: one table per direction.

## Main results (576p -> 1080p unless noted)

| filter | detail at 0.7 / 0.9 of the source limit | imaging at 0.7 / 0.9 | overshoot | ripple 5-8 / 8-12 px from the edge |
|---|---|---|---|---|
| balanced, centre grid | 1.00 / 0.87 | 0.001 / 0.08 | 13.5 % | 6.9 / 3.9 % |
| LanczosResize taps=64 | 1.00 / 1.00 | 0.000 / 0.001 | 14.1 % | 7.6 / 5.0 % |
| **Spline36Resize** | 0.90 / 0.65 | 0.10 / 0.33 | 10.4 % | 2.1 / 0 % |
| Spline64Resize | 0.92 / 0.67 | 0.08 / 0.31 | 10.6 % | 2.8 / 0.5 % |
| BicubicResize b=0 c=0.5 | 0.81 / 0.61 | 0.19 / 0.38 | 7.4 % | 0 / 0 % |

- The long sinc filters (balanced, Lanczos 20 / 64) keep all detail and leave no pixel-grid traces, but ring far:
  faint double contours beside text and graphics.
- Spline36 / Spline64 ring less and much shorter (gone after about 2 source pixels). Their cost, slightly softer
  finest detail and a faint pixel-grid ghost near the source limit, only shows on test patterns: on camera pictures
  they differ from the near-ideal filter by about 1-2 levels RMS (8 bit).
- The same holds at 720p and at 1080p -> 2160p, with smaller differences.

## Decision (2026-12-17)

UConvert keeps **Spline36Resize** for upscaling in all directions: less and much shorter ringing than the long sinc
filters, and its downsides are not visible on real material. Spline64Resize measures practically the same (a little
more detail, a hair more ringing); Spline36 stays because it is already the setting.
