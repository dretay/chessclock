// Shelf stand for the Guition JC8012P4A1 (10.1" ESP32-P4, already in its own
// housing). The panel stands on its long edge in a slot, tilted back, and rests
// against two arms near its ends; nothing attaches, so it lifts straight out.
//
//   openscad -D 'part="stand"' -o stand-10in.stl       stand-10in.scad
//   openscad -D 'part="gauge"' -o stand-10in-gauge.stl stand-10in.scad
//
// "gauge" is a small strip with slots 9-16 mm wide: print it first (a few
// minutes), find the slot the panel's bottom edge slides into with a little
// play, and set panel_t to that number minus slot_play.
//
// From the spec sheet: the housing is 242.8 x 158.7 mm. The back has a raised
// box over roughly the middle 56% of the width, starting about 33 mm up from
// the bottom edge, and the USB-C ports come out of the right-hand edge (seen
// from the front) at about 48-108 mm up. The arms sit outside the box and
// below the ports. The thickness isn't in the sheet: measure it.
//
// Profile coordinates: y from the front of the stand towards the back, z up.

/* [Panel] */
panel_t   = 10;     // housing thickness at its bottom edge (measured: 10 mm)
slot_play = 0.8;    // added to panel_t for the slot
panel_w   = 242.8;

/* [Stand] */
tilt      = 12;     // degrees back from vertical
stand_w   = 200;    // overall width (fits the Centauri Carbon's 256 mm bed)
arm_w     = 18;     // width of each support arm
arm_up    = 42;     // how far up the panel's back the arms reach
lip_up    = 7;      // how far the front lip comes up the bezel (the bezel is ~11.7 mm)
lip_t     = 6;      // front lip thickness
ledge_up  = 6;      // low ledge behind the panel between the arms
floor_t   = 3;      // material under the slot's lowest point
arm_foot  = 34;     // how far behind the slot the arms' feet reach
round_r   = 1.5;    // edge rounding in the profile
foot_d    = 10.5;   // recesses for stick-on rubber feet (0 = none)
foot_h    = 1;

part = "stand";     // stand | gauge | assembly

$fn = 48;

slot_w = panel_t + slot_play;
up     = [sin(tilt), cos(tilt)];       // up the panel's face
across = [cos(tilt), -sin(tilt)];      // through the panel, front to back
F = [lip_t, floor_t + slot_w * sin(tilt)];   // front-bottom corner of the slot
B = F + slot_w * across;                     // back-bottom corner (lowest point)
depth = B[0] + arm_foot;

module slot2d() { polygon([F, B, B + 400 * up, F + 400 * up]); }

module base2d() {
    square([depth, F[1]]);
    L = F + lip_up * up;                                         // top of the lip
    polygon([[0, 0], [F[0], 0], L, [0, L[1] - 2]]);
}

module ledge2d() {
    T = B + ledge_up * up;
    polygon([[B[0] - 1, 0], [B[0] + 8, 0], T + [4, 0], T + [-1, 0]]);
}

module arm2d() {
    T = B + arm_up * up;
    polygon([[B[0] - 1, 0], [depth, 0], [depth, F[1]], T + 6 * across, T + [-1, 0]]);
}

module rounded() { offset(r = round_r) offset(delta = -round_r) children(); }

module profile(with_arm) {
    rounded() difference() {
        union() { base2d(); if (with_arm) arm2d(); else ledge2d(); }
        slot2d();
    }
}

// extrude a profile along x, centred
module along(w) { rotate([90, 0, 90]) linear_extrude(w, center = true) children(); }

module stand() {
    difference() {
        union() {
            along(stand_w - 2 * arm_w + 0.02) profile(false);
            for (s = [-1, 1]) translate([s * (stand_w - arm_w) / 2, 0, 0])
                along(arm_w) profile(true);
        }
        if (foot_d > 0)
            for (x = [-1, 1] * (stand_w / 2 - arm_w / 2), y = [foot_d / 2 + 3, depth - foot_d / 2 - 3])
                translate([x, y, -0.01]) cylinder(d = foot_d, h = foot_h + 0.01);
    }
}

// slots 9..16 mm, square to the strip, labelled
module gauge() {
    sizes = [9 : 16];
    pitch = 24;
    n = len([for (s = sizes) s]);
    difference() {
        cube([n * pitch, 14, 12]);
        for (i = [0 : n - 1]) {
            w = 9 + i;
            translate([i * pitch + (pitch - w) / 2, -1, 4]) cube([w, 16, 10]);
            translate([i * pitch + pitch / 2, 7, 4 - 0.6])
                linear_extrude(1) text(str(w), size = 3.5, halign = "center", valign = "center");
        }
    }
}

module panel_dummy() {
    h = 158.7;
    color("#222") multmatrix([[1, 0, 0, -panel_w / 2],
                              [0, across[0], up[0], F[0]],
                              [0, across[1], up[1], F[1]], [0, 0, 0, 1]])
        cube([panel_w, panel_t, h]);
}

if (part == "gauge") gauge();
else if (part == "assembly") { color("#c9a26b") stand(); panel_dummy(); }
else stand();
