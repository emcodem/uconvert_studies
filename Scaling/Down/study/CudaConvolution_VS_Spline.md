# Downscaling UHD -> HD: CudaConvolution `balanced` and AviSynth's resizers

Open **[CudaConvolution_VS_Spline.html](CudaConvolution_VS_Spline.html)** (images in `images/`). It compares
CudaConvolution `balanced` with AviSynth's Spline36Resize and LanczosResize (taps=9, which has the length of balanced, and
taps=20) for 3840x2160 -> 1920x1080, progressive and interlaced. 23 other recipes were tested and dropped (last section of
the page).

The page gives measurements and an estimate of how visible the differences are. **It sets no limits and names no winner**:
the limits will come from an eye test (clips are made, result open). No decision has been taken yet.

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
- **Filter length**: UHD pixels that go into one HD pixel, per direction.
- **Detail kept**: share of a stripe pattern's contrast that survives, measured at exactly 0.9 of the limit, across
  (vertical stripes) / down.
- **Moire**: what is left of patterns finer than 1.1 times the HD limit, in % of the pattern. Across on a circular zone
  plate, down on a hyperbolic one; 24 HD pixels at the picture border are left out.
- **First overshoot**, **ringing after it**: at a hard dark-to-white edge, in % of the step, read from the pixel values at
  the worst of 16 edge positions. **Ringing reaches**: the last distance from the edge where the error is above 1 %.

## Candidates, progressive (UHD -> 1080p)

| candidate | filter length (across / down) | detail kept at 0.9 (across / down) | moire (across / down) | first overshoot | ringing after it | ringing reaches |
|---|---|---|---|---|---|---|
| balanced, centre grid | 34 / 38 | 0.87 / 0.35 | 1.16 / 0.07 % | 9.8 % | 4.8 % | 5.0 px |
| balanced, top-left grid | 34 / 38 | 0.87 / 0.35 | 1.17 / 0.06 % | 9.0 % | 4.5 % | 4.9 px |
| LanczosResize taps=9 | 36 / 36 | 0.93 / 0.93 | 1.15 / 0.92 % | 9.8 % | 5.0 % | 5.1 px |
| LanczosResize taps=20 | 80 / 80 | 1.00 / 1.00 | 0.22 / 0.13 % | 10.0 % | 5.3 % | 8.0 px |
| Spline36Resize | 12 / 12 | 0.64 / 0.64 | 11.2 / 9.19 % | 7.4 % | 1.5 % | 2.3 px |

Overshoot, ringing and reach: the worse of across and down.

## Candidates, interlaced (UHD 50p -> 1080i25)

Down is inside one field. The field filter removes vertical detail near the limit on purpose (against line twitter), so
detail is given across only.

| candidate | filter length, across | detail kept at 0.9, across | moire, across | first overshoot (across / down) | ringing after it (across / down) | line flicker | Kell factor |
|---|---|---|---|---|---|---|---|
| balanced (top-left grid) | 34 | 0.87 | 0.90 % | 6.9 / 4.9 % | 3.6 / 0.3 % | 19.5 % | 0.60 |
| Lanczos taps=9 + 9-tap field filter | 36 | 0.93 | 0.84 % | 9.8 / 4.6 % | 5.0 / 0.2 % | 20.7 % | 0.60 |
| Lanczos taps=20 + 9-tap field filter | 80 | 1.00 | 0.16 % | 10.0 / 4.6 % | 5.3 / 0.3 % | 20.7 % | 0.59 |
| Spline36 + 9-tap field filter | 12 | 0.64 | 8.63 % | 7.4 / 4.7 % | 1.5 / 0.4 % | 19.9 % | 0.60 |

## Where the candidates sit among resizers of every length

LanczosResize can be set to any length, so it shows what length alone buys. The candidates are sorted in by their length.

