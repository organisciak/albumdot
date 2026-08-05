// AlbumDot — panel mounting frame: snap posts (v2) or screw bosses
// Holds a WS2812B 8x8 panel by its ~2.3 mm mounting holes.
//
// V1 POST-MORTEM (PLA, 2026-07-30): head Ø3.0 needed 0.35 mm/side of
// squeeze but the prongs had ~2 mm of effective flex length — way too
// stiff. Insertion force snapped them at the root (bending across
// layer lines, the weak direction for upright posts).
//
// V2 changes, all aimed at more compliance and less interference:
//   - head Ø 3.0 → 2.7  (0.20 mm/side retention — plenty for a PCB)
//   - shaft Ø 2.15 → 2.05 (easier hole entry)
//   - slot 0.9 → 1.0     (more squeeze room: 0.50/side available)
//   - lead-in cone 1.7 → 2.4 mm long (shallower ramp, force builds slowly)
//   - slot now cuts 1.5 mm INTO the plate below the post, roughly
//     tripling prong flex length (~2 mm → ~6 mm; bending strain drops
//     with length², so same deflection at a fraction of the stress)
//   - print in PETG (tougher layer adhesion than PLA for this)
//
// Plan B is screws: part="single_screw" replaces posts with bosses
// with Ø1.75 pilots for M2 self-tapping screws.
//
// part = "nub"          — ONE post on a chip. PRINT THIS FIRST (~10 min)
//        "single"       — one-panel frame, snap posts
//        "single_screw" — one-panel frame, M2 screw bosses
//        "grid3"        — full 3x3 frame (snap), compensated gaps

include <dimensions.scad>

part = "single";

$fn = 48;

// --- Frame parameters -------------------------------------------
plate_t      = mount_plate_t;    // from dimensions.scad (stand shares it)
frame_border = 13;
corner_r     = 2;
standoff_h   = mount_standoff_h; // 4.0 — wires route under the panels
standoff_d   = 6.0;

// --- Pad / connector clearance (V+, V-, IN, OUT clusters) -------
// CONFIRMED FROM PANEL PHOTO (WS2812B-64 back): V+/IN/V- at the
// BOTTOM-LEFT corner, V-/OUT/V+ at the TOP-RIGHT corner, pads on
// the edge itself spanning ~1.5-14 mm from the corner. Slots hug
// those corners. Depth into the panel is capped at 4.5 mm because
// the mounting boss (and the neighbor panel's boss across a row
// boundary, at the SAME x range) sits just 5.15 mm from the edge.
pad_slot_len   = 16;     // along the bottom/top edge, from the corner
pad_slot_depth = 4.5;    // into the panel footprint (pads reach ~5)
pad_reach      = 3;      // across the row gap into the neighbor ring
                         // (wires drop through to the back here)

// --- Snap post (v2) ---------------------------------------------
post_d      = 2.05;   // shaft through the 2.3 hole
head_d      = 2.7;    // 0.20/side retention lip
head_tip_d  = 1.2;    // cone tip
head_h      = 2.4;    // long, shallow lead-in cone
ledge_h     = 0.3;
slot_w      = 1.0;    // prongs ~0.52 thick; 0.50/side squeeze room
slot_relief = 1.5;    // slot continues into the plate: longer prongs
post_extra  = 0.25;

// --- Screw bosses (plan B) --------------------------------------
// M2 self-tapping / thread-forming screws, pilot Ø1.75, engagement
// through boss + plate (~3.6 mm). M2 x 6 pan head is the target.
pilot_d     = 2.0;    // Coupon sweep #3. History: 1.9 (#2) was right in
                      // PETG; regular PLA at faster print speed shrinks
                      // holes more, and #3 (2.0) also bit well in the
                      // coupon — 2.0 works across both (2026-08-05).
boss_d      = 5.0;

