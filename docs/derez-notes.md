# Derez pipeline notes — album art at 24×24

Condensed from a working session that prototyped the pipeline in Python on
five real covers (Blonde, "Awaken, My Love!", Circles, To Pimp a Butterfly,
and Childish Gambino's *Retro (Rough)*), then handed off for the on-chip
port. The firmware implementations cite this file. Where the firmware and
this document disagree, the firmware's host tests are the authority.

## Why a plain downsample fails

A box-average of a cover at 24×24 is usually grey mush, for three separate
reasons, each needing its own fix:

1. **Framing.** Many covers are a small photo inside a large flat border.
   Averaging the whole cover spends half the panel on border.
   → auto frame crop (`album_framecrop`).
2. **Palette.** Quantizing raw pixels returns the *background*, not the
   *identity*. On Blonde it returned five browns and a grey — and no green,
   losing the one feature that identifies the cover.
   → hue-reserved palette + per-cell vote (`album_palette`).
3. **Emission.** LEDs read desaturated and crush darks versus a monitor.
   → colour post: saturation boost, black floor, gamma (`album_color`).

## Frame detection: what worked and what didn't

Three attempts; the failures are worth keeping so they aren't retried.

- **1D colour-distance profiles** — threshold ‖pixel − border‖, take the
  longest contiguous run. Broke structurally on ring-shaped subjects
  (columns crossing only the ring's lobes read as "border"), and the
  validation gate that fixed that was in turn broken by TPAB, whose real
  grey frame scores *worse* than a false positive. No threshold separates
  them.
- **1D texture profiles** ("frame is flat, photo is textured") — scored 2/5.
  Column aggregates mix a wordmark and barcode into every column.
- **Root cause of both: 1D projections mix in content from outside the
  photo.**
- **Flood-fill matte (adopted)** — a matte is border-coloured **and
  edge-connected**. Light regions inside a photo are unreachable from the
  edge without crossing content, so connectivity excludes them for free. On
  full-bleed art nothing floods, so the fallback is automatic rather than a
  tuned gate. Two passes peel layered mattes (white margin → off-white
  card). A flatness/local-variance variant was also tested and scored
  *worse* — negative result, do not retry.
- Residual error measured under one cell at 24×24 across the five covers.
  `tol` was swept: 0.06–0.10 keeps ring-subject covers right, 0.14+ fixes
  TPAB's frame but false-crops the rings. There is no single correct value;
  the firmware ships 0.10 and does not pretend precision.

## Palette: the two bugs that mattered

- **Reserving by saturation doesn't work.** Blonde's identifying green hair
  is dark olive — chroma ≈ 0.11, 0.46% of pixels — while the most saturated
  pixels are bright orange skin. The green is distinctive in **hue**, so
  slots are reserved for hues ≥ 55° from the dominant hue.
- **A relative chroma gate deletes whole tones.** `c ≥ percentile(c, 60)`
  landed *between* the two tones of a 49% pale-yellow / 48% pale-blue cover,
  so blue never reached the hue histogram at all. The gate must be an
  **absolute** floor (0.08): "too grey for hue to mean anything" is a
  property of the colour, not of the image's distribution.
- Graceful degradation: on a greyscale cover the floor empties the hue
  histogram and zero slots are reserved, rather than hues invented from
  chroma noise.

## Per-cell vote

Map every source pixel in a cell to its nearest palette entry and take the
winner, weighting votes by `1 + 2·chroma` so a few vivid pixels beat a bland
majority. Produces flat, crisp blocks — what an LED panel renders well.
(Floyd–Steinberg dithering at this size reads as noise; rejected.)

## Strategy verdicts (Python, five covers)

| strategy | verdict |
|---|---|
| whole-cover box average | baseline; grey mush |
| frame crop + palette vote + LED pass (**s6-hue**) | **best overall** → shipped as `palette` |
| 4-colour glyph reduction after median filter (s4) | best on busy/high-contrast covers; candidate future algorithm |
| 6-colour Floyd–Steinberg (s5) | noise at this size; rejected |
| chroma-density subject zoom (s7) | broken three distinct ways; deleted, do not revive |

## Content limits worth knowing

- **24×24 is not enough for TPAB.** A busy greyscale crowd collapses to
  noise under every strategy — the cover's information sits at a spatial
  frequency the panel cannot carry. A content limit, not a tuning problem.
- 24×24 is a substantially bigger jump over 16×16 than the pixel count
  suggests — figures go from blob to readable silhouette.

## Why this runs on-chip after all

The session recommended reducing off-device, but that recommendation was
derived on an ESP32-C3: no PSRAM, ~400 KB SRAM, where a 640×640 decode
buffer (1.2 MB) is impossible. The S3 Mini has 2 MB PSRAM; JPEGDEC's 1/N
scaling lands a 256×256 random-access buffer (196 KB) in PSRAM, and matte
detection at ≤256² with bit masks costs 16 KB of BSS. Everything heavy about
the Python version (minutes-long pure-Python flood fill, float k-means) was
an artifact of the prototype, not the algorithm.

The off-device path still exists and is first-class: senders that want full
control POST finished pixels to `/api/art/raw` (24×24×3 bytes) and bypass
the on-chip pipeline entirely.

## Home Assistant source

The currently-playing cover is available from HA as
`media_player.*`'s `entity_picture` attribute — a
`/api/media_player_proxy/...` path with its own token and a per-track
`cache` parameter (useful as a redundant-redraw key: track changes, album
doesn't). Fetch it and POST the bytes to `/api/art`.