| filter | length | detail kept at 0.9 | moire: left of patterns at 1.0-1.1x the limit | at 1.1-1.5x | above 1.5x | first overshoot | ringing after it | ringing reaches |
|---|---|---|---|---|---|---|---|---|
| **Spline36Resize** | 12 | 0.64 | 36.9 % | 13.7 % | 0.32 % | 7.4 % | 1.5 % | 2.3 px |
| LanczosResize taps=3 | 12 | 0.68 | 39.5 % | 13.7 % | 0.88 % | 8.2 % | 1.9 % | 2.3 px |
| LanczosResize taps=4 | 16 | 0.72 | 37.5 % | 9.57 % | 0.38 % | 8.8 % | 3.4 % | 2.4 px |
| LanczosResize taps=5 | 20 | 0.78 | 35.7 % | 6.74 % | 0.32 % | 9.3 % | 4.0 % | 3.3 px |
| LanczosResize taps=6 | 24 | 0.82 | 33.8 % | 4.72 % | 0.16 % | 9.5 % | 4.5 % | 4.1 px |
| LanczosResize taps=7 | 28 | 0.86 | 31.9 % | 3.22 % | 0.16 % | 9.7 % | 4.7 % | 4.1 px |
| LanczosResize taps=8 | 32 | 0.90 | 30.2 % | 2.13 % | 0.11 % | 9.7 % | 4.9 % | 5.0 px |
| **balanced, across** | 34 | 0.87 | 24.7 % | 1.42 % | 0.11 % | 9.8 % | 4.8 % | 5.0 px |
| **LanczosResize taps=9** | 36 | 0.93 | 28.7 % | 1.41 % | 0.08 % | 9.8 % | 5.0 % | 5.1 px |
| **balanced, down** | 38 | 0.35 | 0.95 % | 0.09 % | 0.05 % | 8.8 % | 3.8 % | 4.7 px |
| LanczosResize taps=10 | 40 | 0.95 | 27.4 % | 0.94 % | 0.14 % | 9.8 % | 5.1 % | 5.1 px |
| LanczosResize taps=12 | 48 | 0.99 | 25.1 % | 0.60 % | 0.09 % | 9.9 % | 5.2 % | 6.1 px |
| LanczosResize taps=14 | 56 | 1.01 | 23.4 % | 0.53 % | 0.03 % | 9.9 % | 5.2 % | 7.0 px |
| LanczosResize taps=16 | 64 | 1.01 | 22.0 % | 0.42 % | 0.04 % | 9.9 % | 5.3 % | 7.1 px |
| **LanczosResize taps=20** | 80 | 1.00 | 20.1 % | 0.27 % | 0.07 % | 10.0 % | 5.3 % | 8.0 px |

- **balanced, across** is close to a LanczosResize of its length: overshoot, ringing and the moire from 1.1 times the limit
  on are those of taps=8 to 9. Its cut sits a little lower: detail at 0.9 as taps=7 to 8 (0.87), and less left of the
  patterns just above the limit (24.7 %, as taps=12 to 14).
- **balanced, down** is as long as LanczosResize taps=9 to 10 but spends its length differently: it starts to cut at
  about 0.75 of the limit (0.35 left at 0.9) and in return leaves 0.95 % of the patterns just above the limit, where every
  LanczosResize leaves 20 to 40 %.
- **Spline36Resize** is close to LanczosResize taps=3, with a little less detail and less ringing.

## What the measurements say

- **Spline36** leaves by far the most of what is too fine for HD: 11.2 % across, against 1.16 % and less for the others.
  It also keeps the least detail across at 0.9 (0.64). Its ringing is the weakest and the shortest: 1.5 % after the first
  overshoot, over after 2.3 HD pixels.
- **balanced and LanczosResize taps=9 are nearly the same filter across**: the same length, the same moire (1.16 and
  1.15 %), the same overshoot and ringing. Lanczos keeps a little more detail at 0.9 (0.93 against 0.87); balanced leaves
  a little less of the patterns just above the limit (24.7 against 28.7 % at 1.0 to 1.1 times the limit, which the moire
  column does not count).
- **Down, balanced goes its own way**: it keeps 0.35 at 0.9, where Spline36 keeps 0.64 and LanczosResize taps=9 0.93, and
  it leaves the least of all above the limit (0.07 % against 0.92 % for LanczosResize taps=9). Less detail near the limit,
  bought with less moire.
