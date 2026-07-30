// AlbumDot — eggcrate pixel-isolation grid
// 24x24 cells at uniform cell_pitch over the assembled slab.
// Prints in BLACK. Optionally split into 2x2 dovetailed quadrants.
//
// Render targets:
//   full grid   : eggcrate();               (quadrant_split = false)
//   one quadrant: quadrant(0); .. quadrant(3);
// Default $preview shows the full grid; render exports quadrant(0)
// when quadrant_split is set — change `part` below.

include <dimensions.scad>

part = quadrant_split ? "quadrant0" : "full";  // full | quadrant0..3 | test_dovetail

// ---------------------------------------------------------------
// Core grid: perimeter frame + internal walls, cells punched out
// ---------------------------------------------------------------
module grid_body() {
    size = slab_size + 2 * grid_perimeter;
    difference() {
        translate([-grid_perimeter, -grid_perimeter, 0])
            cube([size, size, grid_depth]);
        for (x = [0 : matrix_n - 1], y = [0 : matrix_n - 1])
            translate([x * cell_pitch + grid_wall / 2,
                       y * cell_pitch + grid_wall / 2,
                       -0.5])
                cube([cell_pitch - grid_wall,
                      cell_pitch - grid_wall,
                      grid_depth + 1]);
    }
}

// ---------------------------------------------------------------
// Dovetail joinery along the two center cut lines
// male = true adds tabs; false cuts sockets (with clearance)
// ---------------------------------------------------------------
module dovetail_2d(c = 0) {
    // trapezoid pointing +Y; c = clearance grow
    polygon([[-dovetail_width/2 - c,                    0],
             [ dovetail_width/2 + c,                    0],
             [ dovetail_width/2 + dovetail_flare + c,   dovetail_depth + c],
             [-dovetail_width/2 - dovetail_flare - c,   dovetail_depth + c]]);
}

// Places dovetail_count tails along one half-edge of the cut line.
// axis: 0 = cut along X (tails point +/-Y), 1 = cut along Y
module tails_on_half(axis, half, male) {
    c   = male ? 0 : dovetail_clearance;
    mid = slab_size / 2;
    for (i = [1 : dovetail_count])
        let (pos = half * mid + i * (mid / (dovetail_count + 1)))
            translate(axis == 0 ? [pos, mid, 0] : [mid, pos, 0])
                rotate([0, 0, axis == 0 ? 0 : 90])
                    linear_extrude(grid_depth)
                        dovetail_2d(c);
}

// ---------------------------------------------------------------
// Quadrant q: 0=SW 1=SE 2=NW 3=NE
// Convention: SW & NE carry male tails; SE & NW carry sockets.
// ---------------------------------------------------------------
module quadrant(q) {
    qx = q % 2;         // 0 west, 1 east
    qy = floor(q / 2);  // 0 south, 1 north
    male = (q == 0 || q == 3);
    mid = slab_size / 2;

    intersection_region = [
        qx * mid - (qx == 0 ? grid_perimeter : 0),
        qy * mid - (qy == 0 ? grid_perimeter : 0),
        mid + grid_perimeter,
        mid + grid_perimeter
    ];

    difference() {
        union() {
            intersection() {
                grid_body();
                translate([intersection_region[0], intersection_region[1], -1])
                    cube([intersection_region[2], intersection_region[3], grid_depth + 2]);
            }
            // male tails reach across the cut line
            if (male) {
                // tail on the horizontal cut (my half of it)
                mirror_y = (qy == 1);
                translate([0, mirror_y ? slab_size : 0, 0])
                    mirror([0, mirror_y ? 1 : 0, 0])
                        tails_on_half(0, qx, true);
                // tail on the vertical cut
                mirror_x = (qx == 1);
                translate([mirror_x ? slab_size : 0, 0, 0])
                    mirror([mirror_x ? 1 : 0, 0, 0])
                        tails_on_half(1, qy, true);
            }
        }
        // sockets receive the neighbor's tails
        if (!male) {
            mirror_y = (qy == 1);
            translate([0, mirror_y ? slab_size : 0, 0])
                mirror([0, mirror_y ? 1 : 0, 0])
                    tails_on_half(0, qx, false);
            mirror_x = (qx == 1);
            translate([mirror_x ? slab_size : 0, 0, 0])
                mirror([mirror_x ? 1 : 0, 0, 0])
                    tails_on_half(1, qy, false);
        }
    }
}

// Small test coupon: one male + one female edge to dial in
// dovetail_clearance before committing to full quadrant prints.
module test_dovetail() {
    // TODO after measurements: 30x30 coupon pair
}

// ---------------------------------------------------------------
if (part == "full")           grid_body();
else if (part == "quadrant0") quadrant(0);
else if (part == "quadrant1") quadrant(1);
else if (part == "quadrant2") quadrant(2);
else if (part == "quadrant3") quadrant(3);
