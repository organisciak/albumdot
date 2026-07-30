// AlbumDot — shared enclosure dimensions
// EVERY mechanical number lives here. All parts include this file.
//
// STATUS: PLACEHOLDER VALUES — awaiting as-built panel measurements
// (see hardware/README.md measurement checklist). Values marked
// [MEASURE] must be verified before printing anything.

// ---------------------------------------------------------------
// Panels / LED geometry
// ---------------------------------------------------------------
led_pitch        = 8.0;    // [MEASURE] mm between LED centers within a panel
panel_leds       = 8;      // LEDs per panel side
panel_size       = 65.0;   // [MEASURE] mm, physical PCB edge length
panel_thickness  = 1.6;    // [MEASURE] mm, PCB thickness (LEDs add ~1.6 mm on top)
led_height       = 1.6;    // mm, WS2812B package height above PCB
panels_per_side  = 3;      // 3x3 grid
matrix_n         = panel_leds * panels_per_side;   // 24

// First LED center offset from PCB edge. On a true 8mm-pitch 65mm board
// the LED field is 56mm wide, leaving 4.5mm margins ((65-56)/2).
panel_led_margin = (panel_size - led_pitch * (panel_leds - 1)) / 2;  // [MEASURE]

// Assembled slab (panels butted edge-to-edge)
slab_size = panel_size * panels_per_side;          // ~195 mm

// The eggcrate defines visible pixel positions: uniform grid over the slab.
// Cell pitch is slab/24, slightly larger than led_pitch — each cell still
// captures its LED, and the inter-panel gap error is absorbed invisibly.
cell_pitch = slab_size / matrix_n;                 // ~8.125 mm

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
