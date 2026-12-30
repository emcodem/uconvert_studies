# EBU Tech 3384 checklist

Every statement and test of EBU Tech 3384, "Test Patterns - Scaling and Interlacing 1080p & 2160p"
(April 2025, typo revision May 2025, https://tech.ebu.ch/publications/tech3384), and how ScalerChart builds it
and ScalerAnalyze measures it. The analyzer is done when every row is implemented and has a test.

The document itself is not part of this repository. Statements are paraphrased here, with their section.

## Conventions

- **Units.** Layout positions are in *layout units*: 1 unit = width / 1920, so a 1080p chart uses pixels and a
  2160p chart uses 2 pixels per unit. Levels are 10-bit codes (black 64, grey 512, white 940), whatever the
  clip's bit depth.
- **Frequencies.** In % of a limit (0.5 cycles per pixel). "Source limit" = the chart's own limit. "Output limit" =
  the limit of the scaler's output grid. A 2160p chart scaled to 1080 has its bands at 2x the % of the output limit.
- **Profile windows** below are given for a 1920 x 1080 output, as in the measurements we reproduce. For other output
  sizes they scale with output width / 1920.
- **Pass rules.** Where the document gives a number, the rule uses it. Where it only gives a direction ("significant
  reduction", "little to no aliasing"), the threshold is a *proposed default*, marked **(default)**. Every
  default is a ScalerAnalyze parameter and is still to be confirmed by eye on real outputs.
- **Prototype field** = the key in the reference results (`ebu3384_gen.json`, `ebu3384_gen1080.json`,
  `zoneplate.json`) that the C++ analyzer must reproduce within rounding for the same input.
- **Status:** `planned`, `implemented`, `tested` (implemented and covered by a test in `tests/`; the tests are listed
  under "Tests" at the end).

## Chart layout (ScalerChart mode `chart`)

| Element | Position (layout units) | Content |
|---|---|---|
| Background | full frame | grey Y 512, Cb = Cr = 512 |
| Cross 1 | centre (225, 225), arms 250 x 18 | black (64), hard edges |
| Cross 2 | centre (525, 225), arms 250 x 18 | white (940), hard edges |
| Cross 3 | centre (225, 525), arms 250 x 18 | black bar with a 4-unit white line inside (double line) |
| Cross 4 | centre (525, 525), arms 250 x 18 | white bar with a 4-unit black line inside (double line) |
| Colour squares | big 250 x 250 at (700, 100) white, (1000, 100) red, (700, 400) blue, (1000, 400) green | small 50 x 50 squares at +50 / +150 inside each: white{black, red, green, blue}, red{white, black, green, blue}, blue{white, red, green, black}, green{white, black, red, blue}; exact BT.709 100 % colours |
| H gratings | x 1300-1450, 12 bands of 75 rows from y 50 | band k (1..12): cos, k x 6.73 % of the source limit, phase 0 at the band's left edge, Y 500 ± 360 (140..860) |
| V gratings | x 1500-1650, same bands | the same frequencies vertically, phase 0 at each band's top row |
| VT zone plate | x 100-1250, y 700-1000 | moving; vertical frequency 0 (bottom) to 0.5 cycles per 1080 line (top), temporal frequency 0 (left) to 25 Hz at 50 frames/s (right), Y 502 ± 438 (64..940) |

Other modes: `zone` (circular zone plate over the full frame, frequency 0 in the centre to the source limit in the
corners, start phase cycling one cycle per `period` frames) and `hyper` (hyperbolic zone plate cos(k x y), the longer
half side reaches the source limit). Both are luma only, Y 502 ± 438.

## Where our chart differs from the document, and why

| ID | Document text | EBU test files | Our chart | Why |
|---|---|---|---|---|
| D1 | §2.2.1: gratings built in pixel units; a 2160p chart scaled to 1080p has them at 2x, above the 1080 limit | 2160p gratings at 6.7-40.4 % of the 2160 limit, i.e. the *same* 13.5-80.8 % of the 1080 limit as the 1080p file. Nothing above the 1080 limit, so no aliasing test | gratings in source pixel units, as the text says. 12 bands at 6.73 % steps: the even bands are exactly Table 1, the odd ones lie in between. From 2160p the bands reach 13.5-161.6 % of the 1080 limit | the text's intent: the upper bands test attenuation and aliasing above the output limit |
| D2 | §2.2.2: zone plate built in picture-height units; 2160p to 1080p gives the same frequencies as native 1080p, up to the 1080p maximum | the opposite of D1: the 1080p plate stops at 0.24 cycles per line (47 % of its frame limit), the 2160p one reaches 0.47 cycles per HD line | vertical axis in 1080-line units at every size, 0 to 0.5 cycles per 1080 line (the 1080 frame limit), 0 to 25 Hz | the text's intent ("to the maximum frequency visible in a 1080p test pattern") |
| D3 | §2.2: 10-bit files | every code is a multiple of 4 (8-bit content in a 10-bit container) | computed in double precision, written as 10 or 16-bit integer or float without steps | exact levels; 8-bit rounding adds about 1.2 codes rms of noise to every grating |
| D4 | flat areas implied | checkerboard dither in flat areas whose 8-bit value is not whole (blue Y 124/128, 2160p white cross 892/896): a small component at the H and V limit | no dither | a flat field must be flat; the dither is exactly the frequency an interlace filter has to remove |
| D5 | §2.2.3: black = code 0, white = 940 | black 64; white 940 at 1080p but about 894 at 2160p | black 64, white 940, grey 512 at every size | code 0 is not a legal video level (EBU R 103 / BT.709 nominal range starts at 64) |
| D6 | §2.2.4: white and the three primaries | colours rounded to 8 bits and a few codes off (red Y 248 instead of 250, green Y 688 instead of 690, green Cb differing between squares) | exact BT.709 100 % primaries, unrounded | exact references for the chroma measurements |
| D7 | §2.2 item 1: "no channel filtering" | cross edges pre-softened (2-sample transitions at each file's own resolution) | hard edges | the document asks for no filtering; ringing is measured against the hard step |
| D8 | Figure 5: double-line crosses | double lines not exactly 2x between files (1080p 3 / 4 rows, 2160p 9 / 10) | 4-unit inner line in an 18-unit bar at every size | same picture at every size |
| D9 | §2.2: 4:2:2 only | 4:2:2 | 4:4:4, 4:2:2 or 4:2:0, chroma point-sampled at the standard sample positions (left, and for 4:2:0 between lines) | to test chroma subsampling separately from scaling. Consequence: a point-sampled chroma edge reconstructs halfway between two chroma samples, half a chroma step before the luma edge; K2 subtracts the source's own offset |

## Rows

### §1 and §1.1: requirements and trade-offs

| ID | § | Statement | Chart element | Measured (how, region) | Pass rule | Prototype field | Status |
|---|---|---|---|---|---|---|---|
| R1 | 1, Fig. 1 | UHD-originated HD carries more energy near the HD limit than HD-originated HD | H and V gratings from a 2160p chart | grating response at the bands nearest the output limit (81, 94, 108 % of the 1080 limit); reported, not judged | none: describes the input. Covered by G2 and G8 | `grat_h`, `grat_v` | tested |
| R2 | 1.1 (1) | trade-off: filter complexity | none | not measurable from the output picture | n/a, listed so the row is not lost | - | n/a |
| R3 | 1.1 (2) | trade-off: image sharpness | gratings | passband: bands below 0.5x the output limit, response in % of band 1 | 90-110 % **(default)** | `grat_h`, `grat_v` | tested |
| R4 | 1.1 (3) | trade-off: ringing on luma and chroma transitions | crosses, colour squares | see C2, C5, K3 | see those rows | - | tested |
| R5 | 1.1 (4) | trade-off: visible aliasing | gratings above the output limit; zone / hyper plates | see G2, M2 | see those rows | - | tested |
| R6 | 1.1 (5) | trade-off: static and dynamic resolution | VT zone plate | gain still (left) vs 25 Hz (right), see Z3 | see Z3 | `zone.still`, `zone.fast` | tested |
| R7 | 1.1 (6) | trade-off: temporal effects | VT zone plate; crosses (interlaced) | temporal spread (Z3), line flicker at horizontal edges (C7), twitter (M3) | see those rows | - | tested |
| R8 | 1.1 | a filter that works for 1080p-originated input may fail on 2160p-originated input | 1080p and 2160p charts | run the same filter on both charts; the report states the chart size it saw | n/a: needs two runs, compared with X1 | - | tested |
| R9 | 1.1 | aliasing already in the signal may be made worse | zone / hyper plates (frequency known everywhere) | alias rms above 1.1x the output limit, see M2 | see M2 | `zoneplate.json` | tested |
| R10 | 1.1 | genres differ (panning sport vs detailed still scenes) | none | not measurable on a chart | n/a | - | n/a |
| R11 | 1.1 | no formal method to describe a filter's output; this pattern is meant to provide one | all | the whole report (JSON, frame properties) in one fixed format | the report is complete: every row of this file is present, and every judged (pass / fail) row carries at least one measured number | - | tested |
| R12 | 1.1 | use with complex videos of the genre | none | outside the chart | n/a | - | n/a |
| X1 | 1.1 | after tuning one filter, tune a second device to closely match the first's output on the pattern | all | ScalerAnalyze `match` = a previous JSON report: every number compared with its counterpart | each difference within its tolerance (gratings 2 points, ringing 1 point, offsets 0.1 px, zone gains 0.03) **(default)** | - | tested |
| X2 | 1.1 | HD and UHD content may need two parameter profiles | 1080p and 2160p charts | as R8 | n/a | - | n/a |
| N1 | 1.1 Note 1 | the document recommends no settings | none | nothing to measure; our pass rules are our own defaults | n/a | - | n/a |
| N2 | 1.1 Note 2 | pictures in the PDF may show aliasing from the PDF itself | none | nothing to measure | n/a | - | n/a |

### §2 and §2.2: conversions and user guidance

| ID | § | Statement | Chart element | Measured (how, region) | Pass rule | Prototype field | Status |
|---|---|---|---|---|---|---|---|
| U1 | 2 | conversions covered: 2160p to 1080p, 2160p to 1080i, 1080p to 1080i (and, in §2.2.1, 1080p to 2160p) | all | the analyzer takes the chart size and the output size, and `interlaced` (woven fields, top field first by default); it picks the rule set from these | pass: one of the four; info: reported as "other" (measured, rows judged where their rule applies) | `inter` | tested |
| U2 | 2.2 (1) | 10-bit YUV 4:2:2, 50 frames/s | whole chart | ScalerChart writes 10 / 16-bit integer or float, 4:4:4 / 4:2:2 / 4:2:0, any rate (default 50) | chart test: format as requested; see D3, D9 | - | tested |
| U3 | 2.2 (1) | levels as EBU R 103 | grey, black, white flat areas; squares | output flat-area medians: background, cross bars, square centres (Y, Cb, Cr), away from edges | within ±1 code (10-bit) of the chart level **(default)**; chart test: exact | - | tested |
| U4 | 2.2 (1) | files can be played at other rates if frames are mapped directly (no temporal interpolation) | VT zone plate (the only moving part) | for each output frame (or field) the source frame whose plate matches best (least squares over the plate's lower half) | the best match is the expected frame: n (progressive), 2n and 2n+1 (interlaced) | - | tested |
| U5 | 2.2 (2) | no channel filtering of the pattern | crosses, squares | chart test: every edge is a single-sample step, every flat area holds one value | exact | - | tested |
| U6 | 2.2 (3) | no format or colour conversion except by the system under test; monitor in BT.709, nominal range | squares, flat areas | as U3, plus the colour squares converted back to R'G'B' (BT.709 matrix) | every square within ±1 % of its R'G'B' value **(default)** | - | tested |

### §2.2.1: horizontal and vertical frequency filtering (gratings)

Measurement as the prototype: per band, rows (H) or columns (V) inside the band with a 22-row margin to the band
edges; a least-squares fit of cos + sin + constant at the band's known frequency, folded into the output's range
(above the output limit only the alias can remain); median over rows every 3 (H, x 1325-1425) or columns every 5
(V, x 1525-1625); in % of band 1. Interlaced: measured on the woven frame. The document's own method (max - min
code values per grating, G9) is reported as well.

| ID | § | Statement | Chart element | Measured (how, region) | Pass rule | Prototype field | Status |
|---|---|---|---|---|---|---|---|
| G1 | 2.2.1, Table 1 | six H and six V sinusoid gratings, linearly rising, top band just below the limit: 13.5, 26.9, 40.4, 53.9, 67.3, 80.8 % | gratings | chart test: frequency of every band by FFT peak; Table 1 bands are bands 2, 4, ... 12 | within 0.05 % of k x 6.73 % (53.84 vs the table's rounded 53.9); see D1 | - | tested |
| G2 | 2.2.1 | 2160p to 1080p: bands above the 1080 limit attenuated; significant reduction of the higher gratings with little or no aliasing | gratings from a 2160p chart | response per band (prototype method) | bands at ≥ 1.15x the output limit (121 % and up) ≤ 2 % **(default)**; band 1-4 (13.5-54 %) 90-110 % (R3). Also applied to "other" progressive downscales | `grat_h`, `grat_v` | tested |
| G3 | 2.2.1 | 1080p to 2160p: no reduction in the higher gratings, little or no aliasing | gratings from a 1080p chart, upscaled | response per band at its frequency in the output; and the image at (output limit x 2 - f), i.e. the mirror of each band about the source limit | every band ≥ 95 % **(default)**; every image ≤ 2 % **(default)** | - (new) | tested |
| G4 | 2.2.1 | an interlacing filter reduces vertical bandwidth below horizontal, traditionally to about 0.7 (Kell factor) | gratings; VT zone plate (still end) | frequency where the H and V responses fall to 50 % (linear interpolation between bands), ratio V / H. V above the top grating: from the still end of the VT zone plate (fit of the known phase, 16-line windows, up to the line limit). A response that never falls to 50 % counts as the output limit (100 %), with a note, so a weave without vertical filtering gives a ratio of 1 or more | 0.55 ≤ V / H ≤ 0.7 **(default, set by a viewing test, see the note below)**, the ratio judged at 3 decimals | `grat_h`, `grat_v` (ratio as in the study page) | tested |
| G5 | 2.2.1 | 2160p to 1080i: horizontal roll-off as for 2160p to 1080p, vertical roll-off starting lower | gratings from a 2160p chart | H: the G2 rule on the H response; V vs H: 50 % points | H passes G2; V 50 % point <= 0.7 x H 50 % point (default, the G4 upper Kell limit; V point as in G4, ratio judged at 3 decimals) | `grat_h`, `grat_v` | tested |
| G6 | 2.2.1 | 1080p to 1080i: minimal horizontal roll-off, vertical roll-off starting around the fourth grating | gratings from a 1080p chart | H: lowest band response; V: first Table-1 grating below 90 % | H ≥ 95 % in every band **(default)**; the first V grating below 90 % is the 3rd, 4th or 5th (40-67 %) **(default)** | `grat_h`, `grat_v` | tested |
| G7 | 2.2.1 | amplitude per grating in % of the lowest grating, to be plotted | gratings | 12 H + 12 V values (frame properties, JSON); bar plot in the overlay | reported; judged by G2-G6 | `grat_h`, `grat_v` | tested |
| G8 | 2.2.1 | for interlacing and for scaling from 2160p: the higher the top gratings, the more visible aliasing to expect | gratings | progressive: largest band response above 1.0x the output limit; interlaced: V response at the 80.8 % (of the frame limit) band, i.e. above the field limit (twitter risk) | progressive: as G2; interlaced: V at 80.8 % ≤ 25 % **(default)** | `grat_v` | tested |
| G9 | 2.2.1 | measure max and min code values per grating (waveform monitor method) | gratings | peak-to-peak inside the same windows, in % of band 1 | reported only (G2-G8 judge the fitted values; peak-to-peak misses peaks of high frequencies in short windows) | - | tested |

**Note on G4.** The document's "about 0.7 (Kell factor)" is not a filter target: Kell's factor describes the
perceived vertical resolution of a scanned picture, while interlaced flicker is a separate effect that the field
filter has to remove. From a 1080p chart the ratio is the V 50 % point as a fraction of the line limit (H is not
filtered). The gratings reach 0.81; above that the V 50 % point comes from the still end of the VT zone plate,
which sweeps to the line limit. How much a given ratio flickers depends on the content: on
drone footage 0.70 passes six times as much detail into the field-rate flicker band as 0.60. Viewed on that
footage, every ratio flickers a little and 0.70 is at most borderline; removing all flicker makes it too soft. The
defaults are therefore 0.55-0.70: 0.70 is the upper edge of acceptable, 0.60 the setting that stays useful on any
input, and 0.55 leaves room for the spread between charts. Experiment and numbers: docs/kell_factor.md.

### §2.2.2: vertical-temporal frequency filtering (VT zone plate)

Measurement as the prototype: plate rows y 700-999 split into fields (parity 0 and 1); 8 columns at
x = 110 + 160 i (i = 0..7, median over ±4 pixels); per column a rolling amplitude sqrt(2) x standard deviation over
16 field lines; mean over the measured frames, both parities averaged. Progressive output: even frames read as field
0, odd frames as field 1 (prototype fields); the onset of Z3 (b) uses a rolling amplitude over 32 frame lines of
whole frames, since a field split of a progressive picture dips at the field limit by itself. The gain is this envelope divided by the source plate's amplitude per column; the local
vertical frequency per row comes from the source plate (windowed FFT peak, 32 lines). Defaults: 8 source frames
(4 interlaced output frames).

| ID | § | Statement | Chart element | Measured (how, region) | Pass rule | Prototype field | Status |
|---|---|---|---|---|---|---|---|
| Z1 | 2.2.2 | moving zone plate, d.c. bottom left, vertical frequency rising up, temporal frequency rising to the right, up to the highest frequency of a 1080p picture | VT zone plate | chart test: local V frequency at the top row and T frequency (frame-to-frame phase) at the right end | V at top 0.5 ± 0.005 cycles per 1080 line, T at the right edge 25 Hz ± 0.2; see D2 | - | tested |
| Z2 | 2.2.2, Fig. 4 | without temporal filtering a large amount of aliasing, with temporal filtering little | VT plate | gain at 0.30 / 0.40 / 0.45 cycles per frame line at the 25 Hz end (`fast`) | reported; judged with Z3 | `zone.fast` | tested |
| Z3 | 2.2.2 | the greater the change in height at which the amplitude reduction begins between left and right, the greater the temporal filtering; none for no temporal filtering or no interlacing | VT plate | (a) prototype: gains at v = 0.10, 0.17, 0.23, 0.30, 0.40, 0.45 still and fast, and the largest spread across the 8 columns (rows ≥ 0.08); (b) the V frequency where the gain first drops below 0.9 ("where the reduction begins"), per column; Δ = left - right | `temporal=false` (default): \|Δ\| ≤ 0.02 cycles per frame line **(default)**; `temporal=true`: Δ > 0.02 | `zone.v`, `zone.still`, `zone.fast`, `zone.spread` | tested |
| Z4 | 2.2.2 | a 2160p chart converted to 1080p has the same plate frequencies as the native 1080p chart | VT plate at 2160p and 1080p | chart test: local V frequency per row in HD lines, both sizes | equal within 0.002 cycles per HD line | - | tested |
| Z5 | 2.2.2 | software: vertical rolling average of sinusoid amplitude at fixed horizontal intervals, plotted | VT plate | the envelope (rows x 8 columns) in the JSON report; curves in the overlay | reported | (`envelope` in ebu3384.py) | tested |

### §2.2.3: horizontal and vertical filter ringing (crosses)

Measurement as the prototype: per cross, grey reference = median of a grey patch above the left arm; vertical
profile across the horizontal arm (median of columns cx-100 ... cx-50, rows cy ± 40) and horizontal profile across the
vertical arm (median of rows cy-100 ... cy-50, columns cx ± 40). Before / after = largest excursion on the grey side
away from the bar, outside ±2 / ±3 samples of the edges; inside = overshoot beyond the bar level. In % of the step.

| ID | § | Statement | Chart element | Measured (how, region) | Pass rule | Prototype field | Status |
|---|---|---|---|---|---|---|---|
| C1 | 2.2.3 | abrupt steps between mid-grey 512 and black (0) and white 940 | crosses 1, 2 | chart test: levels and single-sample edges; see D5, D7 | exact | - | tested |
| C2 | 2.2.3 | evaluate ringing at each step; record before and after each step (filters may be asymmetric) | crosses 1, 2 | before / after / inside, V (horizontal arm, vertical filter) and H (vertical arm, horizontal filter), black and white | each ≤ 5 % of the step **(default)** | `cross.black.V/H`, `cross.white.V/H` | tested |
| C3 | 2.2.3 | for interlacing filters the ringing at the vertical arms may differ strongly from the horizontal arms | crosses 1, 2 | V - H per value | reported; each value judged by C2 | `cross` | tested |
| C4 | 2.2.3 | more ringing here means more visible ringing at overlays and sharp luma changes | crosses 1, 2 | the C2 values, split as the halo prototype: overshoot (first lobe), ringing (after the first return to the level) and ring length (last output pixel with error > 1 %) | overshoot and ringing ≤ 5 % **(default)**, ring length ≤ 4 output pixels **(default)** | (ringsplit.py on the cross profiles) | tested |
| C5 | Fig. 5 | double-line crosses (a thin line of the other level inside each bar) | crosses 3, 4 | contrast of the 4-unit inner line in % of the source contrast, V and H (median profiles cy ± 12, from cx-70 ... cx-40) | 80-115 % **(default)** | `thin` | tested |
| C6 | 2.2.3 | ringing before and after the step, both steps | crosses 3, 4 | grey-side ringing outside the double-line bars (as C2) | ≤ 5 % **(default)** | - (new) | tested |
| C7 | 1.1 (6), 2.2.3 | temporal effect of an interlacer at horizontal edges: line flicker | horizontal arms of crosses 1, 2 (interlaced only) | largest difference between field 0 and field 1 interpolated to field 0's lines, across the arm's edges, in % of the step | ≤ 25 % **(default)** | (flicker in measure.py) | tested |
| C8 | 2.2.3 | the C4 values of the signal between the pixels (what a waveform monitor with interpolation, a D/A converter or another scaler sees) | crosses 1, 2 | the C2 profiles after an ideal (sinc) reconstruction at 16 points per pixel, split as C4; interlaced V: each field on its own, the worse one, length in field lines | reported, no limit yet: a hard one-pixel edge itself overshoots by 13 % here | - (new) | tested |

C2, C4 and C6 read the pixel values at the one position the chart's edges have on the output grid. At 2:1 that position is a lucky
one for some filters: LanczosResize taps=20 shows 1.0 % overshoot there and 10.0 % at the worst position. C8 finds
that peak for fixed progressive filters (9.4 %; an edge on its own gives 10.0 %, the ripple of the bar's other edge, 16 output
pixels away at 1080p, takes off about 0.6 points). With a content-adaptive step (a clamp) or for interlaced V, the worst case needs
several edge positions: use the `edges` chart (rows E1-E4).

### §2.2.4: chrominance ringing and timing (colour squares)

| ID | § | Statement | Chart element | Measured (how, region) | Pass rule | Prototype field | Status |
|---|---|---|---|---|---|---|---|
| K1 | 2.2.4 | four large squares, white and the three primaries, with smaller coloured squares inside | colour squares | chart test: Y, Cb, Cr of each square = BT.709 of its R'G'B' (unrounded) | exact; see D6 | - | tested |
| K2 | 2.2.4 | no white or black pixels around the red, green and blue small squares: they point to a timing or phase offset between luma and chroma | red square on grey (prototype); every small square | (a) sub-pixel 50 % crossing of the luma and the Cr edge at the red square's left edge (row 125, x 980-1020) and top edge (column 1125, y 80-120), offset = luma - chroma in output pixels; levels measured (grey, red); subsampled chroma upsampled with a windowed sinc; minus the source's own offset (D9). The prototype field keeps the prototype's design levels; (b) around every small R/G/B square (3-pixel band across each edge): luma minus the luma predicted from chroma (position between the two measured colours), in % of black..white; luma and chroma both low-passed to the coarser of the source and output chroma resolution, chroma first moved by (a); minus the source's own value | (a) \|dx\|, \|dy\| ≤ 0.25 output pixel **(default)**; (b) ≤ 5 % **(default)** | `chroma.dx`, `chroma.dy` | tested |
| K3 | 2.2.4 | chroma ringing at the horizontal and vertical steps between chroma values | red square edges; every square edge | (a) prototype: Cr overshoot beyond the red / grey levels along the two profiles of K2, % of the step; (b) Cb and Cr overshoot at every big and small square edge, against the measured flat levels on both sides (colour accuracy is U3 / U6) | ≤ 10 % **(default)** | `chroma.ring` | tested |
| K4 | 2.2.4 | viewed directly in front of the monitor | none | viewing condition, nothing to measure | n/a | - | n/a |

### Moire plates (ScalerAnalyze on `zone` / `hyper` output)

These extend R5, R9 and G8: the source frequency is known at every pixel, so the output can be split by what an
ideal scaler would do. RMS of (output - 502) inside each region, in % of the source RMS (438 / sqrt 2), mean over the
frames, 8-pixel frame border excluded. Frequencies in units of the output limit.

| ID | § | Statement | Chart element | Measured (how, region) | Pass rule | Prototype field | Status |
|---|---|---|---|---|---|---|---|
| M1 | 1.1 (2) | sharpness without aliasing | zone / hyper | `pass`: both axes below 0.5 | 90-110 % **(default)** | `pass` | tested |
| M2 | 1.1 (4), 2.2.1 | little or no aliasing | zone / hyper | `alias`: either axis above 1.1; `alias2`: either axis 1.5-2 | alias ≤ 2 %, alias2 ≤ 2 % **(default)** | `alias`, `alias2` | tested |
| M3 | 1.1 (6), 2.2.1 | interlacing: vertical detail one field cannot carry (twitter) | zone / hyper, interlaced | `twit`: vertical 0.55-1.0 and horizontal below 0.5 | ≤ 40 % **(default)** (plain weave gives about 82) | `twit` | tested |

### Edge positions (ScalerAnalyze on `edges` output)

These extend C2, C4 and C8: the document's crosses have one edge position on the output grid, a moving picture has all of them. The
`edges` chart holds a bright bar and a line one 1080p pixel wide in 16 blocks, shifted by 1/16 of a 1080p pixel from block to
block, for the horizontal filter (left half, vertical edges) and the vertical filter (right half, horizontal edges). Each chart pixel is
the average of the pattern over its area; levels 283 and 721 (25 % and 75 % of black to white), so that no ripple is clipped.
Each number is given as [smallest, largest] over the 16 positions, H and V; interlaced V: each field on its own, distances in field
lines. Reported without a limit. The signal between the pixels is the ideal (sinc) reconstruction, 16 points per pixel.

| ID | § | Statement | Chart element | Measured (how, region) | Pass rule | Prototype field | Status |
|---|---|---|---|---|---|---|---|
| E1 | 2.2.3 | ringing at each step, at every position | bar, rising edge | pixel values: `over` first lobe beyond the level, `ring` largest error after its first return (% of the step), `reach_px` last distance with an error above 1 % | reported | - (new) | tested |
| E2 | 2.2.3 | the same between the pixels | bar | E1 on the reconstructed signal | reported | - (new) | tested |
| E3 | 2.2.3 | the same in linear light | bar | pixel values to linear light (gamma 2.4), then as E2; bright and dark side apart; depends on the step's levels | reported | - (new) | tested |
| E4 | 2.2.3 | moving detail keeps its shape | bar, line | on the reconstructed signal: `edge_width_px` from 10 to 90 %, `line_peak` in % of the source line, `line_width_px` at half height | reported; ideal: smallest = largest | - (new) | tested |

### §3: bibliography

| ID | § | Statement | Measured | Status |
|---|---|---|---|---|
| B1 | 3 | references on vertical-temporal sensitivity, optimal interlacing, the Kell factor and HDTV picture quality | background for Z3 and G4; nothing to measure | n/a |

## Report

Every row above appears in the JSON report with its ID, the measured numbers, the rule and `pass` / `fail` / `info` /
`n/a`. Frame properties carry the same numbers (names in the README).

## Reproducing the reference results

ScalerAnalyze reproduces every number of `ebu3384_gen.json` (30 recipes), `ebu3384_gen1080.json` (15) and
`zoneplate.json` (30 recipes x zone and hyper) within one unit of the last printed decimal, when it is given the same
decoded input as the reference (`tests/test_reference_results.py`). Two findings in the reference itself:

- **Chart files.** The reference chart files are not the exact chart: the prototype's encode step tagged only the
  output with BT.709 limited range, so an automatic matrix conversion was inserted (grey 32768 became
  32770 / 32768 / 32767, red Cr 61440 became 58938 in 16-bit). Luma differs by more than one code only in the colour
  squares; the chroma numbers in the reference results (`chroma.dx`, `dy`, `ring`) were measured on the converted
  colours. With ScalerChart as input, every number but those matches.
- **1080p chart gratings.** The reference measured the 1080p chart with a rounded band step (0.0337 instead of
  0.03365 cycles per pixel); the slightly wrong fit frequency lowers bands 5-12 by up to 0.4 points. ScalerAnalyze
  uses the exact step; the test shows that the reference code gives the reference numbers with the rounded step and
  ScalerAnalyze's numbers with the exact step, on the same frame.

## Tests

| Script | Host | What it shows |
|---|---|---|
| `tests/test_chart_identity.py` | both | ScalerChart 16-bit 4:4:4 is bit-identical to the prototype generator: chart, zone, hyper; 2160p and 1080p; two frames each |
| `tests/test_reference_results.py` | AviSynth+ | every reference recipe reproduces the reference numbers (gratings, crosses, double lines, chroma, VT plate, moire) |
| `tests/test_vs.py` | VapourSynth | every row, with controlled cases: clean, aliasing, ringing, interlaced with and without field filter, upscaling, level / matrix / frame / chroma-timing / luma-only faults, temporal filtering, 8-bit source, 10-bit 4:2:2, float 4:2:0, matching, limits, text report, overlay; the `edges` chart against an independent numpy version, and a long sinc whose overshoot shows only there |
| `tests/test_avs.py` | AviSynth+ | frame properties at script level, identical input in both hosts gives identical reports and overlays, float convention, controlled cases with AviSynth+ filters, error messages |

Rows marked n/a (R2, R10, R12, X2, N1, N2, K4, B1) are statements with nothing to measure in a picture; the tests
check that they are in every report as n/a.
