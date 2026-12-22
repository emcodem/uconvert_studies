# The "Kell factor about 0.7" of §2.2.1: what it means for G4, and an experiment

Status: done (2026-12-21). Result: G4 defaults changed from 0.6-0.8 to 0.55-0.70 (`kell_lo`, `kell_hi`); G5 uses
the same upper limit.

## What the document says

§2.2.1: an interlacing filter reduces vertical bandwidth below horizontal, "traditionally to about 0.7 (Kell
factor)". No tolerance, no method and no content are given.

## Why the number needs a footnote

1. **The Kell factor is not a filter target.** Kell's factor (1934) describes how much of a scanned picture's line
   count is seen as vertical detail: about 70 %, because a stripe pattern near the line limit shows at full contrast,
   half contrast or as grey depending on where it lands on the lines. It is a property of sampling and viewing.
   Interlaced flicker (line twitter) is a separate effect: detail near the line limit sits in one field but not the
   next, so it flickers at the frame rate. The usual cure is a vertical low-pass before interlacing, sometimes
   called the "interlace factor". The document merges the two into one number.
2. **"0.7 of what" depends on the conversion.**
   - 1080p to 1080i: only the vertical direction is filtered. The H response never falls to 50 % up to the output
     limit, so G4 takes the limit (100 %) as the H point. The ratio is then the frequency where V falls to 50 %, as
     a fraction of the frame-line limit: ratio 0.7 means the filter is at 50 % at 0.35 cycles per frame line.
   - 2160p to 1080i: both directions are filtered, and the ratio is a true V / H ratio of two 50 % points.
3. **How much a given ratio flickers depends on the content.** Drone footage carries a lot of fine horizontal
   detail (rows, edges, tree lines), the worst case for twitter. See the measurement below.
4. **Our production interlacer measures 0.60** on the chart (0.5985 on the 1080p chart, 0.601 on the 2160p
   chart). It was tuned by eye on drone footage as the point where flicker becomes acceptable. Seen from that
   footage, 0.7 already lies on the flicker side.
5. **The gratings reach only 0.81 from a 1080p chart.** The top grating is at 80.8 % of the 1080 limit, so a weaker
   filter never falls to 50 % on the gratings. G4 then takes the V 50 % point from the still (left) end of the VT
   zone plate, which sweeps up to the line limit: a least-squares fit of the plate's known phase in windows of 16
   lines (`v50_zone_pct`, `v50_from` = "zone plate"). Checked against the exact responses of the sweep filters:
   within 0.0012 from 0.40 to 0.92 (for example exact 0.8720, G4 0.8723), and within 0.002 of the gratings where
   both apply. Only a filter that stays above 50 % up to the line limit reads 1.0 ("no vertical filtering").

## Experiment

Script: `tools/kell_sweep.py <clip> [--render N] [--start F]`. Results: `build/kell/sweep.json`, viewing clips
`build/kell/*.mov`, side-by-side viewer `build/kell/compare_bob.avs`.

- **Filter family:** 9-tap Hann-windowed sinc, vertical only, cut-off fc swept from 0.20 to 0.50 cycles per frame
  line in steps of 0.01.
- **Chart:** ScalerChart 1080p, each filter, then two frames woven into one 1080i frame; ScalerAnalyze G4 ratio.
  The ratio follows the cut-off almost exactly: ratio ≈ 2 x fc (0.30 gives 0.599, 0.35 gives 0.701, 0.40 gives
  0.797); 0.41 and above read 1.0 (point 5).
- **Footage:** a 1080p29.97 drone clip (1021 frames, every 10th measured), each filter closest to 0.55, 0.60, 0.65,
  0.70, 0.75 and 0.80, plus no filter. Both fields of each output frame come from the same picture, so any
  field-to-field difference is twitter of still detail, without motion.
- **Measure:** vertical amplitude spectrum of the luma (Hann window over the 1080 lines, averaged over columns and
  frames), RMS per band, in % of the unfiltered clip. Line twitter lives in the top bands; visible vertical detail
  lower down.

A simpler "field difference" measure (mean |bottom line − mean of the top lines around it|) turned out to be the
same number as the vertical second difference when both fields come from one picture: it falls exactly as fast as
sharpness and cannot tell twitter from detail. The spectrum can.

| G4 ratio | fc | 0.05-0.15 | 0.15-0.25 | 0.25-0.35 | 0.35-0.45 | 0.45-0.50 |
|---|---|---|---|---|---|---|
| 0.559 | 0.28 | 100.3 | 85.5 | 45.1 | 9.2 | 0.9 |
| **0.599** | 0.30 | 100.8 | 90.9 | 54.4 | 14.4 | 0.8 |
| 0.640 | 0.32 | 100.7 | 94.7 | 63.5 | 20.9 | 1.3 |
| 0.701 | 0.35 | 100.4 | 98.5 | 75.8 | 32.3 | 5.0 |
| 0.759 | 0.38 | 99.9 | 99.9 | 85.8 | 45.0 | 13.2 |
| 0.797 | 0.40 | 99.6 | 100.0 | 90.8 | 53.9 | 21.7 |
| 1.000 (no filter) | - | 100 | 100 | 100 | 100 | 100 |

Band columns: RMS amplitude in % of the unfiltered clip; band limits in cycles per frame line (0.5 = the line
limit). Bold: the production interlacer's ratio.

What the numbers say:
- Up to 0.25 cycles per line (half the line limit) every variant keeps 85-100 % of the detail. The variants differ
  in the top two bands.
- From 0.60 to 0.70, what reaches the field-rate flicker band (0.45-0.50) grows six-fold (0.8 % to 5.0 %), and
  the band below it more than doubles (14 % to 32 %). At 0.80 the top band keeps 22 %.
- In exchange, 0.70 keeps 76 % instead of 54 % in 0.25-0.35, the band that reads as vertical sharpness.

## Limits of the experiment

- One clip and one filter family. Other filter shapes trade the bands differently at the same 50 % point.
- Both fields come from one picture, so the clips show twitter of still detail only. A real 1080p to 1080i
  conversion with motion adds field-to-field motion on top.
- The spectrum shows how much detail reaches the flicker band, not how visible that flicker is; viewing distance,
  display and deinterlacer decide that.

## Viewing verdict and defaults

Viewed as 0.60 | 0.70 | 0.80 | no filter, bobbed to field rate (`build/kell/compare_bob.avs`):

- Every variant flickers a little on this footage, 0.60 included.
- Up to 0.70 may be acceptable, but it is hard to tell: flicker is left.
- Removing all flicker on this footage would remove so much vertical detail that the picture becomes too soft.
- Our production converter is designed to give useful output on any input. Its 0.60 is the setting that keeps
  flicker low enough on worst-case footage like this while keeping usable sharpness.

Defaults, from this:

| Limit | Old | New | Why |
|---|---|---|---|
| `kell_hi` (G4, G5) | 0.8 | 0.7 | the document's value is the upper edge of acceptable on detailed footage; 0.8 passes 22 % of the finest detail into the flicker band, 0.7 passes 5 % |
| `kell_lo` (G4) | 0.6 | 0.55 | 0.60 is the recommended setting, so it must pass with room for the spread between charts (the same filter reads 0.5985 and 0.601); lower ratios get soft quickly (0.56 keeps 45 % of the detail at 0.25-0.35 cycles per line, 0.60 keeps 54 %) |

A system tuned for one kind of content can move these with `limits="kell_lo=... kell_hi=..."`.
