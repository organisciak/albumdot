// AlbumDot — panel mounting frame with snap posts
// Holds a WS2812B 8x8 panel by its mounting holes using split snap
// posts ("nubs"): squeeze-to-insert mushroom heads that pass through
// the ~2.3 mm holes and spring out behind the PCB. Preferred over
// screws — the plastic gives more tolerance.
//
// V1 scope: the frame is *just* a frame. Wire channels, mic bay, and
// ESP32-S3 Mini bay come next (beads: albumdot-ef1.2); eggcrate +
// diffuser later still.
//
// part = "single"  — one-panel prototype frame (PRINT THIS FIRST:
//                    it is the fit coupon for hole spacing + nub size)
//        "grid3"   — full 3x3 frame, squareness-compensated gaps
//        "nub"     — one lone post on a chip, for quick fit tests
//
// Print notes (P2S): frame flat on bed, posts up. Posts are ~2 mm
// split cylinders printed upright — inherently the weak orientation
// (flex crosses layer lines), acceptable here because insertion
// deflection is tiny and service loads are near zero. If prongs snap,
// plan B is Ø2 posts + dab of glue, plan C is M2 screws.

include <dimensions.scad>

part = "single";

$fn = 48;

// --- Frame parameters -------------------------------------------
plate_t      = 2.4;   // frame plate thickness
frame_border = 13;    // frame ring width under panel edges (covers hole line)
corner_r     = 2;     // rounded outer corners
standoff_h   = 1.2;   // PCB floats this high above frame (solder bump room)
standoff_d   = 6.0;

// --- Snap post ("nub") parameters -------------------------------
post_d      = 2.15;             // shaft: snug slide in 2.3 hole
head_d      = 3.0;              // mushroom: 0.35/side retention lip
head_tip_d  = 1.4;              // cone lead-in tip
head_h      = 1.7;              // cone height above ledge
ledge_h     = 0.35;             // straight retention ledge
slot_w      = 0.9;              // split slot — prongs close ~0.45 each side
post_extra  = 0.25;             // shaft beyond PCB before ledge

// ---------------------------------------------------------------
module snap_post() {
    shaft_h = panel_thickness + post_extra;
    difference() {
        union() {
            cylinder(h = standoff_h, d = standoff_d);
            translate([0, 0, standoff_h]) {
                cylinder(h = shaft_h, d = post_d);
                translate([0, 0, shaft_h]) {
                    cylinder(h = ledge_h, d = head_d);
                    translate([0, 0, ledge_h])
                        cylinder(h = head_h, d1 = head_d, d2 = head_tip_d);
                }
            }
        }
        // split slot through head + shaft, ending inside the standoff
        translate([-slot_w / 2, -head_d, standoff_h * 0.35])
            cube([slot_w, 2 * head_d,
                  standoff_h + shaft_h + ledge_h + head_h + 1]);
    }
}

module rounded_plate(w, h, t, r) {
    linear_extrude(t)
        offset(r) offset(-r)
            square([w, h]);
}

// Positions of the 4 corner holes, panel-centered coordinates
function corner_holes() = [for (sx = [-1, 1], sy = [-1, 1])
    [sx * hole_cc_x / 2, sy * hole_span_y / 2]];

// --- One-panel frame --------------------------------------------
module panel_frame(w = panel_w, h = panel_h) {
    difference() {
        rounded_plate(w, h, plate_t, corner_r);
        // open center (future: wire pass-through)
        translate([frame_border, frame_border, -1])
            rounded_plate(w - 2 * frame_border, h - 2 * frame_border,
                          plate_t + 2, corner_r);
    }
    for (p = corner_holes())
        translate([w / 2 + p[0], h / 2 + p[1], plate_t])
            snap_post();
}

// --- Full 3x3 frame (squareness-compensated) --------------------
module grid3_frame() {
    for (i = [0 : panels_per_side - 1], j = [0 : panels_per_side - 1])
        translate([i * (panel_w + panel_gap_x),
                   j * (panel_h + panel_gap_y), 0])
            panel_frame();
    // NOTE: adjacent frames touch only if frame_border spans the gap;
    // tie-bars between frames land with the wire-channel work.
}

// --- Lone nub coupon --------------------------------------------
module nub_coupon() {
    rounded_plate(12, 12, 2, 2);
    translate([6, 6, 2]) snap_post();
}

// ---------------------------------------------------------------
if (part == "single")     panel_frame();
else if (part == "grid3") grid3_frame();
else if (part == "nub")   nub_coupon();