// ---------------------------------------------------------------
module snap_post_solid() {
    shaft_h = panel_thickness + post_extra;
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

// slot cutter, local coords: z=0 is the plate TOP under this post
module snap_slot() {
    total = standoff_h + panel_thickness + post_extra + ledge_h + head_h;
    translate([-slot_w / 2, -standoff_d, -slot_relief])
        cube([slot_w, 2 * standoff_d, slot_relief + total + 1]);
}

module rounded_plate(w, h, t, r) {
    linear_extrude(t)
        offset(r) offset(-r)
            square([w, h]);
}

function corner_holes() = [for (sx = [-1, 1], sy = [-1, 1])
    [sx * hole_cc_x / 2, sy * hole_span_y / 2]];

// --- One-panel frame --------------------------------------------
// mount = "snap" | "screw"
module panel_frame(mount = "snap") {
    difference() {
        union() {
            // frame ring
            difference() {
                rounded_plate(panel_w, panel_h, plate_t, corner_r);
                translate([frame_border, frame_border, -1])
                    rounded_plate(panel_w - 2 * frame_border,
                                  panel_h - 2 * frame_border,
                                  plate_t + 2, corner_r);
            }
            // posts or bosses
            for (p = corner_holes())
                translate([panel_w / 2 + p[0], panel_h / 2 + p[1], plate_t])
                    if (mount == "snap") snap_post_solid();
                    else cylinder(h = standoff_h, d = boss_d);
        }
        for (p = corner_holes())
            translate([panel_w / 2 + p[0], panel_h / 2 + p[1], plate_t])
                if (mount == "snap") snap_slot();
                else translate([0, 0, -plate_t - 1])
                    cylinder(h = plate_t + standoff_h + 2, d = pilot_d);
    }
}

// --- Full 3x3 (squareness-compensated), ONE unified plate -------
// 201.3 x 201.3 — prints in one piece on the P2S. Nine window
// cutouts leave a continuous lattice; 36 bosses (4 corner holes per
// panel). Chamfered SW corner = orientation reference for assembly.
function panel_origin(i, j) = [i * (panel_w + panel_gap_x),
                               j * (panel_h + panel_gap_y)];

module grid3_frame(mount = "screw") {
    difference() {
        union() {
            // continuous plate minus the 9 windows
            difference() {
                rounded_plate(slab_w, slab_h, plate_t, corner_r);
                // orientation chamfer at SW corner
                translate([-6, -6, -1]) rotate([0, 0, 45])
                    cube([9, 9, plate_t + 2]);
                for (i = [0 : panels_per_side - 1], j = [0 : panels_per_side - 1])
                    let (o = panel_origin(i, j))
                        translate([o[0] + frame_border, o[1] + frame_border, -1])
                            rounded_plate(panel_w - 2 * frame_border,
                                          panel_h - 2 * frame_border,
                                          plate_t + 2, corner_r);
            }
            for (i = [0 : panels_per_side - 1], j = [0 : panels_per_side - 1],
                 p = corner_holes())
                let (o = panel_origin(i, j))
                    translate([o[0] + panel_w / 2 + p[0],
                               o[1] + panel_h / 2 + p[1], plate_t])
                        if (mount == "snap") snap_post_solid();
                        else cylinder(h = standoff_h, d = boss_d);
        }
        for (i = [0 : panels_per_side - 1], j = [0 : panels_per_side - 1],
             p = corner_holes())
            let (o = panel_origin(i, j))
                translate([o[0] + panel_w / 2 + p[0],
                           o[1] + panel_h / 2 + p[1], plate_t])
                    if (mount == "snap") snap_slot();
                    else translate([0, 0, -plate_t - 1])
                        cylinder(h = plate_t + standoff_h + 2, d = pilot_d);

        // pad/connector clearance at each panel's corners.
        // ORIENTATION FIX 2026-08-04: model top view = FRONT view, so
        // the back-view photo positions mirror in x. Pads land at the
        // model's bottom-RIGHT (IN cluster) and top-LEFT (OUT cluster)
        // — i.e. from the back: bottom-left and top-right, as observed.
        for (i = [0 : panels_per_side - 1], j = [0 : panels_per_side - 1])
            let (o = panel_origin(i, j)) {
                // bottom-right (model) = bottom-left from the back: V+/IN/V-
                let (yb = (j == 0) ? -1 : o[1] - panel_gap_y - pad_reach)
                    translate([o[0] + panel_w - pad_slot_len, yb, -1])
                        cube([pad_slot_len,
                              (o[1] + pad_slot_depth) - yb, plate_t + 2]);
                // top-left (model) = top-right from the back: V-/OUT/V+
                let (yt = (j == panels_per_side - 1)
                          ? slab_h + 1
                          : o[1] + panel_h + panel_gap_y + pad_reach)
                    translate([o[0], o[1] + panel_h - pad_slot_depth, -1])
                        cube([pad_slot_len,
                              yt - (o[1] + panel_h - pad_slot_depth),
                              plate_t + 2]);
            }

        // stand keying notches on the bottom edge (see stand-foot.scad)
        for (kx = stand_key_x)
            translate([kx - stand_key_w / 2, -1, -1])
                cube([stand_key_w, stand_key_h + 1, plate_t + 2]);

        // rear access holes for the diffuser-screen screws (M2 x 12
        // from the back, through the panels' MIDDLE side holes into
        // the screen's spacers — see diffuser-screen.scad)
        for (i = [0 : panels_per_side - 1], j = [0 : panels_per_side - 1],
             sx = [-1, 1])
            let (o = panel_origin(i, j))
                translate([o[0] + panel_w / 2 + sx * hole_cc_x / 2,
                           o[1] + panel_h / 2, -1])
                    cylinder(h = plate_t + 2, d = 2.6, $fn = 24);
    }
}

// --- Pilot-hole sweep coupon for M2 screws ----------------------
// Small vertical holes print undersized (~0.2 under, per LEARNINGS),
// so the modeled 1.75 pilot came out too tight to thread. Sweep
// modeled sizes; drive a screw into each; the winner is snug but
// drivable. Tick grooves beside each boss count up from the smallest;
// the chamfered corner marks the small end.
pilot_sweep = [1.8, 1.9, 2.0, 2.1];

module pilot_coupon() {
    n = len(pilot_sweep);
    pitch = 11;
    difference() {
        union() {
            // strip with a chamfered corner at the small end
            difference() {
                cube([n * pitch + 3, 13, plate_t]);
                translate([-2, -4.2, -1]) rotate([0, 0, 45]) cube([6, 6, plate_t + 2]);
            }
            for (i = [0 : n - 1])
                translate([4.5 + pitch / 2 + i * pitch, 6.5, plate_t])
                    cylinder(h = standoff_h, d = boss_d);
        }
        for (i = [0 : n - 1]) {
            translate([4.5 + pitch / 2 + i * pitch, 6.5, -1])
                cylinder(h = plate_t + standoff_h + 2, d = pilot_sweep[i]);
            // tick grooves: i+1 marks
            for (t = [0 : i])
                translate([4.5 + pitch / 2 + i * pitch - 3.3 + t * 1.6, 1, plate_t - 0.5])
                    cube([0.8, 3, 1]);
        }
    }
}

// --- Lone nub coupon (with the same plate relief) ---------------
module nub_coupon() {
    difference() {
        union() {
            rounded_plate(14, 14, plate_t, 2);
            translate([7, 7, plate_t]) snap_post_solid();
        }
        translate([7, 7, plate_t]) snap_slot();
    }
}

// ---------------------------------------------------------------
if (part == "single")            panel_frame("snap");
else if (part == "single_screw") panel_frame("screw");
else if (part == "grid3")        grid3_frame("screw");
else if (part == "nub")          nub_coupon();
else if (part == "pilot")        pilot_coupon();
