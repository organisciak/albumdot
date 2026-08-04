// AlbumDot — detachable stand foot (print 2)
// Wedge foot that slips onto the frame's bottom edge. A raised key in
// the channel floor mates with the 30 mm notches cut into the frame's
// bottom rim (panel-mount.scad), locking sideways position; gravity +
// snug channel do the rest. Display leans back stand_rake degrees.
//
// Channel cross-section, front (-x) to back (+x):
//   [front lip] [PCB+gap channel] [plate groove] [back wall]
// The front lip rises only lip_h above the channel floor — below the
// first LED row (LED field starts ~4.5 mm up the panel) — so nothing
// blocks light. The back wall carries the lean load.
//
// part = "foot"     — plain foot (print 1)
//        "foot_box" — foot with the ESP32 electronics box (print 1)
//        "box_lid"  — snap lid for the box
//        "fitcheck" — foot + dummy display-edge cross-section
//
// The box variant hides the ESP32-S3 Mini (34.3 x 25.4 mm) + level
// shifter inside a simple enclosure grafted onto the foot's base
// behind the back wall. Snap lid (two side nubs — press to unclick),
// Ø8 hole in the rear wall for a panel-mount 5.5x2.1 barrel jack,
// wire notch in the front wall toward the display. A button hole is
// deliberately NOT cut yet — planned for later.

include <dimensions.scad>

part = "foot";

// --- ESP box parameters ------------------------------------------
box_inner_x = 38;    // fits S3 Mini long side + wiggle
box_inner_h = 14;    // interior depth above base
box_wall    = 2.0;
box_front_x = 15;    // front wall position (clears the raked tower)
jack_hole_d = 8.2;   // panel-mount 5.5x2.1 barrel jack (some need 11.2)
wire_notch  = [12, 6]; // w x h notch in front wall, wires to display
lid_clear   = 0.3;
nub_d       = 2.4;   // snap nubs on the lid lip / dimples in walls

$fn = 40;

// --- Derived channel geometry ------------------------------------
groove_w = mount_plate_t + 0.4;                    // 2.8 plate slot
gap_ch   = mount_standoff_h + panel_thickness + 0.4; // 6.0 gap+PCB
lip_t    = 2.5;                                    // front lip thickness
lip_h    = 4.5;                                    // below LED field
wall_t   = 7.5;                                    // back wall
tower_h  = 26;                                     // insert depth ~24
base_t   = 8;
base_front = 45;                                   // toward viewer
base_back  = 60;                                   // behind (lean side)
floor_z  = 2;                                      // channel floor above tilt origin

// x = 0 at plate centerline; +x = back (lean direction)
x_front = -(groove_w / 2 + gap_ch + lip_t);        // -9.9
x_back  = groove_w / 2 + wall_t;                   // 8.9

module tilted_assembly() {
    difference() {
        union() {
            // lower block (full cross-section, up to lip height)
            translate([x_front, 0, 0])
                cube([x_back - x_front, stand_foot_w, floor_z + lip_h]);
            // upper back wall
            translate([groove_w / 2, 0, 0])
                cube([wall_t, stand_foot_w, tower_h]);
        }
        // plate groove
        translate([-groove_w / 2, -1, floor_z])
            cube([groove_w, stand_foot_w + 2, tower_h + 10]);
        // gap + PCB channel (front of plate, behind the lip)
        translate([-groove_w / 2 - gap_ch, -1, floor_z])
            cube([gap_ch, stand_foot_w + 2, tower_h + 10]);
    }
    // key: fills the plate groove up to notch height; the frame's
    // bottom-edge notch drops over it
    translate([-groove_w / 2, (stand_foot_w - (stand_key_w - 0.4)) / 2, floor_z])
        cube([groove_w, stand_key_w - 0.4, stand_key_h - 0.4]);
}