- **LanczosResize taps=20** keeps the most detail (1.00) and leaves the least moire across (0.22 %). Its ringing is as
  strong as that of the other sharp filters (5.3 %) but reaches further: 8 HD pixels against 5. It is by far the longest
  filter.
- **The first overshoot** at a hard edge is 9.8 to 10.0 % for the three sharp filters and 7.4 % for Spline36. After a sharp
  upscaler it is about 10 % for all four; the ringing after it stays smaller for Spline36.
- **Interlaced**: balanced (top-left grid) and the 9-tap field filter treat the fields the same way (Kell factor 0.59 to
  0.60). Down, the four are nearly alike (line flicker 19.5 to 20.7 %); they differ across, in the same way as the
  progressive resizers.

## How visible are the differences?

A percentage of moire, of halo and of lost detail cannot be compared with each other: they are shares of different things
and show at different fineness, where the sensitivity of the eye differs by a factor of ten and more. The page therefore
gives an estimate in one unit, the detection threshold of the eye (1 = just detectable under ideal conditions, 2 to 3 =
visible if you look for it, above 10 = obvious). Display: gamma 2.4, 100 cd/m2 white, every HD pixel shown as a square.
Fine texture: stripes that swing 10 % of the full range around mid-grey. Each cell: at 3.2 / at 1.6 picture heights
(2.6 m / 1.3 m from a 65-inch screen).

| effect | Spline36Resize | balanced, across | balanced, down | LanczosResize taps=9 | LanczosResize taps=20 |
|---|---|---|---|---|---|
| false pattern (moire) from stripes at 1.1-1.5 times the HD limit | 1.8 / 11 | 0.3 / 2.0 | 0.0 / 0.1 | 0.2 / 1.6 | 0.0 / 0.2 |
| false pattern from stripes at 1.0-1.1 times the limit | 2.7 / 16 | 2.1 / 14 | 0.1 / 0.6 | 2.4 / 16 | 1.9 / 13 |
| stripes at 0.9 of the limit: how visible they stay (5.0 / 36 if nothing is lost) | 3.2 / 23 | 4.3 / 31 | 1.7 / 12 | 4.6 / 33 | 5.0 / 36 |
| coarse false pattern on those stripes | 1.4 / 1.9 | 2.5 / 3.6 | 0.4 / 0.6 | 2.8 / 4.0 | 3.3 / 4.8 |
| ripple after the first overshoot at a full black-to-white edge (upper bound) | 1.0 / 6.7 | 3.2 / 22 | 2.5 / 17 | 3.3 / 22 | 3.5 / 24 |

- At the usual viewing distance for HD (3.2 picture heights) the differences between the candidates are near the limit of
  what the eye detects. At half that distance they are visible, and the picture decides which one shows.
- Just above the limit the sharp filters are alike (1.9 to 2.7 thresholds); only balanced down, which cuts earlier,
  removes that part.
- Keeping stripes close to the limit has a price of its own: on a pixel display they beat against the pixel grid, and the
  gamma of the display turns the beat into a coarse false pattern. It grows with the square of the contrast kept, so the
  sharpest filter shows it most. No downscaler can avoid it except by removing the stripes.
- Test patterns exaggerate: at full contrast the same estimate gives 35 thresholds for the moire of Spline36.
- Limits of the estimate: one still pattern on a plain background; masking, colour, noise and motion are left out. The
  ringing row is an upper bound. The signal is not rounded to 10 or 8 bit: the false pattern balanced leaves from stripes
  with a 10 % swing (1.42 %) is 0.6 of one 10-bit code value, so on a picture without noise the rounding removes or
  distorts part of it. Contrast sensitivity after P. G. J. Barten (1999). **Not confirmed by eye.**

### The eye test

Five clips (made by `ladder.py`). Each shows the same picture six times, and one fault differs between the six tiles, in
steps, while everything else stays the same. The steps are in the units of the page, so the step that is just visible
from a given distance is a limit for that distance. The order of the steps is shuffled (blind).

