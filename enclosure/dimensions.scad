// AlbumDot — shared enclosure dimensions
// EVERY mechanical number lives here. All parts include this file.
//
// STATUS: PLACEHOLDER VALUES — awaiting as-built panel measurements
// (see hardware/README.md measurement checklist). Values marked
// [MEASURE] must be verified before printing anything.

// ---------------------------------------------------------------
// Panels / LED geometry — MEASURED 2026-07-30 (calipers, consistent
// across sampled panels)
// ---------------------------------------------------------------
led_pitch        = 8.0;    // mm between LED centers within a panel (nominal; verify Phase 0)
panel_leds       = 8;      // LEDs per panel side
panel_w          = 65.6;   // mm MEASURED — panels are NOT square
panel_h          = 66.7;   // mm MEASURED ("slight differences here and there, ~65.5-ish w")
panel_size       = panel_w;         // legacy alias; prefer panel_w / panel_h
panel_thickness  = 1.6;    // [MEASURE] mm, PCB thickness (assumed FR4 1.6 — verify!)
led_height       = 1.6;    // mm, WS2812B package height above PCB
panels_per_side  = 3;      // 3x3 grid
matrix_n         = panel_leds * panels_per_side;   // 24

// Mounting holes: 6 per panel — 2 columns x 3 rows, ~2.3 mm dia.
// Caliper spans were measured tip-to-tip (inner edge to inner edge),
// so center-to-center = span + hole_d. Cross-check: implied edge
// margins ~6.5-7 mm match the measured "about 7 from sides/top".
// V1 uses only the 4 corner holes.
hole_d            = 2.3;                       // MEASURED
hole_span_inner_x = 47.2;                      // MEASURED across width
hole_row_inner    = 23.4;                      // MEASURED between adjacent rows
hole_cc_x         = hole_span_inner_x + hole_d + 0.1;  // 49.6 c-c — PRINT-FIT
                    // v6 print: 49.5 was "a teensy bit off"; v7's +0.5
                    // overshot badly (third of the hole visible past the
                    // boss). +0.1 is the confirmed correction (2026-08-05).
                    // Gaps 0.25/0.15 validated on the v7 print: snug-perfect.
hole_cc_row       = hole_row_inner + hole_d;           // 25.7 adjacent rows
hole_span_y       = 2 * hole_cc_row;                   // 51.4 corner-row span
// If the coupon print lands off, the spans may have been center-to-center:
// then hole_cc_x = 47.2 and hole_cc_row = 23.4. One-line fix here.

// ---------------------------------------------------------------
// Panel tiling — MEASURED 2026-08-04: pixel spacing is UNIFORM when
// boards butt snug (same span across a board joint as within a
// board). That is only possible if pitch = board_size / 8, so the
// boards mount with ZERO gaps and the pixel grid is one continuous
// 24x24 lattice with slightly rectangular pitch (8.2 x ~8.34).
// (Earlier squareness-compensation gaps are obsolete.)
// ---------------------------------------------------------------
// Print-fit tolerance 2026-08-04: dead-snug was too snug on the v6
// print. A hair of clearance between boards, small enough to not
// read visually; the lattice pitch below redistributes it.
panel_gap_x = 0.25;
panel_gap_y = 0.15;
slab_w      = panels_per_side * panel_w + 2 * panel_gap_x;   // 197.3
slab_h      = panels_per_side * panel_h + 2 * panel_gap_y;   // 200.4
slab_size   = slab_h;                       // legacy alias (older parts)

// Pixel-grid pitch = slab / 24: the inter-board tolerance is spread
// across all 24 cells (max drift vs true LED centers ~0.1 mm — invisible)
cell_pitch_x = slab_w / matrix_n;           // ~8.221
cell_pitch_y = slab_h / matrix_n;           // ~8.35
cell_pitch   = cell_pitch_y;                // legacy

// ---------------------------------------------------------------
// Eggcrate grid
// ---------------------------------------------------------------
grid_depth      = 11.0;   // mm wall depth (10–12 recommended)
grid_wall       = 0.9;    // mm wall thickness (0.8–1.0; print in black)
grid_perimeter  = 1.8;    // mm outer perimeter wall thickness

// Quadrant split (2x2 with dovetails) — NOT needed on the Bambu P2S
// (256 mm bed > ~199 mm grid), kept as an option for warp management
// or printing on smaller machines.
quadrant_split    = false;
dovetail_count    = 3;     // dovetails per mating edge
dovetail_width    = 8.0;   // mm at the narrow end
dovetail_flare    = 2.0;   // mm each side of flare (trapezoid)
dovetail_depth    = 6.0;   // mm
dovetail_clearance = 0.2;  // mm per side (house rule: start 0.2, tune via coupon)

// ---------------------------------------------------------------
// Diffuser (bought opal acrylic; not printed)
// ---------------------------------------------------------------
diffuser_thickness = 3.0;  // mm (2–3)
diffuser_clearance = 0.3;  // mm each side in the bezel pocket

// ---------------------------------------------------------------
// Backplate
// ---------------------------------------------------------------
back_margin        = 6.0;   // mm extra beyond slab on each side (wiring room)
backplate_thickness = 3.0;  // mm
electronics_bay    = 22.0;  // mm depth behind panels for ESP/PSU wiring/shifter
vent_slot_w        = 30.0;  // mm
vent_slot_h        = 3.0;   // mm
keyhole_d_big      = 8.0;   // mm wall-mount keyhole
keyhole_d_small    = 4.0;
keyhole_slot_len   = 10.0;

// ---------------------------------------------------------------
// Bezel / frame
// ---------------------------------------------------------------
bezel_face      = 6.0;    // mm visible frame width on the front
bezel_wall      = 2.4;    // mm side wall thickness
bezel_lip       = 2.0;    // mm lip overlapping diffuser edge
m3_hole         = 3.2;    // mm through-hole for M3 (from back)

// ---------------------------------------------------------------
// Mounting frame plate (shared by panel-mount.scad + stand-foot.scad)
// ---------------------------------------------------------------
mount_plate_t    = 2.4;   // frame plate thickness
mount_standoff_h = 4.0;   // PCB float above plate (wire routing)

// ---------------------------------------------------------------
// Stand system: two wedge feet keyed into notches on the frame's
// bottom edge. Key positions chosen to clear pad notches, bosses,
// and windows on the bottom band.
// ---------------------------------------------------------------
stand_rake   = 12;               // degrees of back-lean
stand_key_w  = 30;               // notch width in the plate bottom edge
stand_key_h  = 6;                // notch height
stand_key_x  = [31.3, 166];      // notch centers along the bottom edge
                                 // (rechecked vs mirrored pad slots + 50.0 bosses)
stand_foot_w = 34;               // foot width (straddles the notch)

// ---------------------------------------------------------------
// Printer constraints
// ---------------------------------------------------------------
bed_size        = 256;    // mm — Bambu Lab P2S (256x256x256)
tol             = 0.2;    // general fit clearance, tune to printer

// Derived overall footprint
outer_size = slab_size + 2 * back_margin;          // ~207 mm

// Sanity echoes (visible in OpenSCAD console)
echo("cell_pitch", cell_pitch);
echo("slab_size", slab_size);
echo("outer_size", outer_size);
echo("quadrant_print_size", slab_size / 2 + grid_perimeter);
