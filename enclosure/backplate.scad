// AlbumDot — backplate
// Mounts the nine panels, ESP32-S3 Mini, level shifter, PSU entry + fuse.
// SCAFFOLD: panel field, vents, and keyholes are parametric; component
// mounts and cable channels are TODO until as-built measurements land.

include <dimensions.scad>

module keyhole() {
    union() {
        cylinder(h = backplate_thickness + 1, d = keyhole_d_big, $fn = 32);
        translate([0, keyhole_slot_len, 0])
            cylinder(h = backplate_thickness + 1, d = keyhole_d_small, $fn = 32);
        translate([-keyhole_d_small / 2, 0, 0])
            cube([keyhole_d_small, keyhole_slot_len, backplate_thickness + 1]);
    }
}

module vent_row(y) {
    n = floor((slab_size - 20) / (vent_slot_w + 10));
    for (i = [0 : n - 1])
        translate([back_margin + 10 + i * (vent_slot_w + 10), y, -0.5])
            cube([vent_slot_w, vent_slot_h, backplate_thickness + 1]);
}

module backplate() {
    difference() {
        // base plate
        cube([outer_size, outer_size, backplate_thickness]);

        // ventilation top + bottom
        vent_row(3);
        vent_row(outer_size - 3 - vent_slot_h);

        // wall-mount keyholes (two, upper third)
        for (x = [outer_size * 0.25, outer_size * 0.75])
            translate([x, outer_size * 0.7, -0.5]) keyhole();
    }

    // panel field reference: shallow alignment ribs marking the 3x3
    // panel footprints (non-square panels, squareness-compensated gaps)
    rib = 0.8;
    for (i = [0 : panels_per_side - 1], j = [0 : panels_per_side - 1]) {
        px = back_margin + i * (panel_w + panel_gap_x);
        py = back_margin + j * (panel_h + panel_gap_y);
        translate([px - rib / 2, py, backplate_thickness]) cube([rib, panel_h, 0.6]);
        translate([px + panel_w - rib / 2, py, backplate_thickness]) cube([rib, panel_h, 0.6]);
        translate([px, py - rib / 2, backplate_thickness]) cube([panel_w, rib, 0.6]);
        translate([px, py + panel_h - rib / 2, backplate_thickness]) cube([panel_w, rib, 0.6]);
    }

    // TODO [albumdot-ef1.2] after measurements:
    //  - M2 standoff bosses if panels have mounting holes
    //  - S3 Mini + 74AHCT125 perfboard mounts (electronics bay corner)
    //  - barrel jack + fuse holder wall entry
    //  - cable channels for 3 power-injection runs
    //  - mic edge port with acoustic hole, far corner from PSU entry
    //  - desk-stand foot interface
}

backplate();