| clip | steps | where the candidates are |
|---|---|---|
| moire from stripes at 1.1-1.5 times the HD limit, % left | 0 / 1.5 / 3 / 6 / 12 / 24 | LanczosResize taps=20 0.27, balanced 1.42 across / 0.09 down, LanczosResize taps=9 1.41, Spline36 13.7 |
| moire from stripes at 1.0-1.1 times the limit, % left | 0 / 2.5 / 5 / 10 / 20 / 40 | balanced down 0.95, LanczosResize taps=20 20.1, balanced across 24.7, LanczosResize taps=9 28.7, Spline36 36.9 |
| detail: contrast kept at 0.9 of the limit | 1.00 / 0.85 / 0.65 / 0.50 / 0.35 / 0.00 | LanczosResize taps=20 1.00, LanczosResize taps=9 0.93, balanced 0.87 across / 0.35 down, Spline36 0.64 |
| first overshoot at hard edges, nothing ringing after it, % of the step | 0 / 2.5 / 5 / 7.5 / 10 / 15 | pixel values: Spline36 7.4, the others 9.0 to 10.0; after a sharp upscaler 9.6 to 11.5 for all |
| ringing after a first overshoot of 10 %, % of the step | 0 / 1.5 / 3 / 5 / 7.5 / 10 | Spline36 1.5, the others 4.5 to 5.3 |

Moire and detail are changed on the spectrum of the UHD picture (two camera crops and fine moving patterns). For overshoot
and ringing the kernel of LanczosResize taps=9 is split into the part that draws the edge, the first overshoot and the
ringing after it, and one part is scaled alone, on a graphic with text, lines and a slow crawl. One block of the graphic
is light grey on dark grey (80 % on 20 %), so that both sides of the halo lie inside the range every display shows; at
full white and black a display that cuts there hides the part beyond. The step sizes were checked with the measurements
of the page. The clips are uncompressed: a ProRes copy weakened the faintest moire steps.

Result: open. The clips are too large for the repository.

## After the next scaler

The pixels are samples of a signal. The next scaler, for example a UHD TV that scales HD up, computes new pixels between
them, and there the picture can go higher than any HD pixel. How much depends on that scaler, so the HD result was scaled
up 2x again with three common filters; the last column is the ideal (sinc) reconstruction, which no real scaler uses.
Worst of 16 edge positions, the worse of across and down.

First overshoot:

| candidate | HD pixels as they are | after bilinear | after bicubic | after Lanczos3 | ideal (sinc) |
|---|---|---|---|---|---|
| balanced, centre grid | 9.8 % | 6.1 % | 10.8 % | 10.6 % | 10.0 % |
| balanced, top-left grid | 9.0 % | 5.6 % | 10.1 % | 11.5 % | 10.8 % |
| LanczosResize taps=9 | 9.8 % | 6.1 % | 10.8 % | 10.5 % | 10.0 % |
| LanczosResize taps=20 | 10.0 % | 6.1 % | 10.9 % | 10.6 % | 10.0 % |
| Spline36Resize | 7.4 % | 5.2 % | 9.6 % | 9.6 % | 9.5 % |

Ringing after it:

| candidate | HD pixels as they are | after bilinear | after bicubic | after Lanczos3 | ideal (sinc) |
|---|---|---|---|---|---|
| balanced, centre grid | 4.8 % | 2.9 % | 4.1 % | 6.2 % | 5.2 % |
| balanced, top-left grid | 4.5 % | 2.8 % | 4.0 % | 5.4 % | 6.0 % |
| LanczosResize taps=9 | 5.0 % | 3.0 % | 4.3 % | 6.3 % | 5.4 % |
| LanczosResize taps=20 | 5.3 % | 3.1 % | 4.5 % | 6.4 % | 5.5 % |
| Spline36Resize | 1.5 % | 1.1 % | 1.8 % | 3.8 % | 4.6 % |

Ringing reaches:

