# Hardware notes

As-built measurements, wiring diagrams, and the parts list live here as the build progresses.

> ⚠️ **Power input must be polarity-protected before the 5 V supply is
> connected again.** A reverse-polarity incident on 2026-08-05 destroyed an
> ESP32-S3 Mini in seconds. See [power-protection.md](power-protection.md)
> for the required protection (P-FET ideal-diode, pre-made barrel pigtails,
> fuse sizing) and for the procedure to diagnose the LED array without
> desoldering panels.
>
> **[power-wiring.md](power-wiring.md)** covers the final build's topology:
> the ESP32 must be a *tap* off the 5 V rail, never a link in the chain, or
> all 8 A of LED current flows through its header pins.

## Measurement checklist

| Measurement | Value | Notes |
|---|---|---|
| Panel board size | **65.6 × 66.7 mm** | ✅ measured 2026-07-30; NOT square, consistent across panels (~65.5-ish w, "slight differences here and there") |
| Mounting holes | **6 per panel: 2 cols × 3 rows, Ø ~2.3 mm** | ✅ measured; V1 mount uses 4 corners only |
| Pixel pitch | **8.2 x 8.34 mm (= board/8)** | ✅ pixel spacing uniform across snug-butted boards (2026-08-04) — boards mount with ZERO gaps |
| Hole spacing (width) | **47.2 mm** caliper span (inner-inner assumed → 49.5 c-c) | implied ~7 mm edge margins match measured "7.2, maybe 7.5" |
| Hole row spacing (height) | **23.4 mm** caliper span (→ 25.7 c-c, corner span 51.4) | measured ~7 ("6.95") top/bottom margin corroborates |
| Board thickness | ? mm | assumed 1.6 (FR4) — **measure**, sets snap-post shaft length |
| LED pitch (within panel) | ? mm | expect 8 mm — verify |
| First-LED offset from board edge | ? mm | X and Y — needed for eggcrate alignment |
| Panel internal layout | serpentine / progressive? | Phase 0 verifies |
| Connector positions (in/out/power pads) | ? | affects backplate channels |

**Caliper caveat** (per 3d-print LEARNINGS): hole-span readings were taken tip-to-tip, interpreted as inner-edge-to-inner-edge (center-to-center = span + Ø). The margin measurements corroborate this, but the V1 single-panel frame print is the real test — if posts land off, the one-line fix is in `enclosure/dimensions.scad`.

**Squareness compensation:** panels are 1.1 mm taller than wide → horizontal inter-panel gaps (~2.25 mm) absorb the difference so the 3×3 assembly is square (201.3 × 201.3 mm). Vertical gaps: 0.6 mm.
