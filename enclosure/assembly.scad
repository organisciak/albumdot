// AlbumDot — exploded assembly view (visual sanity check, not for print)
include <dimensions.scad>
use <backplate.scad>
use <eggcrate.scad>

explode = 25;  // mm between layers

// backplate
color("dimgray") backplate();

// panels (as one slab block)
color("darkgreen")
    translate([back_margin, back_margin, backplate_thickness + explode])
        cube([slab_size, slab_size, panel_thickness + led_height]);

// eggcrate
color("black")
    translate([back_margin, back_margin,
               backplate_thickness + panel_thickness + led_height + 2 * explode])
        grid_body();

// diffuser
color("white", 0.5)
    translate([back_margin, back_margin,
               backplate_thickness + panel_thickness + led_height + grid_depth + 3 * explode])
        cube([slab_size, slab_size, diffuser_thickness]);