| candidate | HD pixels as they are | after bilinear | after bicubic | after Lanczos3 | ideal (sinc) |
|---|---|---|---|---|---|
| balanced, centre grid | 5.0 px | 3.9 px | 4.8 px | 5.3 px | 10.0 px |
| balanced, top-left grid | 4.9 px | 4.0 px | 5.0 px | 5.0 px | 9.4 px |
| LanczosResize taps=9 | 5.1 px | 4.3 px | 5.3 px | 5.3 px | 11.1 px |
| LanczosResize taps=20 | 8.0 px | 5.3 px | 6.3 px | 7.3 px | 11.1 px |
| Spline36Resize | 2.3 px | 2.3 px | 2.6 px | 2.9 px | 10.1 px |

- The first overshoot evens out: with bicubic or Lanczos3 it is 9.6 % for Spline36 and 10.1 to 11.5 % for the others.
- The ringing does not: with each of the three upscalers Spline36 keeps the weakest ringing (1.1 to 3.8 % against 2.8 to
  6.4 %) and the shortest reach. Only the ideal reconstruction brings the candidates level.
- The hard edge of the UHD source itself overshoots by 14 % when it is reconstructed the ideal way.

## Tested, not kept

- **Anti-ringing clamp** (each HD pixel limited to the darkest and brightest UHD pixel around it): it removes the halo on
  the pixel values only. Between the pixels the overshoot is still 9.7 % (10.0 % without the clamp, Lanczos taps=20), the
  width of an edge changes four times as much with its position (0.49 against 0.12 HD pixels), so moving edges may pulse
  (not checked by eye), and it decides per pixel.
- **DTL's filters** (UserDefined2Resize, SinPowerResize, LinProgResize) allow one stronger overshoot and let almost nothing ring
  after it. That works: between the pixels UserDefined2 b=80 c=-20 s=4 rings 0.7 % and ends after 2.5 HD pixels (balanced 5.2 %,
  10 pixels). The price is fine detail (0.14 left at 0.9 of the HD limit, LinProgResize 0.51, balanced 0.87 across and 0.35 down) and a larger
  first overshoot (12.5 %, balanced 10.0 %).
- **The other recipes** (Lanczos3, other interlace routes): in the same table on the page, with the numbers and the reason.
- **The bad sides, shown**: the page has curves and pictures of each fault next to a filter that was kept (too soft, moire,
  halo, uneven edges with the clamp, line twitter), and good and bad sides with a test card for every dropped recipe.
- **An idea for later**: a 20-tap kernel computed with DTL's linear programming method on the signal between the pixels. Detail
  like Spline36 (1.02 / 0.65 at 0.7 / 0.9), moire 1.38 % instead of 11.2 %, halo between the pixels 9.2 % (Spline36 9.5 %);
  more halo and ringing on the pixel values (8.9 / 4.8 %, Spline36 7.4 / 1.5 %) and more coarse moire (1.40 %, Spline36 0.32 %).
  Test patterns only, no pictures, not interlaced.

## Signal range (EBU R 103 v3.0)

Halo is in % of the edge's own step, so whether it leaves the legal range depends on the step: an edge that ends at
white or black carries its overshoot beyond it. R 103 ranges, for Y and R, G, B alike: nominal 0 to 100 %
(8 bit 16-235), preferred -5 to 105 % (5-246), total -6.8 to 109 % (1-254, beyond it the signal clips).
Tolerance: up to 1 % of the picture may overshoot the nominal range into the headroom, and up to 1 % may be outside
the preferred range (R 103 states the 1 % for the preferred range; for the nominal range the same figure is applied
here). The total range and the no-video codes beyond it (8 bit 0 and 255) have no tolerance: exact limits.
All levels here are pixel values, as rendered or after the R 103 filter, not the signal between the pixels.
The page grades each level in four steps: nominal, within 1 % of the nominal range (-1 to 101 %), in the headroom,
outside preferred or clipped. The ranges are R 103's; the 1 % level margin is the grading of this study.

