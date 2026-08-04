// AlbumDot — screw-on diffuser screen (print in WHITE)
// Mounts to the panels' MIDDLE side holes (2 per panel, 18 total) —
// the corner holes hold panels to the frame, the middle holes hold
// this screen to the panels. Screws enter from the back through the
// frame's rear access holes (frame v5+): M2 x 12.
//
// V1 (this file, default): flat diffusing face + 18 threaded spacers
// standing on the PCBs + a perimeter skirt wrapping the OUTSIDE of
// the panel stack so light can't leak from the sides. The skirt
// wraps outside the boards (not onto them) so it clears the corner
// pad clusters and their wires.
//
// V2 (separators = true): adds per-pixel separator walls on the
// underside. Walls follow each panel's own 8 mm LED pitch (a uniform
// 24-wide pitch would drift onto LEDs). They reach below the pixel
// tops (pixels are 1.58 mm tall) but stop sep_clear above the board
// so they never touch the small capacitors between LEDs.
//
// Printed face-down: smooth bed face becomes the visible front.

include <dimensions.scad>

part       = "screen";
separators = false;      // V2 switch

$fn = 40;

// --- Parameters --------------------------------------------------
face_t      = 0.8;    // diffusing face thickness (tune for light: 0.6-1.2)
spacer_h    = 3.0;    // spacer under face, stands on PCB; sets LED-to-face
                      // air gap: 3.0 - 1.58 = ~1.4 mm above pixel tops
spacer_d    = 5.0;
led_h       = 1.58;   // MEASURED pixel height off the board
sep_wall    = 0.8;    // V2 separator wall thickness
sep_clear   = 1.0;    // V2: separator bottom floats this far above PCB
skirt_wall  = 1.8;
skirt_clear = 0.6;    // slop around the assembled slab
skirt_drop  = spacer_h + panel_thickness + 2;  // wraps past the board edges

outer = slab_size + 2 * (skirt_clear + skirt_wall);
off   = skirt_clear + skirt_wall;   // face origin offset vs slab origin

// middle-hole positions (slab coords)
function mid_holes() = [for (i = [0 : panels_per_side - 1],
                             j = [0 : panels_per_side - 1],
                             sx = [-1, 1])
    [i * (panel_w + panel_gap_x) + panel_w / 2 + sx * hole_cc_x / 2,
     j * (panel_h + panel_gap_y) + panel_h / 2]];

module screen() {
    difference() {
        union() {
            // face (full outer footprint, skirt hangs from its rim)
            cube([outer, outer, face_t]);
            // perimeter skirt
            difference() {
                cube([outer, outer, face_t + skirt_drop]);
                translate([skirt_wall, skirt_wall, -1])
                    cube([outer - 2 * skirt_wall, outer - 2 * skirt_wall,
                          face_t + skirt_drop + 2]);
            }
            // spacers (stand on the PCBs at the middle holes)
            for (p = mid_holes())
                translate([off + p[0], off + p[1], 0])
                    cylinder(h = face_t + spacer_h, d = spacer_d);
            // V2: per-pixel separators, per-panel 8mm pitch
            if (separators)
                for (i = [0 : panels_per_side - 1], j = [0 : panels_per_side - 1]) {
                    ox = off + i * (panel_w + panel_gap_x);
                    oy = off + j * (panel_h + panel_gap_y);
                    mx = (panel_w - led_pitch * panel_leds) / 2;  // 0.8
                    my = (panel_h - led_pitch * panel_leds) / 2;  // 1.35
                    sep_h = spacer_h - sep_clear;                 // 2.0 deep
                    for (k = [0 : panel_leds])
                        translate([ox + mx + k * led_pitch - sep_wall / 2,
                                   oy + my, face_t])
                            cube([sep_wall, led_pitch * panel_leds, sep_h]);
                    for (k = [0 : panel_leds])
                        translate([ox + mx, oy + my + k * led_pitch - sep_wall / 2,
                                   face_t])
                            cube([led_pitch * panel_leds, sep_wall, sep_h]);
                }
        }
        // blind pilot holes into the spacers (never pierce the face)
        for (p = mid_holes())
            translate([off + p[0], off + p[1],
                       face_t + spacer_h - (spacer_h + 0.4)])
                cylinder(h = spacer_h + 0.5, d = pilot_d_screen());
    }
}

// same coupon-validated pilot as the frame bosses
function pilot_d_screen() = 1.9;

if (part == "screen") screen();