module stand_foot() {
    // base slab with chamfered ends
    hull() {
        translate([-base_front, 0, 0]) cube([base_front + base_back, stand_foot_w, base_t - 2]);
        translate([-base_front + 3, 0, 0]) cube([base_front + base_back - 6, stand_foot_w, base_t]);
    }
    // channel assembly, raked back, seated on the base
    translate([0, 0, base_t]) rotate([0, stand_rake, 0]) tilted_assembly();
}

// --- ESP32 box on the foot base ----------------------------------
box_outer_x = box_inner_x + 2 * box_wall;          // 42
box_top     = base_t + box_inner_h + 2;            // wall top

module foot_with_box() {
    stand_foot();
    difference() {
        // box walls rising from the base slab
        translate([box_front_x, 0, 0])
            cube([box_outer_x, stand_foot_w, box_top]);
        // cavity
        translate([box_front_x + box_wall, box_wall, base_t])
            cube([box_inner_x, stand_foot_w - 2 * box_wall,
                  box_inner_h + 3]);
        // barrel jack hole, rear wall, centered
        translate([box_front_x + box_outer_x + 1, stand_foot_w / 2,
                   base_t + box_inner_h / 2])
            rotate([0, -90, 0]) cylinder(h = box_wall + 2, d = jack_hole_d);
        // wire notch, front wall bottom, toward the display
        translate([box_front_x - 1, (stand_foot_w - wire_notch[0]) / 2, base_t])
            cube([box_wall + 2, wire_notch[0], wire_notch[1]]);
        // snap dimples for the lid nubs (through the side walls)
        for (sy = [0, stand_foot_w])
            translate([box_front_x + box_outer_x / 2, sy, box_top - 3])
                rotate([90, 0, 0]) translate([0, 0, -box_wall - 1])
                    cylinder(h = 2 * box_wall + 2, d = nub_d + 0.2, $fn = 24);
    }
    // ensure the base extends under the whole box
    if (box_front_x + box_outer_x > base_back)
        translate([base_back, 0, 0])
            cube([box_front_x + box_outer_x - base_back + 4,
                  stand_foot_w, base_t - 2]);
}

module box_lid() {
    inner_y = stand_foot_w - 2 * box_wall;
    // cap
    cube([box_outer_x, stand_foot_w, 2]);
    // lip that drops inside the walls
    translate([box_wall + lid_clear, box_wall + lid_clear, -6])
        difference() {
            cube([box_inner_x - 2 * lid_clear, inner_y - 2 * lid_clear, 6]);
            translate([1.6, 1.6, -1])
                cube([box_inner_x - 2 * lid_clear - 3.2,
                      inner_y - 2 * lid_clear - 3.2, 8]);
        }
    // snap nubs (land in the wall dimples 3 below the wall top);
    // embedded 0.2 into the lip so the union is clean
    for (sy = [box_wall + lid_clear + 0.2, stand_foot_w - box_wall - lid_clear - 0.2])
        translate([box_outer_x / 2, sy, -3])
            sphere(d = nub_d, $fn = 24);
}

module fitcheck() {
    stand_foot();
    // dummy display edge: plate + gap + PCB + LEDs, dropped into channel
    color("steelblue", 0.6)
        translate([0, 0, base_t]) rotate([0, stand_rake, 0]) {
            translate([-mount_plate_t / 2, 2, floor_z])
                cube([mount_plate_t, stand_foot_w - 4, 60]);        // plate
            translate([-mount_plate_t / 2 - mount_standoff_h - panel_thickness, 2, floor_z])
                cube([panel_thickness, stand_foot_w - 4, 60]);      // PCB
            translate([-mount_plate_t / 2 - mount_standoff_h - panel_thickness - led_height, 2, floor_z + 4.5])
                cube([led_height, stand_foot_w - 4, 55]);           // LED field
        }
}

if (part == "foot") stand_foot();
else if (part == "foot_box") foot_with_box();
else if (part == "box_lid") box_lid();
else if (part == "fitcheck") fitcheck();