| candidate | full black-to-white edge: highest / lowest | after the R 103 filter | real picture: Y outside preferred |
|---|---|---|---|
| source (UHD) | | | none |
| balanced, centre grid | 109.8 / -9.8 % (clips) | 100.9 / -0.9 % | 0.10 % |
| balanced, top-left grid | 109.0 / -8.9 % (clips) | 100.7 / -0.6 % | 0.11 % |
| LanczosResize taps=9 | 109.8 / -9.8 % (clips) | 100.7 / -0.7 % | 0.099 % |
| LanczosResize taps=20 | 110.0 / -10.0 % (clips) | 100.7 / -0.7 % | 0.10 % |
| Spline36Resize | 107.4 / -7.4 % (clips below black) | 101.1 / -1.1 % | 0.058 % |

- Every candidate leaves the preferred range on a full-swing edge (limit: 5 % overshoot per step; clipping from
  about 9 %, 7 % on the black side).
- Measured the R 103 way nothing fails: its measurement filter averages the halo away, and the pixels concerned are far
  below the 1 % of the picture R 103 tolerates.
- Real picture: one frame, "park dancers" with the news graphic; share of the pixels, source against output.
- R 103 advises against legalising before all processing is done, so no clip to the nominal range is proposed.

## EBU Tech 3384

EBU Tech 3384 describes one test pattern for scalers and interlacers and what to expect on each part of it. **It sets no
limits and recommends no filter**; its only numbers are the grating frequencies, the levels and "about 0.7x" as the
traditional Kell factor. The page measures every statement with our ScalerChart / ScalerAnalyze filters and gives the
numbers. Values outside ScalerAnalyze's default limits are marked; those limits are our own choice, not yet confirmed by
eye, and no verdict of the EBU.

- The chart's edges all lie on the border of two HD pixels, where the stock resizers happen to show almost nothing:
  LanczosResize taps=20 reads 1.0 % overshoot there and 10.0 % at the worst position, LanczosResize taps=9 1.1 % and
  9.8 %, Spline36 1.7 % and 7.4 %. balanced reads 5.4 % (centre grid) and 9.0 % (top-left grid) at the same position,
  although its worst position (9.8 %) is no higher than that of the Lanczos resizers. So a small number in the chart's
  ringing and overshoot columns is no proof of a small halo.
- Aliasing: Spline36 leaves 17 % of the gratings from 121 % of the limit on.
- Kell factor: all interlaced candidates measure 0.59 to 0.60, chosen by eye on one clip; a weave without vertical
  filtering reads 1.0.

## What the page shows

- **The candidates compared**: the tables above, without marks for good or bad, and the Lanczos series.
- **How visible are the differences?**: the estimate above and the eye test.
- One folded section per question: fine detail, moire (zone plates, moire made visible x8), halo at hard edges (pixel
  values, after real upscalers, ideal reconstruction), signal range against EBU R 103, interlaced output (Kell factor,
  line flicker), EBU Tech 3384 statement by statement.
- **The candidates one by one**: good and bad sides and test cards.
- **Tested, not kept**: the clamp and the 23 dropped recipes, with the reason and the faults shown.

The EBU Tech 3384 test chart was built from the document's text by our own generator; the pattern files EBU offers
were not used.

Camera crops (castle wall, dancers): frame 160 of the EBU UHD-1 test sequence "park dancers", courtesy of the EBU.

## Code

- Study scripts (patterns, recipes, measurements, visibility estimate, eye-test clips, computed kernels, EBU checks):
  [../tools](../tools/README.md)
- ScalerChart / ScalerAnalyze, AviSynth+ and VapourSynth filters that draw the EBU Tech 3384 chart and check a scaler
  against every statement of the document: [../../../tools/ScalerChart](../../../tools/ScalerChart/README.md)

## Open decisions

1. The limits: which amount of moire, lost detail, overshoot and ringing is visible, from which distance (eye test).
2. Progressive filter: balanced, LanczosResize (taps=9 or taps=20) or Spline36.
3. Interlaced recipe: the same choice, plus the field filter.
4. Picture borders with the long filters: not checked on pictures.
5. Other downscale ratios: separate study.
