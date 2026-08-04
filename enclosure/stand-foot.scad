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
// part = "foot"     — the printable part
//        "fitcheck" — foot + dummy display-edge cross-section

include <dimensions.scad>

part = "foot";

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
else if (part == "fitcheck") fitcheck();
